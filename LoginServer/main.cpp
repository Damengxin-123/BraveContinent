#include <httplib.h>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <bcrypt.h>
#include <winsqlite/winsqlite3.h>
#else
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sqlite3.h>
#endif

#include <array>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>

namespace
{
	/** 角色快照上传和下载使用同一个上限。 */
	constexpr std::size_t MaxSnapshotBytes = 8 * 1024 * 1024;
	/** 每次密码验证执行相同数量的 PBKDF2-SHA256 迭代。 */
	constexpr int PasswordIterations = 600000;

	/** 账户的随机盐和密码派生值。 */
	using Salt = std::array<unsigned char, 16>;
	using PasswordHash = std::array<unsigned char, 32>;
	/** 用单调时钟管理当前进程内的登录会话。 */
	using Clock = std::chrono::steady_clock;
	/** UE 存档和新业务接口使用的 JSON 类型。 */
	using Json = nlohmann::json;

	/** 从系统可靠随机源取得盐、账号 ID 和会话令牌。 */
	void FillRandom(unsigned char* bytes, std::size_t size)
	{
#ifdef _WIN32
		if (BCryptGenRandom(nullptr, bytes, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
#else
		if (RAND_bytes(bytes, static_cast<int>(size)) != 1)
#endif
			throw std::runtime_error("OS random source failed");
	}

	/** 把随机字节编码成可放入 HTTP 头部的固定长度文本。 */
	template<std::size_t Size>
	std::string RandomID()
	{
		std::array<unsigned char, Size> Bytes{};
		FillRandom(Bytes.data(), Bytes.size());
		constexpr char Digits[] = "0123456789abcdef";
		std::string ID;
		ID.reserve(Size * 2);
		for (const unsigned char Byte : Bytes)
		{
			ID += Digits[Byte >> 4];
			ID += Digits[Byte & 15];
		}
		return ID;
	}

	/** 用相同的可移植算法派生密码，服务端只储存盐和派生值。 */
	PasswordHash DerivePassword(const std::string& password, const Salt& salt)
	{
		PasswordHash Hash{};
#ifdef _WIN32
		BCRYPT_ALG_HANDLE Algorithm = nullptr;
		if (BCryptOpenAlgorithmProvider(&Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
			throw std::runtime_error("PBKDF2 provider failed");
		const NTSTATUS Status = BCryptDeriveKeyPBKDF2(Algorithm,
			reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())), static_cast<ULONG>(password.size()),
			const_cast<PUCHAR>(salt.data()), static_cast<ULONG>(salt.size()), PasswordIterations,
			Hash.data(), static_cast<ULONG>(Hash.size()), 0);
		BCryptCloseAlgorithmProvider(Algorithm, 0);
		if (Status < 0) throw std::runtime_error("PBKDF2 failed");
#else
		if (PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), salt.data(),
			static_cast<int>(salt.size()), PasswordIterations, EVP_sha256(), static_cast<int>(Hash.size()), Hash.data()) != 1)
			throw std::runtime_error("PBKDF2 failed");
#endif
		return Hash;
	}

	/** 比较完整派生值，运行时间不取决于首个不同字节的位置。 */
	bool SameHash(const PasswordHash& lhs, const PasswordHash& rhs)
	{
#ifdef _WIN32
		volatile unsigned char Difference = 0;
		for (std::size_t Index = 0; Index < lhs.size(); ++Index)
			Difference = static_cast<unsigned char>(Difference | (lhs[Index] ^ rhs[Index]));
		return Difference == 0;
#else
		return CRYPTO_memcmp(lhs.data(), rhs.data(), lhs.size()) == 0;
#endif
	}

	/** 账户名使用按大小写不敏感的 ASCII ID。 */
	bool NormalizeName(std::string& name)
	{
		if (name.size() < 3 || name.size() > 32) return false;
		for (char& Letter : name)
		{
			if (Letter >= 'A' && Letter <= 'Z') Letter = static_cast<char>(Letter + ('a' - 'A'));
			if ((Letter < 'a' || Letter > 'z') && (Letter < '0' || Letter > '9') && Letter != '_' && Letter != '-') return false;
		}
		return true;
	}

	/** 避免空密码及异常大输入，支持普通 UTF-8 密码。 */
	bool ValidPassword(std::string_view password)
	{
		return password.size() >= 12 && password.size() <= 128 && password.find_first_of("\r\n") == std::string_view::npos
			&& password.find('\0') == std::string_view::npos;
	}

	/** 自动关闭查询句柄，SQL 参数统一按绑定值提交。 */
	class Statement
	{
	public:
		/** 从当前连接准备一条 SQL。 */
		Statement(sqlite3* db, const char* sql)
		{
			if (sqlite3_prepare_v2(db, sql, -1, &Handle, nullptr) != SQLITE_OK)
				throw std::runtime_error(sqlite3_errmsg(db));
		}
		/** 释放预编译查询。 */
		~Statement() { sqlite3_finalize(Handle); }
		Statement(const Statement&) = delete;
		Statement& operator=(const Statement&) = delete;
		/** 调用 SQLite 的查询句柄。 */
		sqlite3_stmt* Handle = nullptr;
	};

	/** 让动态建表、库存、版本以及同批角色数据一起提交或回滚。 */
	class Transaction
	{
	public:
		/** 开始本次快照的写入事务。 */
		explicit Transaction(sqlite3* db) : DB(db)
		{
			if (sqlite3_exec(DB, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK)
				throw std::runtime_error(sqlite3_errmsg(DB));
		}

		/** 提前返回或遇到数据库错误时回滚全部写入。 */
		~Transaction()
		{
			if (!bCommitted) sqlite3_exec(DB, "ROLLBACK", nullptr, nullptr, nullptr);
		}

		Transaction(const Transaction&) = delete;
		Transaction& operator=(const Transaction&) = delete;

		/** 只有 SQLite 确认提交后才结束回滚保护。 */
		void Commit()
		{
			if (sqlite3_exec(DB, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK)
				throw std::runtime_error(sqlite3_errmsg(DB));
			bCommitted = true;
		}

	private:
		/** 事务所使用的 SQLite 连接。 */
		sqlite3* DB;
		/** 是否已经成功提交。 */
		bool bCommitted = false;
	};

	/** 保存版本和客户端提交的角色快照。 */
	struct Snapshot
	{
		/** 服务器递增版本，用于拒绝过期覆盖。 */
		std::int64_t Revision = 0;
		/** 客户端使用现有角色数据结构生成的 UTF-8 快照。 */
		std::string Data;
	};

	/** 读取当前协议中的小型 JSON 对象，拒绝错误类型和超长内容。 */
	Json ReadObject(const std::string& data)
	{
		if (data.size() > 4096) return Json();
		Json Object = Json::parse(data, nullptr, false);
		return Object.is_object() ? Object : Json();
	}

	/** 读取可选字符串字段，错误类型按缺失处理。 */
	std::string Field(const Json& object, const char* key)
	{
		if (!object.is_object()) return {};
		const auto It = object.find(key);
		return It != object.end() && It->is_string() ? It->get<std::string>() : std::string();
	}

	/** 绑定长度明确的 UTF-8 字符串。 */
	void Bind(Statement& statement, int index, const std::string& value)
	{
		sqlite3_bind_text(statement.Handle, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
	}

	/** 复制查询返回的必填文本列。 */
	std::string Column(Statement& statement, int index)
	{
		const auto* Value = sqlite3_column_text(statement.Handle, index);
		return Value ? std::string(reinterpret_cast<const char*>(Value), sqlite3_column_bytes(statement.Handle, index)) : std::string();
	}

	/** 路径参数接受 GUID 和项目的英文标识。 */
	bool IsIdentifier(const std::string& id)
	{
		return !id.empty() && id.size() <= 96 && std::all_of(id.begin(), id.end(),
			[](unsigned char ch) { return ch < 128 && (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.'); });
	}

	/** 仓库 ID 无损转换成安全的 SQLite 表名，区别于仓库显示名称。 */
	std::string WarehouseTableName(const std::string& id)
	{
		constexpr char Hex[] = "0123456789abcdef";
		std::string Name = "warehouse_";
		Name.reserve(Name.size() + id.size() * 2);
		for (unsigned char Byte : id)
		{
			Name.push_back(Hex[Byte >> 4]);
			Name.push_back(Hex[Byte & 15]);
		}
		return Name;
	}

	/** 地图快照与独立仓库上传使用相同的槽位格式。 */
	bool IsWarehouseSlots(const Json& slots)
	{
		return slots.is_array() && slots.size() <= 1024 &&
			std::all_of(slots.begin(), slots.end(), [](const Json& slot) { return slot.is_object(); });
	}

	/** 房主地址只允许主机名或 IPv4 和明确的 UDP 端口。 */
	bool IsHostEndpoint(const std::string& endpoint)
	{
		const auto Split = endpoint.find(':');
		if (endpoint.size() > 260 || Split == 0 || Split == std::string::npos) return false;
		const auto Host = endpoint.substr(0, Split);
		if (Host == "0.0.0.0" || Host.front() == '.' || Host.back() == '.' ||
			!std::all_of(Host.begin(), Host.end(),
				[](unsigned char ch) { return ch < 128 && (std::isalnum(ch) || ch == '-' || ch == '.'); })) return false;
		int Port = 0;
		const auto PortText = std::string_view(endpoint).substr(Split + 1);
		const auto Parsed = std::from_chars(PortText.data(), PortText.data() + PortText.size(), Port);
		return Parsed.ec == std::errc() && Parsed.ptr == PortText.data() + PortText.size() && Port >= 1 && Port <= 65535;
	}

	/** SQLite 持久化账号和快照，每次同步以一个条件写提交。 */
	class Store
	{
	public:
		/** 初始化支持并发浏览及持久写入的本地数据库。 */
		explicit Store(const char* path)
		{
			if (sqlite3_open(path, &DB) != SQLITE_OK)
			{
				sqlite3_close(DB);
				throw std::runtime_error("Cannot open account database");
			}
			sqlite3_busy_timeout(DB, 5000);
			const char* Schema = "PRAGMA journal_mode=WAL;"
				"CREATE TABLE IF NOT EXISTS accounts(name TEXT PRIMARY KEY, account TEXT NOT NULL UNIQUE,"
				"salt BLOB NOT NULL, hash BLOB NOT NULL, revision INTEGER NOT NULL DEFAULT 0, characters BLOB NOT NULL DEFAULT X'');"
				"CREATE TABLE IF NOT EXISTS friends(low TEXT NOT NULL, high TEXT NOT NULL, inviter TEXT NOT NULL,"
				"accepted INTEGER NOT NULL DEFAULT 0, PRIMARY KEY(low, high));"
				"CREATE INDEX IF NOT EXISTS friends_by_high ON friends(high);"
				"CREATE TABLE IF NOT EXISTS warehouses(account TEXT NOT NULL, id TEXT NOT NULL, revision INTEGER NOT NULL,"
				"slots TEXT NOT NULL, PRIMARY KEY(account,id));"
				"CREATE TABLE IF NOT EXISTS world_environment(account TEXT NOT NULL,world TEXT NOT NULL,revision INTEGER NOT NULL,"
				"writer TEXT NOT NULL,sequence INTEGER NOT NULL,data TEXT NOT NULL,PRIMARY KEY(account,world));"
				"CREATE TABLE IF NOT EXISTS host_locations(account TEXT NOT NULL, character TEXT NOT NULL, data TEXT NOT NULL,"
				"PRIMARY KEY(account,character));"
				"CREATE TABLE IF NOT EXISTS rewards(account TEXT NOT NULL, world TEXT NOT NULL, kind TEXT NOT NULL,"
				"event TEXT NOT NULL, result TEXT NOT NULL, PRIMARY KEY(account,world,kind,event));";
			if (sqlite3_exec(DB, Schema, nullptr, nullptr, nullptr) != SQLITE_OK)
			{
				sqlite3_close(DB);
				throw std::runtime_error("Cannot initialize account database");
			}
		}
		/** 关闭本进程的数据库连接。 */
		~Store() { sqlite3_close(DB); }

		/** 通过本地管理命令新建独立账号。 */
		bool Create(const std::string& name, const std::string& password)
		{
			Salt AccountSalt{};
			FillRandom(AccountSalt.data(), AccountSalt.size());
			const PasswordHash Hash = DerivePassword(password, AccountSalt);
			const std::string Account = RandomID<16>();
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Insert(DB, "INSERT INTO accounts(name,account,salt,hash) VALUES(?,?,?,?)");
			sqlite3_bind_text(Insert.Handle, 1, name.c_str(), -1, SQLITE_TRANSIENT);
			sqlite3_bind_text(Insert.Handle, 2, Account.c_str(), -1, SQLITE_TRANSIENT);
			sqlite3_bind_blob(Insert.Handle, 3, AccountSalt.data(), static_cast<int>(AccountSalt.size()), SQLITE_TRANSIENT);
			sqlite3_bind_blob(Insert.Handle, 4, Hash.data(), static_cast<int>(Hash.size()), SQLITE_TRANSIENT);
			return sqlite3_step(Insert.Handle) == SQLITE_DONE;
		}

		/** 核验账号口令并返回稳定账号 ID。 */
		std::string Authenticate(const std::string& name, const std::string& password)
		{
			std::string Account;
			Salt AccountSalt{};
			PasswordHash Hash{};
			{
				const std::lock_guard<std::mutex> Guard(Lock);
				Statement Query(DB, "SELECT account,salt,hash FROM accounts WHERE name=?");
				sqlite3_bind_text(Query.Handle, 1, name.c_str(), -1, SQLITE_TRANSIENT);
				if (sqlite3_step(Query.Handle) == SQLITE_ROW
					&& sqlite3_column_bytes(Query.Handle, 1) == static_cast<int>(AccountSalt.size())
					&& sqlite3_column_bytes(Query.Handle, 2) == static_cast<int>(Hash.size()))
				{
					Account = reinterpret_cast<const char*>(sqlite3_column_text(Query.Handle, 0));
					std::memcpy(AccountSalt.data(), sqlite3_column_blob(Query.Handle, 1), AccountSalt.size());
					std::memcpy(Hash.data(), sqlite3_column_blob(Query.Handle, 2), Hash.size());
				}
			}
			const bool Matches = SameHash(Hash, DerivePassword(password, AccountSalt));
			return Matches ? Account : std::string();
		}

		/** 读取指定登录账号的最近一次完整角色快照。 */
		std::optional<Snapshot> Read(const std::string& account)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Query(DB, "SELECT revision,characters FROM accounts WHERE account=?");
			sqlite3_bind_text(Query.Handle, 1, account.c_str(), -1, SQLITE_TRANSIENT);
			if (sqlite3_step(Query.Handle) != SQLITE_ROW) return std::nullopt;
			Snapshot Result;
			Result.Revision = sqlite3_column_int64(Query.Handle, 0);
			const int Size = sqlite3_column_bytes(Query.Handle, 1);
			if (Size > 0) Result.Data.assign(static_cast<const char*>(sqlite3_column_blob(Query.Handle, 1)), Size);
			return Result;
		}

		/** 只有客户端版本仍有效时更新快照，零行更新表示冲突。 */
		int Write(const std::string& account, std::int64_t revision, const std::string& data)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Json Archive = Json::parse(data, nullptr, false);
			if (!Archive.is_object() || !Archive.contains("hostWorld")) return WriteArchive(account, revision, data);
			Json World = std::move(Archive["hostWorld"]);
			Archive.erase("hostWorld");
			if (!ValidHostSave(World)) return 400;
			Transaction Tx(DB);
			const int Status = WriteArchive(account, revision, Archive.dump());
			if (Status != 200) return Status;
			SaveHostWorld(account, World);
			Tx.Commit();
			return Status;
		}

		/** 读取房主地图的环境快照与并发版本。 */
		Snapshot Environment(const std::string& account, const std::string& world)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Query(DB, "SELECT revision,data FROM world_environment WHERE account=? AND world=?");
			Bind(Query,1,account);
			Bind(Query,2,world);
			const int Status = sqlite3_step(Query.Handle);
			if (Status == SQLITE_DONE) return {};
			if (Status != SQLITE_ROW) throw std::runtime_error(sqlite3_errmsg(DB));
			return {sqlite3_column_int64(Query.Handle,0),Column(Query,1)};
		}

		/** 原子提交完整快照，允许同一房主的退出快照先于较旧的周期请求到达。 */
		int PutEnvironment(const std::string& account, const std::string& world, std::int64_t base, const Json& body)
		{
			if (!body.is_object() || !body.contains("time") || !body["time"].is_object() ||
				!body.contains("fronts") || !body["fronts"].is_array() || body["fronts"].size()>8 ||
				!body.contains("sequence") || !body["sequence"].is_number() ||
				body["sequence"].get<double>() != std::trunc(body["sequence"].get<double>()) ||
				body["sequence"] < 1 || body["sequence"] > 2147483647 ||
				Field(body,"writer").size()!=32 || !IsIdentifier(Field(body,"writer"))) return 400;
			const auto& time = body["time"];
			for (const auto* key : {"totalGameSeconds","timeScale","weatherStart"})
				if (!time.contains(key) || !time[key].is_number() || time[key].get<double>() < 0.0) return 400;
			if (!time.contains("weatherSeed") || !time["weatherSeed"].is_number()) return 400;
			const double seed = time["weatherSeed"].get<double>();
			if (seed != std::trunc(seed) || seed < INT32_MIN || seed > INT32_MAX) return 400;
			const std::lock_guard<std::mutex> Guard(Lock);
			Transaction Tx(DB);
			Statement Query(DB,"SELECT revision,writer,sequence FROM world_environment WHERE account=? AND world=?");
			Bind(Query,1,account);
			Bind(Query,2,world);
			const int Status=sqlite3_step(Query.Handle);
			if (Status!=SQLITE_ROW && Status!=SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			const auto current=Status==SQLITE_ROW ? sqlite3_column_int64(Query.Handle,0) : 0;
			const auto writer=Field(body,"writer");
			const auto sequence=body["sequence"].get<int>();
			if (Status==SQLITE_ROW && writer==Column(Query,1))
			{
				if (sequence<=sqlite3_column_int64(Query.Handle,2)) return 200;
			}
			else if (current!=base) return 412;
			Statement Put(DB,"INSERT OR REPLACE INTO world_environment(account,world,revision,writer,sequence,data) VALUES(?,?,?,?,?,?)");
			Bind(Put,1,account);
			Bind(Put,2,world);
			sqlite3_bind_int64(Put.Handle,3,current+1);
			Bind(Put,4,writer);
			sqlite3_bind_int(Put.Handle,5,sequence);
			Bind(Put,6,body.dump());
			if (sqlite3_step(Put.Handle)!=SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			Tx.Commit();
			return 200;
		}

		/** 返回此账号角色最近保存的本机地图和下线位置。 */
		Json LastHostLocation(const std::string& account, const std::string& character)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Read(DB, "SELECT data FROM host_locations WHERE account=? AND character=?");
			Bind(Read, 1, account);
			Bind(Read, 2, character);
			const int Status = sqlite3_step(Read.Handle);
			if (Status == SQLITE_ROW) return Json::parse(Column(Read, 0));
			if (Status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			return Json();
		}

	private:
		/** 仅接受当前地图的仓库标识与槽位数组。 */
		static bool ValidHostSave(const Json& world)
		{
			const auto ID = Field(world, "id");
			if (ID.size() != 32 || !IsIdentifier(ID) || !IsIdentifier(Field(world, "character")) ||
				!world.contains("warehouses") || !world["warehouses"].is_object() || world["warehouses"].size() > 1024) return false;
			for (auto It = world["warehouses"].begin(); It != world["warehouses"].end(); ++It)
				if (!IsIdentifier(It.key()) || It.key().compare(0, ID.size() + 1, ID + ".") != 0 ||
					!IsWarehouseSlots(*It)) return false;
			return !world.contains("location") || world["location"].is_object();
		}

		/** 将同一存档中的世界仓库和位置保存到各自的查询索引。 */
		void SaveHostWorld(const std::string& account, const Json& world)
		{
			for (auto It = world["warehouses"].begin(); It != world["warehouses"].end(); ++It)
			{
				const auto Saved = ReadWarehouseUnlocked(account, It.key());
				const std::string Slots = It->dump();
				const bool bChanged = Saved.Revision == 0 || Saved.Data != Slots;
				if (bChanged || !Saved.bHasTableRow)
					SaveWarehouse(account, It.key(), bChanged ? NextWarehouseRevision(Saved.Revision) : Saved.Revision, Slots);
			}
			if (!world.contains("location")) return;
			Statement Put(DB, "INSERT INTO host_locations(account,character,data) VALUES(?,?,?) "
				"ON CONFLICT(account,character) DO UPDATE SET data=excluded.data");
			Bind(Put, 1, account);
			Bind(Put, 2, Field(world, "character"));
			Bind(Put, 3, Json({{"world", Field(world, "id")}, {"location", world["location"]}}).dump());
			if (sqlite3_step(Put.Handle) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
		}

		/** 比对已知版本后更新角色快照，调用方持有数据库锁。 */
		int WriteArchive(const std::string& account, std::int64_t revision, const std::string& data)
		{
			Statement Update(DB, "UPDATE accounts SET revision=revision+1,characters=? WHERE account=? AND revision=?");
			sqlite3_bind_blob(Update.Handle, 1, data.data(), static_cast<int>(data.size()), SQLITE_TRANSIENT);
			sqlite3_bind_text(Update.Handle, 2, account.c_str(), -1, SQLITE_TRANSIENT);
			sqlite3_bind_int64(Update.Handle, 3, revision);
			if (sqlite3_step(Update.Handle) != SQLITE_DONE) return 500;
			return sqlite3_changes(DB) == 1 ? 200 : 412;
		}

		/** 目录版本与库存读取结果，标记旧数据是否还在共用表。 */
		struct WarehouseSnapshot : Snapshot
		{
			/** 此账号的库存是否已进入独立仓库表。 */
			bool bHasTableRow = false;
		};

		/** 避免仓库版本超过 SQLite 的整数范围。 */
		static std::int64_t NextWarehouseRevision(std::int64_t revision)
		{
			if (revision >= std::numeric_limits<std::int64_t>::max()) throw std::overflow_error("Warehouse revision overflow");
			return revision + 1;
		}

		/** 有独立表时读取对应账号库存，旧账号在首次上传前继续使用原记录。 */
		WarehouseSnapshot LoadWarehouseSlots(const std::string& account, const std::string& id, Snapshot fallback)
		{
			const auto Table = WarehouseTableName(id);
			Statement Exists(DB, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
			Bind(Exists, 1, Table);
			const int Status = sqlite3_step(Exists.Handle);
			if (Status == SQLITE_DONE) return {std::move(fallback), false};
			if (Status != SQLITE_ROW) throw std::runtime_error(sqlite3_errmsg(DB));

			const std::string Sql = "SELECT slots FROM " + Table + " WHERE account=?";
			Statement Query(DB, Sql.c_str());
			Bind(Query, 1, account);
			const int Row = sqlite3_step(Query.Handle);
			if (Row == SQLITE_ROW) return {{fallback.Revision, Column(Query, 0)}, true};
			if (Row != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			return {std::move(fallback), false};
		}

		/** 查询指定账号的仓库版本和槽位，调用方持有数据库锁。 */
		WarehouseSnapshot ReadWarehouseUnlocked(const std::string& account, const std::string& id)
		{
			Statement Query(DB, "SELECT revision,slots FROM warehouses WHERE account=? AND id=?");
			Bind(Query, 1, account);
			Bind(Query, 2, id);
			const int Status = sqlite3_step(Query.Handle);
			if (Status == SQLITE_ROW) return LoadWarehouseSlots(account, id, {sqlite3_column_int64(Query.Handle, 0), Column(Query, 1)});
			if (Status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			return {{0, "[]"}, false};
		}

		/** 首次上传创建实际库存表，原共用表继续维护账号、仓库和版本索引。 */
		void SaveWarehouse(const std::string& account, const std::string& id, std::int64_t revision, const std::string& slots)
		{
			const std::string Table = WarehouseTableName(id);
			const std::string Create = "CREATE TABLE IF NOT EXISTS " + Table + "(account TEXT PRIMARY KEY NOT NULL,slots TEXT NOT NULL)";
			if (sqlite3_exec(DB, Create.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK)
				throw std::runtime_error(sqlite3_errmsg(DB));
			const std::string Sql = "INSERT INTO " + Table + "(account,slots) VALUES(?1,?2) "
				"ON CONFLICT(account) DO UPDATE SET slots=excluded.slots WHERE slots<>excluded.slots";
			Statement Inventory(DB, Sql.c_str());
			Bind(Inventory, 1, account);
			Bind(Inventory, 2, slots);
			if (sqlite3_step(Inventory.Handle) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));

			Statement Index(DB, "INSERT INTO warehouses(account,id,revision,slots) VALUES(?1,?2,?3,'[]') "
				"ON CONFLICT(account,id) DO UPDATE SET revision=excluded.revision,slots='[]'");
			Bind(Index, 1, account);
			Bind(Index, 2, id);
			sqlite3_bind_int64(Index.Handle, 3, revision);
			if (sqlite3_step(Index.Handle) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
		}

	public:
		/** 返回好友和双向邀请，在线状态由当前会话补齐。 */
		Json Friends(const std::string& account)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Query(DB, "SELECT a.account,a.name,f.inviter,f.accepted FROM friends f "
				"JOIN accounts a ON a.account=CASE WHEN f.low=?1 THEN f.high ELSE f.low END "
				"WHERE f.low=?1 OR f.high=?1 ORDER BY a.name");
			Bind(Query, 1, account);
			Json Result = Json::array();
			int Status;
			while ((Status = sqlite3_step(Query.Handle)) == SQLITE_ROW)
			{
				const char* State = sqlite3_column_int(Query.Handle, 3) ? "accepted"
					: Column(Query, 2) == account ? "outgoing" : "incoming";
				Result.push_back({{"id", Column(Query, 0)}, {"name", Column(Query, 1)}, {"state", State}});
			}
			if (Status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			return Result;
		}

		/** 创建邀请、接受对方邀请，或解除关系。 */
		int ChangeFriend(const std::string& account, const std::string& action, std::string target)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			if (action == "request")
			{
				if (!NormalizeName(target)) return 400;
				Statement Find(DB, "SELECT account FROM accounts WHERE name=?");
				Bind(Find, 1, target);
				if (sqlite3_step(Find.Handle) != SQLITE_ROW) return 404;
				target = Column(Find, 0);
			}
			else if (target.size() != 32 || !IsIdentifier(target)) return 400;
			if (target == account) return 400;
			const std::string& Low = std::min(account, target);
			const std::string& High = std::max(account, target);
			Statement Change(DB, action == "request"
				? "INSERT OR IGNORE INTO friends(low,high,inviter) VALUES(?1,?2,?3)"
				: action == "accept"
					? "UPDATE friends SET accepted=1 WHERE low=?1 AND high=?2 AND inviter<>?3"
					: "DELETE FROM friends WHERE low=?1 AND high=?2");
			Bind(Change, 1, Low);
			Bind(Change, 2, High);
			if (action != "remove") Bind(Change, 3, account);
			if (sqlite3_step(Change.Handle) != SQLITE_DONE) return 500;
			return action == "accept" && sqlite3_changes(DB) == 0 ? 404 : 204;
		}

		/** 读取指定账号及世界仓库标识下的存储快照。 */
		Snapshot ReadWarehouse(const std::string& account, const std::string& id)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			return ReadWarehouseUnlocked(account, id);
		}

		/** 列出指定世界内已经提交的仓库标识及库存。 */
		Json ListWarehouses(const std::string& account, const std::string& world)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Query(DB, "SELECT id,slots,revision FROM warehouses "
				"WHERE account=?1 AND substr(id,1,33)=?2 ORDER BY id");
			Bind(Query, 1, account);
			Bind(Query, 2, world + ".");
			Json Result = Json::array();
			int Status;
			while ((Status = sqlite3_step(Query.Handle)) == SQLITE_ROW)
			{
				const auto ID = Column(Query, 0);
				const auto Saved = LoadWarehouseSlots(account, ID, {sqlite3_column_int64(Query.Handle, 2), Column(Query, 1)});
				Result.push_back({{"id", ID}, {"slots", Json::parse(Saved.Data)}, {"revision", Saved.Revision}});
			}
			if (Status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			return Result;
		}

		/** 按仓库自身版本写入槽位，旧页面不能覆盖更新。 */
		int WriteWarehouse(const std::string& account, const std::string& id, std::int64_t revision, const std::string& slots)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Transaction Tx(DB);
			if (ReadWarehouseUnlocked(account, id).Revision != revision) return 412;
			SaveWarehouse(account, id, NextWarehouseRevision(revision), slots);
			Tx.Commit();
			return 200;
		}

		/** 保存一次生成的掉落，同账号同世界重试时返回原结果。 */
		std::string GetOrRecordReward(const std::string& account, const std::string& world,
			const std::string& kind, const std::string& event, const std::string& result)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			Statement Insert(DB, "INSERT OR IGNORE INTO rewards(account,world,kind,event,result) VALUES(?,?,?,?,?)");
			Bind(Insert, 1, account);
			Bind(Insert, 2, world);
			Bind(Insert, 3, kind);
			Bind(Insert, 4, event);
			Bind(Insert, 5, result);
			if (sqlite3_step(Insert.Handle) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(DB));
			Statement Read(DB, "SELECT result FROM rewards WHERE account=? AND world=? AND kind=? AND event=?");
			Bind(Read, 1, account);
			Bind(Read, 2, world);
			Bind(Read, 3, kind);
			Bind(Read, 4, event);
			if (sqlite3_step(Read.Handle) != SQLITE_ROW) throw std::runtime_error(sqlite3_errmsg(DB));
			return Column(Read, 0);
		}

	private:
		/** 服务进程统一使用一个 SQLite 连接。 */
		sqlite3* DB = nullptr;
		/** 保护连接上的查询及更新计数。 */
		std::mutex Lock;
	};

	/** 本地服务的令牌和登录节流。 */
	class Sessions
	{
	public:
		/** 控制单一地址的密码验证速率。 */
		bool AllowLogin(const std::string& address)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto Now = Clock::now();
			for (auto It = Attempts.begin(); It != Attempts.end();)
				It = It->second.Window <= Now ? Attempts.erase(It) : std::next(It);
			if (!Attempts.count(address) && Attempts.size() >= 1024) return false;
			Attempt& Current = Attempts.try_emplace(address, Attempt{Now + std::chrono::minutes(1), 0}).first->second;
			return Current.Count < 16 && ++Current.Count <= 16;
		}

		/** 开启一个有期限的随机会话。 */
		std::string Add(const std::string& account)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto Now = Clock::now();
			for (auto It = Tokens.begin(); It != Tokens.end();)
				It = It->second.Expires <= Now || It->second.Account == account ? Tokens.erase(It) : std::next(It);
			if (Tokens.size() >= 1024) return {};
			const std::string Token = RandomID<32>();
			Tokens.emplace(Token, Session{account, Now + std::chrono::hours(24), Now, {}, {}});
			return Token;
		}

		/** 把访问令牌解析到登录账号，访问路径不接受客户端指定账号。 */
		std::string GetAccount(const httplib::Request& request)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto It = Tokens.find(Bearer(request));
			return It != Tokens.end() && It->second.Expires > Clock::now() ? It->second.Account : std::string();
		}

		/** 三个心跳周期未刷新即视为离线，有效会话可以恢复心跳。 */
		int Heartbeat(const httplib::Request& request, bool refresh)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto It = Tokens.find(Bearer(request));
			const auto Now = Clock::now();
			if (It == Tokens.end() || It->second.Expires <= Now) return 401;
			if (refresh)
			{
				if (!request.body.empty())
				{
					const Json Room = ReadObject(request.body);
					const std::string Endpoint = Field(Room, "endpoint");
					const std::string Map = Field(Room, "map");
					if (!Room.contains("endpoint") || !Room["endpoint"].is_string() || Map.size() > 256 ||
						(!Endpoint.empty() && !IsHostEndpoint(Endpoint))) return 400;
					It->second.Endpoint = Endpoint;
					It->second.Map = Map;
				}
				It->second.LastSeen = Now;
			}
			return It->second.LastSeen + std::chrono::seconds(30) > Now ? 200 : 410;
		}

		/** 给已接受的好友补充在线状态和可直连的开放地图。 */
		void AddPresence(Json& friends)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto Now = Clock::now();
			for (const auto& Entry : Tokens)
			{
				const auto& Current = Entry.second;
				if (Current.Expires <= Now || Current.LastSeen + std::chrono::seconds(30) <= Now) continue;
				for (auto& Friend : friends)
				{
					if (Friend["state"] != "accepted" || Friend["id"] != Current.Account) continue;
					Friend["online"] = true;
					if (!Current.Endpoint.empty())
					{
						Friend["endpoint"] = Current.Endpoint;
						Friend["map"] = Current.Map;
					}
					break;
				}
			}
		}

		/** 校验账号令牌与存档版本后提交，避免旧会话覆盖新会话写入。 */
		int Write(Store& store, const httplib::Request& request, std::int64_t revision)
		{
			const std::lock_guard<std::mutex> Guard(Lock);
			const auto It = Tokens.find(Bearer(request));
			if (It == Tokens.end() || It->second.Expires <= Clock::now()) return 401;
			return store.Write(It->second.Account, revision, request.body);
		}

	private:
		/** 解析现有 Bearer 头。 */
		static std::string Bearer(const httplib::Request& request)
		{
			const std::string Value = request.get_header_value("Authorization");
			return Value.size() == 71 && Value.compare(0, 7, "Bearer ") == 0 ? Value.substr(7) : std::string();
		}
		/** 单个登录计数窗口。 */
		struct Attempt { Clock::time_point Window; int Count; };
		/** 令牌对应的所有者与失效时间。 */
		struct Session
		{
			/** 登录账号和会话时限。 */
			std::string Account;
			Clock::time_point Expires;
			Clock::time_point LastSeen;
			/** 仅用于好友发现的房主连接地址和地图名称。 */
			std::string Endpoint;
			std::string Map;
		};
		/** 同步访问登录计数及令牌。 */
		std::mutex Lock;
		/** 地址索引的短期登录计数。 */
		std::unordered_map<std::string, Attempt> Attempts;
		/** 当前服务进程签发的短期令牌。 */
		std::unordered_map<std::string, Session> Tokens;
	};

	/** 把服务器版本生成为标准的强 ETag。 */
	std::string ETag(std::int64_t revision)
	{
		return "\"" + std::to_string(revision) + "\"";
	}

	/** 更新时只接受一个确定版本。 */
	std::optional<std::int64_t> ParseETag(std::string_view value)
	{
		if (value.size() < 3 || value.front() != '"' || value.back() != '"') return std::nullopt;
		value.remove_prefix(1);
		value.remove_suffix(1);
		std::int64_t Revision = 0;
		const auto Parsed = std::from_chars(value.data(), value.data() + value.size(), Revision);
		if (Parsed.ec != std::errc() || Parsed.ptr != value.data() + value.size() || Revision < 0
			|| Revision == std::numeric_limits<std::int64_t>::max()) return std::nullopt;
		return Revision;
	}

	/** 解析当前账号的角色数组，兼容空白的新账号。 */
	Json ReadCharacters(const Snapshot& snapshot)
	{
		if (snapshot.Data.empty()) return Json::array();
		Json Archive = Json::parse(snapshot.Data, nullptr, false);
		if (Archive.is_object() && Archive.contains("characters") && Archive["characters"].is_array())
			return std::move(Archive["characters"]);
		return Json();
	}

	/** 支持 UE 默认的 iD 与历史写法。 */
	const Json* FindCharacter(const Json& characters, const std::string& id)
	{
		for (const auto& Character : characters)
			if (Field(Character, "iD") == id || Field(Character, "id") == id || Field(Character, "ID") == id)
				return &Character;
		return nullptr;
	}

	/** 返回角色档中的真实业务字段。角色技能进度随职业记录保存。 */
	Json CharacterSection(const Json& character, const std::string& section)
	{
		if (section.empty()) return character;
		const auto Record = character.find("record");
		if (Record == character.end() || !Record->is_object()) return Json();
		if (section == "/backpack") return {{"capacity", Record->value("backpackSlotCount", Json(0))},
			{"slots", Record->value("backpackSlots", Json::array())},
			{"equipmentInstances", Record->value("equipmentInstances", Json::object())}};
		if (section == "/professions") return Record->value("professions", Json::array());
		if (section == "/skills") return {{"professions", Record->value("professions", Json::array())},
			{"shortcuts", Record->value("shortcutSlots", Json::array())}};
		if (section == "/location") return character.value("dedicatedLocation", Json::object());
		return Json();
	}

	/** 只按服务管理员配置的候选物品和权重抽取奖励。 */
	Json RollReward(const Json& pool, int strength)
	{
		std::vector<double> Weights;
		std::vector<const Json*> Entries;
		for (const auto& Entry : pool)
		{
			if (!Entry.is_object() || Field(Entry, "item").empty()) continue;
			const int Min = Entry.value("minStrength", 1);
			const int Max = Entry.value("maxStrength", 100);
			const double Weight = Entry.value("weight", 0.0);
			if (strength < Min || strength > Max || !std::isfinite(Weight) || Weight <= 0.0) continue;
			Entries.push_back(&Entry);
			Weights.push_back(Weight);
		}
		Json Items = Json::array();
		if (!Entries.empty())
		{
			std::random_device Random;
			const auto& Choice = *Entries[std::discrete_distribution<std::size_t>(Weights.begin(), Weights.end())(Random)];
			Items.push_back({{"item", Field(Choice, "item")}, {"quantity", std::clamp(Choice.value("quantity", 1), 1, 999)}});
		}
		return {{"items", std::move(Items)}};
	}

	/** 按房主提交的当前世界物品表进行随机计算，所有中奖结果均由服务生成。 */
	Json RollWorldReward(const std::string& kind, const Json& rules)
	{
		if (!rules.is_object() || !rules.contains("items") || !rules["items"].is_array() ||
			rules["items"].size() > 4096) return Json();
		std::random_device Random;
		std::uniform_real_distribution<double> Chance(0.0, 1.0);
		Json Results = Json::array();
		const auto& Items = rules["items"];
		if (kind == "monster")
		{
			if (!rules.contains("scale") || !rules["scale"].is_number()) return Json();
			const double Scale = rules["scale"].get<double>();
			if (Scale < 0.5 || Scale > 2.0 || Items.size() > 256) return Json();
			for (const auto& Item : Items)
			{
				const auto Tag = Field(Item, "item");
				if (Tag.empty() || Tag.size() > 256 || !Item.contains("chance") || !Item["chance"].is_number() ||
					!Item.contains("quantity") || !Item["quantity"].is_number_integer() ||
					Item["quantity"] < 1 || Item["quantity"] > 1000000 ||
					Item["chance"] < 0.0 || Item["chance"] > 1.0) return Json();
				const double Probability = Item["chance"].get<double>();
				if (Probability >= 1.0 || Chance(Random) < std::min(1.0, Probability * Scale))
					Results.push_back({{"item", Tag}, {"quantity", Item["quantity"]}});
			}
		}
		else
		{
			if (Items.size() != 6 || !rules.contains("tier") || !rules["tier"].is_number_integer() ||
				rules["tier"] < 0 || rules["tier"] > 5 || !rules.contains("luck") || !rules["luck"].is_number() ||
				rules["luck"] < 0 || rules["luck"] > 100 || !rules.contains("count") || !rules["count"].is_number_integer() ||
				rules["count"] < 1 || rules["count"] > 24) return Json();
			constexpr int Weights[6][6] = {
				{7000,2300,550,120,25,5}, {5300,3250,1130,250,60,10}, {3400,3500,2300,620,150,30},
				{1900,3000,3100,1500,420,80}, {950,1850,3000,2650,1250,300}, {400,1050,2150,3100,2400,900}
			};
			std::array<int, 6> Adjusted{};
			int Total = 0;
			const int Tier = rules["tier"].get<int>();
			const double Luck = rules["luck"].get<double>();
			for (int Index = 0; Index < 6; ++Index)
			{
				if (!Items[Index].is_array() || Items[Index].size() > 4096 ||
					!std::all_of(Items[Index].begin(), Items[Index].end(), [](const Json& tag)
					{ return tag.is_string() && !tag.get_ref<const std::string&>().empty() &&
						tag.get_ref<const std::string&>().size() <= 256; })) return Json();
				if (Items[Index].empty()) continue;
				Adjusted[Index] = static_cast<int>(std::lround(Weights[Tier][Index] * (1.0 + Luck * Index / 500.0)));
				Total += Adjusted[Index];
			}
			const auto Key = Field(rules, "key");
			if (Key.size() > 256) return Json();
			for (int Count = rules["count"].get<int>(); Count > 0 && Total > 0; --Count)
			{
				if (!Key.empty() && Chance(Random) < 0.10)
				{
					Results.push_back({{"item", Key}, {"quantity", 1}});
					continue;
				}
				int Roll = std::uniform_int_distribution<int>(0, Total - 1)(Random);
				for (int Index = 0; Index < 6; ++Index)
				{
					Roll -= Adjusted[Index];
					if (Roll >= 0) continue;
					const auto Choice = std::uniform_int_distribution<std::size_t>(0, Items[Index].size() - 1)(Random);
					Results.push_back({{"item", Items[Index][Choice]}, {"quantity", 1}});
					break;
				}
			}
		}
		return {{"items", std::move(Results)}};
	}

	/** 以 JSON 返回业务数据，访问权限使用原账号会话。 */
	void RegisterGameplayRoutes(httplib::Server& server, Store& store, Sessions& auth, const Json& catalog)
	{
		server.Get("/v1/friends", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			Json Friends = store.Friends(Account);
			auth.AddPresence(Friends);
			response.set_content(Friends.dump(), "application/json");
		});
		server.Post(R"(/v1/friends/(request|accept|remove))", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			const std::string Action = request.matches[1];
			const Json Body = ReadObject(request.body);
			response.status = store.ChangeFriend(Account, Action, Field(Body, Action == "request" ? "name" : "id"));
		});
		server.Get(R"(/v1/characters/([A-Za-z0-9-]+)(/backpack|/professions|/skills|/location)?)",
			[&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			const auto Saved = store.Read(Account);
			if (!Saved) { response.status = 500; return; }
			const Json Characters = ReadCharacters(*Saved);
			const Json* Character = FindCharacter(Characters, request.matches[1]);
			if (!Character) { response.status = 404; return; }
			response.set_header("ETag", ETag(Saved->Revision));
			const std::string Section = request.matches[2];
			Json Content = Section == "/location" ? store.LastHostLocation(Account, request.matches[1]) : Json();
			if (Content.is_null()) Content = CharacterSection(*Character, Section);
			response.set_content(Content.dump(), "application/json");
		});
		server.Get(R"(/v1/worlds/([A-Fa-f0-9]{32})/environment)", [&](const httplib::Request& request, httplib::Response& response)
		{
			const auto Account=auth.GetAccount(request);
			if (Account.empty()) { response.status=401; return; }
			const auto Saved=store.Environment(Account,request.matches[1]);
			response.set_header("ETag",ETag(Saved.Revision));
			response.set_content(Saved.Data.empty() ? "{}" : Saved.Data,"application/json");
		});
		server.Put(R"(/v1/worlds/([A-Fa-f0-9]{32})/environment)", [&](const httplib::Request& request, httplib::Response& response)
		{
			const auto Account=auth.GetAccount(request);
			if (Account.empty()) { response.status=401; return; }
			const auto Base=ParseETag(request.get_header_value("If-Match"));
			if (!Base) { response.status=428; return; }
			if (request.body.size()>32768) { response.status=413; return; }
			response.status=store.PutEnvironment(Account,request.matches[1],*Base,Json::parse(request.body,nullptr,false));
		});
		server.Get(R"(/v1/worlds/([A-Fa-f0-9]{32})/warehouses)", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			response.set_content(store.ListWarehouses(Account, request.matches[1]).dump(), "application/json");
		});
		server.Get(R"(/v1/warehouses/([A-Za-z0-9_.-]{1,96}))", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			const auto Saved = store.ReadWarehouse(Account, request.matches[1]);
			response.set_header("ETag", ETag(Saved.Revision));
			response.set_content(Saved.Data, "application/json");
		});
		server.Put(R"(/v1/warehouses/([A-Za-z0-9_.-]{1,96}))", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			const auto Revision = ParseETag(request.get_header_value("If-Match"));
			if (!Revision) { response.status = 428; return; }
			const Json Slots = Json::parse(request.body, nullptr, false);
			if (!IsWarehouseSlots(Slots))
			{ response.status = 400; return; }
			response.status = store.WriteWarehouse(Account, request.matches[1], *Revision, Slots.dump());
			if (response.status == 200) response.set_header("ETag", ETag(*Revision + 1));
		});
		server.Post(R"(/v1/rewards/(monster|chest))", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			if (request.body.size() > 512 * 1024) { response.status = 413; return; }
			const Json Body = Json::parse(request.body, nullptr, false);
			const auto World = Field(Body, "world");
			const auto Event = Field(Body, "event");
			const auto Source = Field(Body, "source");
			const auto Character = Field(Body, "character");
			const auto Kind = request.matches[1].str();
			if (!IsIdentifier(World) || !IsIdentifier(Event) || !IsIdentifier(Source) || !IsIdentifier(Character) ||
				!Body.contains("strength") || !Body["strength"].is_number_integer()
				|| Body["strength"] < 1 || Body["strength"] > 100)
			{ response.status = 400; return; }
			const auto Saved = store.Read(Account);
			if (!Saved || !FindCharacter(ReadCharacters(*Saved), Character)) { response.status = 404; return; }
			const auto Tables = catalog.find(Kind);
			Json Result;
			if (Tables != catalog.end())
			{
				const auto Pool = Tables->find(Source);
				if (Pool == Tables->end() || !Pool->is_array()) { response.status = 404; return; }
				Result = RollReward(*Pool, Body["strength"].get<int>());
			}
			else if (Source == "world-rules" && Body.contains("rules")) Result = RollWorldReward(Kind, Body["rules"]);
			else { response.status = 503; return; }
			if (Result.is_null()) { response.status = 400; return; }
			response.set_content(store.GetOrRecordReward(Account, World, Kind, Event, Result.dump()), "application/json");
		});
	}

	/** 启动只绑定回环的存档服务，外部部署时由 HTTPS 入口代理。 */
	int Serve(Store& store, int port, const Json& catalog)
	{
		Sessions Auth;
		httplib::Server Server;
		Server.set_payload_max_length(MaxSnapshotBytes);
		Server.set_read_timeout(5, 0);
		Server.set_write_timeout(5, 0);
		Server.set_default_headers({{"Cache-Control", "no-store"}});
		Server.Get("/health", [](const httplib::Request&, httplib::Response& response)
		{
			response.set_content("ok", "text/plain");
		});
		Server.Post("/v1/login", [&](const httplib::Request& request, httplib::Response& response)
		{
			if (!Auth.AllowLogin(request.remote_addr)) { response.status = 429; return; }
			const std::size_t Split = request.body.find('\n');
			if (request.body.size() > 161 || Split == std::string::npos) { response.status = 400; return; }
			std::string Name = request.body.substr(0, Split);
			const std::string Password = request.body.substr(Split + 1);
			if (!NormalizeName(Name) || !ValidPassword(Password)) { response.status = 401; return; }
			const std::string Account = store.Authenticate(Name, Password);
			if (Account.empty()) { response.status = 401; return; }
			const std::string Token = Auth.Add(Account);
			if (Token.empty()) { response.status = 409; return; }
			const auto Saved = store.Read(Account);
			if (!Saved) { response.status = 503; return; }
			response.set_header("X-Account-ID", Account);
			response.set_header("X-Session-Token", Token);
			response.set_header("ETag", ETag(Saved->Revision));
			response.set_content(Saved->Data, "application/json");
		});
		Server.Post("/v1/heartbeat", [&](const httplib::Request& request, httplib::Response& response)
		{
			response.status = Auth.Heartbeat(request, true);
			if (response.status == 200) response.set_content("{\"online\":true}", "application/json");
		});
		Server.Get("/v1/session", [&](const httplib::Request& request, httplib::Response& response)
		{
			const int Status = Auth.Heartbeat(request, false);
			if (Status == 401) { response.status = Status; return; }
			response.set_content(Status == 200 ? "{\"online\":true}" : "{\"online\":false}", "application/json");
		});
		Server.Get("/v1/characters", [&](const httplib::Request& request, httplib::Response& response)
		{
			const std::string Account = Auth.GetAccount(request);
			if (Account.empty()) { response.status = 401; return; }
			const auto Saved = store.Read(Account);
			if (!Saved) { response.status = 500; return; }
			response.set_header("X-Account-ID", Account);
			response.set_header("ETag", ETag(Saved->Revision));
			response.set_content(Saved->Data, "application/json");
		});
		Server.Put("/v1/characters", [&](const httplib::Request& request, httplib::Response& response)
		{
			const auto Revision = ParseETag(request.get_header_value("If-Match"));
			if (!Revision) { response.status = 428; return; }
			if (request.body.empty() || request.body.size() > MaxSnapshotBytes) { response.status = 400; return; }
			response.status = Auth.Write(store, request, *Revision);
			if (response.status == 200) response.set_header("ETag", ETag(*Revision + 1));
		});
		RegisterGameplayRoutes(Server, store, Auth, catalog);
		Server.set_exception_handler([](const httplib::Request&, httplib::Response& response, const std::exception_ptr&)
		{
			response.status = 500;
		});
		if (!Server.bind_to_port("127.0.0.1", port))
		{
			std::cerr << "Cannot bind login server port " << port << '\n';
			return 1;
		}
		std::cout << "BraveContinent login service: http://127.0.0.1:" << port << std::endl;
		return Server.listen_after_bind() ? 0 : 1;
	}
}

/** 处理 UTF-8 启动参数，SQLite 数据库路径可包含中文。 */
int Run(int argc, const char* const* argv)
{
	try
	{
		if (argc == 4 && std::string_view(argv[1]) == "create-account")
		{
			std::string Name = argv[3];
			std::string Password;
			if (!NormalizeName(Name) || !std::getline(std::cin, Password) || !ValidPassword(Password))
			{
				std::cerr << "Expected an account name and a password of 12-128 UTF-8 bytes on stdin.\n";
				return 2;
			}
			Store Accounts(argv[2]);
			if (!Accounts.Create(Name, Password))
			{
				std::cerr << "Account already exists or could not be saved.\n";
				return 1;
			}
			std::cout << "Account created: " << Name << '\n';
			return 0;
		}
		if ((argc == 4 || argc == 5) && std::string_view(argv[1]) == "serve")
		{
			const auto ParsePort = [](std::string_view option)
			{
				int Port = 0;
				const auto Parsed = std::from_chars(option.data(), option.data() + option.size(), Port);
				return Parsed.ec == std::errc() && Parsed.ptr == option.data() + option.size() && Port > 0 && Port <= 65535 ? Port : 0;
			};
			const int Port = ParsePort(argv[3]);
			if (!Port) return 2;
			Store Accounts(argv[2]);
			Json Catalog = Json::object();
			if (argc == 5)
			{
				std::ifstream Input(std::filesystem::u8path(argv[4]));
				if (!Input || !(Input >> Catalog) || !Catalog.is_object())
					throw std::runtime_error("Cannot read reward catalog");
			}
			return Serve(Accounts, Port, Catalog);
		}
		std::cerr << "Usage: BraveContinentLogin serve <database> <port> [reward-catalog.json]\n"
			"       BraveContinentLogin create-account <database> <username>\n";
		return 2;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}

#ifdef _WIN32
/** Windows 宽字符命令行按 UTF-8 传给 SQLite 和业务逻辑。 */
int wmain(int argc, wchar_t** argv)
{
	std::vector<std::string> Arguments;
	Arguments.reserve(argc);
	for (int Index = 0; Index < argc; ++Index)
	{
		const int Count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[Index], -1, nullptr, 0, nullptr, nullptr);
		if (Count <= 0) return 2;
		std::string Value(static_cast<std::size_t>(Count), '\0');
		if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[Index], -1, Value.data(), Count, nullptr, nullptr)) return 2;
		Value.pop_back();
		Arguments.push_back(std::move(Value));
	}
	std::vector<const char*> Pointers;
	for (const auto& Value : Arguments) Pointers.push_back(Value.c_str());
	return Run(argc, Pointers.data());
}
#else
/** POSIX 命令行使用原 UTF-8 参数。 */
int main(int argc, char** argv)
{
	return Run(argc, argv);
}
#endif
