#include "LxARPG/LxSource/Systems/DedicatedAccounts/LxDedicatedAccounts.h"
#include "Features/IModularFeatures.h"
#include "Modules/ModuleManager.h"

#include "Containers/Queue.h"
#include "Containers/Ticker.h"
#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "HttpServerModule.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "SQLiteDatabase.h"
#include "SQLitePreparedStatement.h"

THIRD_PARTY_INCLUDES_START
#define UI UI_ST
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#undef UI
THIRD_PARTY_INCLUDES_END

namespace
{
	/** 与旧账号协议兼容的快照、密码长度和派生工作量。 */
	constexpr int32 MaxArchiveBytes = 8 * 1024 * 1024;
	constexpr int32 PasswordIterations = 600000;
	/** 限制等待后台处理的 HTTP 请求，给进场、存档等内部操作保留位置。 */
	constexpr int32 HttpQueueLimit = 32;
	constexpr int32 InternalQueueLimit = 64;

	/** 保存母会话身份与有效期，用于一次性入场票据及角色租约。 */
	struct FTimedAccount
	{
		/** 账号 ID，票据表中为签发票据的登录令牌。 */
		FString Identity;
		/** 单调时钟到期秒数。 */
		double Expires = 0.00;
		/** 最近一次登录心跳的单调时钟秒数。 */
		double LastSeen = 0.00;
	};

	/** 以密码学随机数生成旧协议使用的小写十六进制标识。 */
	FString RandomHex(int32 Count)
	{
		uint8 Bytes[32] = {};
		if (Count < 1 || Count > UE_ARRAY_COUNT(Bytes) || RAND_bytes(Bytes, Count) != 1) return {};
		return BytesToHex(Bytes, Count).ToLower();
	}

	/** 旧账号名按 ASCII 字母、数字、下划线和连字符编码。 */
	bool NormalizeName(FString& Name)
	{
		Name.ToLowerInline();
		if (Name.Len() < 3 || Name.Len() > 32) return false;
		for (const TCHAR C : Name)
			if ((C < 'a' || C > 'z') && (C < '0' || C > '9') && C != '_' && C != '-') return false;
		return true;
	}

	/** 按旧服务规则校验 UTF-8 密码字节，兼容已有账户。 */
	bool ValidPassword(TConstArrayView<uint8> Bytes)
	{
		if (Bytes.Num() < 12 || Bytes.Num() > 128) return false;
		for (uint8 C : Bytes) if (C == 0 || C == '\r' || C == '\n') return false;
		return true;
	}

	/** 派生与旧 Windows 及 Linux 登录服务完全兼容的密码哈希。 */
	bool Derive(TConstArrayView<uint8> Password, TConstArrayView<uint8> Salt, uint8 (&Hash)[32])
	{
		return PKCS5_PBKDF2_HMAC(reinterpret_cast<const char*>(Password.GetData()), Password.Num(), Salt.GetData(),
			Salt.Num(), PasswordIterations, EVP_sha256(), UE_ARRAY_COUNT(Hash), Hash) == 1;
	}

	/** 长度明确的 UTF-8 转换，用于无结尾空字符的 HTTP 请求。 */
	FString ReadUtf8(TConstArrayView<uint8> Bytes)
	{
		if (Bytes.IsEmpty()) return {};
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return FString(Text.Length(), Text.Get());
	}

	/** 把字符串编码成原协议要求的 UTF-8 字节。 */
	TArray<uint8> Utf8Bytes(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		TArray<uint8> Data;
		Data.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return Data;
	}

	/** 只接受一条头部值，与旧协议的单值认证和版本校验一致。 */
	FString Header(const FHttpServerRequest& Request, const TCHAR* Name)
	{
		const auto* Values = Request.Headers.Find(Name);
		return Values && Values->Num() == 1 ? (*Values)[0] : FString();
	}

	/** 读取旧协议使用的强 ETag。 */
	int64 ParseRevision(const FString& Value)
	{
		if (Value.Len() < 3 || Value.Len() > 21 || Value[0] != '"' || Value[Value.Len() - 1] != '"') return INDEX_NONE;
		const FString Digits = Value.Mid(1, Value.Len() - 2);
		for (const TCHAR C : Digits) if (C < '0' || C > '9') return INDEX_NONE;
		int64 Revision = INDEX_NONE;
		return LexTryParseString(Revision, *Digits) && Revision >= 0 && Revision < MAX_int64 ? Revision : INDEX_NONE;
	}

	/** HTTP 路由名只在账号工作线程内分派。 */
	enum class EAccountRoute : uint8 { Health, Login, Heartbeat, Status, Ticket, Read, Write };

	/** 请求快照，只把已复制的数值和文本交给后台线程。 */
	struct FAccountHttpInput
	{
		/** HTTP 带来的鉴权头。 */
		FString Authorization;
		/** 对角色档写入的条件版本。 */
		int64 Revision = INDEX_NONE;
		/** 登录限速按请求来源地址计数。 */
		FString Address;
		/** 请求携带的原始字节。 */
		TArray<uint8> Body;
	};

	/** 原数据库格式及账号状态的唯一运行时实现。 */
	class FAccountStore
	{
	public:
		/** 保持表、索引、密码格式和 BLOB 不变，已有数据库可原地打开。 */
		bool Open(const FString& Path)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
			// 引擎文件层缺少 WAL 共享内存，首次访问前使用单连接独占锁以原样读取旧库。
			return Database.Open(*Path) && Database.Execute(TEXT("PRAGMA locking_mode=EXCLUSIVE"))
				&& Database.Execute(TEXT("PRAGMA busy_timeout=5000"))
				&& Database.Execute(TEXT("PRAGMA journal_mode=WAL"))
				&& Database.Execute(TEXT("CREATE TABLE IF NOT EXISTS accounts(name TEXT PRIMARY KEY, account TEXT NOT NULL UNIQUE,"
					"salt BLOB NOT NULL, hash BLOB NOT NULL, revision INTEGER NOT NULL DEFAULT 0, characters BLOB NOT NULL DEFAULT X'')"));
		}

		/** 工作线程退出后显式关闭 SQLite 并提交 WAL 检查点。 */
		~FAccountStore()
		{
			if (Database.IsValid() && !Database.Close())
				UE_LOG(LogTemp, Error, TEXT("专用服账号数据库关闭失败：%s"), *Database.GetLastError());
		}

		/** 管理入口和隔离联调使用同一套原生账号创建逻辑。 */
		bool Create(FString Name, const FString& Password)
		{
			const TArray<uint8> Bytes = Utf8Bytes(Password);
			uint8 Salt[16] = {}, Hash[32] = {};
			if (!NormalizeName(Name) || !ValidPassword(Bytes) || RAND_bytes(Salt, UE_ARRAY_COUNT(Salt)) != 1 || !Derive(Bytes, Salt, Hash)) return false;
			const FString Account = RandomHex(16);
			FSQLitePreparedStatement Insert(Database, TEXT("INSERT INTO accounts(name,account,salt,hash) VALUES(?,?,?,?)"));
			return !Account.IsEmpty() && Insert.SetBindingValueByIndex(1, Name) && Insert.SetBindingValueByIndex(2, Account)
				&& Insert.SetBindingValueByIndex(3, MakeArrayView(Salt)) && Insert.SetBindingValueByIndex(4, MakeArrayView(Hash)) && Insert.Execute();
		}

		/** 消费一次性票据，将账号档交给游戏线程。 */
		FLxAccountReply Redeem(const FString& Ticket)
		{
			const double Now = FPlatformTime::Seconds();
			FTimedAccount Grant;
			if (!Tickets.RemoveAndCopyValue(Ticket, Grant) || Grant.Expires <= Now) return {401};
			const auto* Login = Logins.Find(Grant.Identity);
			if (!Login || Login->Expires <= Now || HasLease(Login->Identity, Now)) return {401};
			FLxAccountReply Reply = Read(Login->Identity);
			if (Reply.Code != 200) return Reply;
			Reply.Session = RandomHex(32);
			if (Reply.Session.IsEmpty()) return {503};
			Leases.Add(Reply.Session, {Reply.Account, Now + 45.00, Now});
			return Reply;
		}

		/** 只有连接仍持有内部租约时才接受专用服写入。 */
		FLxAccountReply Save(const FString& Session, int64 Revision, const TArray<uint8>& Data, bool bFinal)
		{
			auto* Lease = Leases.Find(Session);
			const double Now = FPlatformTime::Seconds();
			if (!Lease || Lease->Expires <= Now) return {401};
			FLxAccountReply Reply = Write(Lease->Identity, Revision, Data);
			if (Reply.Code == 200)
			{
				if (bFinal) Leases.Remove(Session);
				else Lease->Expires = Now + 45.00;
			}
			return Reply;
		}

		/** 续期或结束游戏连接占用的在线租约。 */
		FLxAccountReply HeartbeatWorld(const FString& Session, bool bClose)
		{
			auto* Lease = Leases.Find(Session);
			const double Now = FPlatformTime::Seconds();
			if (!Lease || Lease->Expires <= Now) return {401};
			if (bClose) Leases.Remove(Session);
			else Lease->Expires = Now + 45.00;
			return {204};
		}

		/** 原客户端 HTTP 入口的业务实现。 */
		FLxAccountReply Dispatch(EAccountRoute Route, const FAccountHttpInput& Input)
		{
			const double Now = FPlatformTime::Seconds();
			if (Route == EAccountRoute::Health) return {200, INDEX_NONE, {}, {}, Utf8Bytes(TEXT("ok"))};
			if (Route == EAccountRoute::Login) return Login(Input, Now);
			const FString Token = Input.Authorization.Len() == 71 && Input.Authorization.StartsWith(TEXT("Bearer "), ESearchCase::CaseSensitive)
				? Input.Authorization.Mid(7) : FString();
			auto* Session = Logins.Find(Token);
			if (!Session || Session->Expires <= Now) return {401};
			if (Route == EAccountRoute::Read) return Read(Session->Identity);
			if (Route == EAccountRoute::Write)
			{
				if (HasLease(Session->Identity, Now)) return {409};
				return Write(Session->Identity, Input.Revision, Input.Body);
			}
			if (Route == EAccountRoute::Ticket)
			{
				if (HasLease(Session->Identity, Now)) return {409};
				for (auto It = Tickets.CreateIterator(); It; ++It)
					if (It.Value().Expires <= Now || It.Value().Identity == Token) It.RemoveCurrent();
				if (Tickets.Num() >= 1024) return {409};
				FString Ticket = RandomHex(32);
				if (Ticket.IsEmpty()) return {503};
				Tickets.Add(Ticket, {Token, Now + 30.00, Now});
				return {200, INDEX_NONE, {}, {}, Utf8Bytes(Ticket)};
			}
			if (Route == EAccountRoute::Heartbeat) Session->LastSeen = Now;
			return {200, INDEX_NONE, {}, {}, Utf8Bytes(Session->LastSeen + 30.00 > Now ? TEXT("{\"online\":true}") : TEXT("{\"online\":false}"))};
		}

	private:
		/** 每个地址的一分钟登录尝试窗口。 */
		struct FAttempt { double Expires = 0.00; int32 Count = 0; };
		/** 工作线程独占的一条数据库连接。 */
		FSQLiteDatabase Database;
		/** 登录会话、一次性票据和游戏租约，全部只由工作线程修改。 */
		TMap<FString, FTimedAccount> Logins, Tickets, Leases;
		/** 登录限速状态。 */
		TMap<FString, FAttempt> Attempts;

		/** 检查并清理过期的占用，物品进度始终由一个写入者提交。 */
		bool HasLease(const FString& Account, double Now)
		{
			bool bFound = false;
			for (auto It = Leases.CreateIterator(); It; ++It)
				if (It.Value().Expires <= Now) It.RemoveCurrent();
				else bFound |= It.Value().Identity == Account;
			return bFound;
		}

		/** 读取原账号表中的版本及角色存档字节。 */
		FLxAccountReply Read(const FString& Account)
		{
			FSQLitePreparedStatement Query(Database, TEXT("SELECT revision,characters FROM accounts WHERE account=?"));
			FLxAccountReply Reply;
			if (!Query.SetBindingValueByIndex(1, Account) || Query.Step() != ESQLitePreparedStatementStepResult::Row
				|| !Query.GetColumnValueByIndex(0, Reply.Revision) || !Query.GetColumnValueByIndex(1, Reply.Archive)) return {500};
			Reply.Code = 200;
			Reply.Account = Account;
			return Reply;
		}

		/** 单 SQL 条件写入，原有 ETag 冲突语义保持不变。 */
		FLxAccountReply Write(const FString& Account, int64 Revision, const TArray<uint8>& Data)
		{
			if (Revision < 0 || Revision == MAX_int64) return {428};
			if (Data.IsEmpty() || Data.Num() > MaxArchiveBytes) return {400};
			FSQLitePreparedStatement Update(Database, TEXT("UPDATE accounts SET revision=revision+1,characters=? WHERE account=? AND revision=?"));
			if (!Update.SetBindingValueByIndex(1, MakeArrayView(Data)) || !Update.SetBindingValueByIndex(2, Account)
				|| !Update.SetBindingValueByIndex(3, Revision) || !Update.Execute()) return {500};
			FSQLitePreparedStatement Changes(Database, TEXT("SELECT changes()"));
			int32 Count = 0;
			if (Changes.Step() != ESQLitePreparedStatementStepResult::Row || !Changes.GetColumnValueByIndex(0, Count)) return {500};
			return Count == 1 ? FLxAccountReply{200, Revision + 1} : FLxAccountReply{412};
		}

		/** 验密并轮换账号令牌，保留原限速、派生和在线占用逻辑。 */
		FLxAccountReply Login(const FAccountHttpInput& Input, double Now)
		{
			for (auto It = Attempts.CreateIterator(); It; ++It)
				if (It.Value().Expires <= Now) It.RemoveCurrent();
			if (!Attempts.Contains(Input.Address) && Attempts.Num() >= 1024) return {429};
			auto& Attempt = Attempts.FindOrAdd(Input.Address, FAttempt{Now + 60.00, 0});
			if (Attempt.Count >= 16) return {429};
			++Attempt.Count;
			const int32 Split = Input.Body.Find(static_cast<uint8>('\n'));
			if (Input.Body.Num() > 161 || Split == INDEX_NONE) return {400};
			const auto AllBytes = MakeArrayView(Input.Body);
			FString Name = ReadUtf8(AllBytes.Left(Split));
			const auto Password = AllBytes.RightChop(Split + 1);
			if (!NormalizeName(Name) || !ValidPassword(Password)) return {401};

			FString Account;
			TArray<uint8> Salt, StoredHash;
			FSQLitePreparedStatement Query(Database, TEXT("SELECT account,salt,hash FROM accounts WHERE name=?"));
			if (!Query.SetBindingValueByIndex(1, Name)) return {500};
			const auto Step = Query.Step();
			if (Step == ESQLitePreparedStatementStepResult::Row)
			{
				if (!Query.GetColumnValueByIndex(0, Account) || !Query.GetColumnValueByIndex(1, Salt)
					|| !Query.GetColumnValueByIndex(2, StoredHash) || Salt.Num() != 16 || StoredHash.Num() != 32) return {500};
			}
			else if (Step != ESQLitePreparedStatementStepResult::Done) return {500};
			else { Salt.SetNumZeroed(16); StoredHash.SetNumZeroed(32); }
			uint8 Hash[32] = {};
			if (!Derive(Password, Salt, Hash)) return {503};
			if (CRYPTO_memcmp(Hash, StoredHash.GetData(), UE_ARRAY_COUNT(Hash)) != 0 || Account.IsEmpty()) return {401};
			if (HasLease(Account, Now)) return {409};
			for (auto It = Logins.CreateIterator(); It; ++It)
				if (It.Value().Expires <= Now || It.Value().Identity == Account) It.RemoveCurrent();
			if (Logins.Num() >= 1024) return {409};
			FLxAccountReply Reply = Read(Account);
			if (Reply.Code != 200) return {503};
			Reply.Session = RandomHex(32);
			if (Reply.Session.IsEmpty()) return {503};
			Logins.Add(Reply.Session, {Account, Now + 86400.00, Now});
			return Reply;
		}
	};

	/** 负责一条后台队列和游戏线程 HTTP 响应的专用服账号运行时。 */
	class FAccountService final : public FRunnable
	{
	public:
		/** 队列里的数据库任务与完成通知。 */
		using FOperation = TUniqueFunction<FLxAccountReply(FAccountStore&)>;

		/** 在关卡初始化时准备数据库，再启动请求工作线程。 */
		bool Initialize(int32 Port, const FString& Path)
		{
			if (!Store.Open(Path)) return false;
			FString Account;
			if (FParse::Value(FCommandLine::Get(), TEXT("LxCreateAccount="), Account))
			{
				const bool bCreated = Store.Create(Account, FPlatformMisc::GetEnvironmentVariable(TEXT("LX_ACCOUNT_CREATE_PASSWORD")));
				UE_LOG(LogTemp, Display, TEXT("LX_ACCOUNT_CREATE %s"), bCreated ? TEXT("OK") : TEXT("FAILED"));
				FPlatformMisc::RequestExitWithStatus(false, bCreated ? 0 : 1);
				return bCreated;
			}
#if WITH_DEV_AUTOMATION_TESTS
			FString SmokeDir;
			if (FParse::Param(FCommandLine::Get(), TEXT("LxSeedAccountSmoke"))
				&& FParse::Value(FCommandLine::Get(), TEXT("LxDedicatedSmokeDir="), SmokeDir)
				&& FPaths::GetCleanFilename(SmokeDir).StartsWith(TEXT("DedicatedSmoke_"))
				&& FPaths::IsSamePath(Path, SmokeDir / TEXT("accounts.db")))
			{
				const FString Password = FPlatformMisc::GetEnvironmentVariable(TEXT("LX_DEDICATED_SMOKE_PASSWORD"));
				if (!Store.Create(TEXT("dedicated-smoke-a"), Password) || !Store.Create(TEXT("dedicated-smoke-b"), Password)) return false;
			}
#endif
			auto& Http = FHttpServerModule::Get();
			Http.SetListenerBindAddress(Port, TEXT("127.0.0.1"));
			Http.StartAllListeners();
			Router = Http.GetHttpRouter(Port, true);
			if (!Router || !Bind(TEXT("/health"), EHttpServerRequestVerbs::VERB_GET, EAccountRoute::Health)
				|| !Bind(TEXT("/v1/login"), EHttpServerRequestVerbs::VERB_POST, EAccountRoute::Login)
				|| !Bind(TEXT("/v1/heartbeat"), EHttpServerRequestVerbs::VERB_POST, EAccountRoute::Heartbeat)
				|| !Bind(TEXT("/v1/session"), EHttpServerRequestVerbs::VERB_GET, EAccountRoute::Status)
				|| !Bind(TEXT("/v1/world-ticket"), EHttpServerRequestVerbs::VERB_POST, EAccountRoute::Ticket)
				|| !Bind(TEXT("/v1/characters"), EHttpServerRequestVerbs::VERB_GET, EAccountRoute::Read)
				|| !Bind(TEXT("/v1/characters"), EHttpServerRequestVerbs::VERB_PUT, EAccountRoute::Write)) return false;
			Wake = FPlatformProcess::GetSynchEventFromPool();
			Thread.Reset(FRunnableThread::Create(this, TEXT("LxAccountStorage")));
			if (!Thread) return false;
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FAccountService::Poll));
			UE_LOG(LogTemp, Display, TEXT("LX_ACCOUNT_LISTEN 127.0.0.1:%d"), Port);
			return true;
		}

		/** 游戏线程提交操作；内部存档优先使用保留的队列容量。 */
		bool Submit(FOperation Operation, FLxAccountCompletion Completion, bool bHttp = false)
		{
			check(IsInGameThread());
			if (!Thread || InFlight >= (bHttp ? HttpQueueLimit : InternalQueueLimit)) return false;
			++InFlight;
			Pending.Enqueue(FJob{MoveTemp(Operation), MoveTemp(Completion)});
			Wake->Trigger();
			return true;
		}

		/** 工作线程按序处理账号、密码校验及 SQLite 条件写。 */
		uint32 Run() override
		{
			for (;;)
			{
				FJob Job;
				while (Pending.Dequeue(Job))
				{
					auto Result = Job.Operation(Store);
					Finished.Enqueue(FCompleted{MoveTemp(Job.Completion), MoveTemp(Result)});
				}
				if (bStopping.Load()) return 0;
				Wake->Wait();
			}
		}

		/** 先解绑路由，最后等待当前数据库任务写完。 */
		~FAccountService()
		{
			if (Router)
				for (const auto& Route : Routes) Router->UnbindRoute(Route);
			FTSTicker::RemoveTicker(Ticker);
			bStopping.Store(true);
			if (Wake) Wake->Trigger();
			if (Thread) Thread->WaitForCompletion();
			Thread.Reset();
			if (Wake) FPlatformProcess::ReturnSynchEventToPool(Wake);
		}

	private:
		/** 当前等待执行的一项后台任务。 */
		struct FJob { FOperation Operation; FLxAccountCompletion Completion; };
		/** 已完成且等游戏线程分派的一项结果。 */
		struct FCompleted { FLxAccountCompletion Completion; FLxAccountReply Result; };
		/** 注册到 UE HTTPServer 的回环路由。 */
		TSharedPtr<IHttpRouter> Router;
		TArray<FHttpRouteHandle> Routes;
		/** 按序执行的后台读写及游戏线程回调队列。 */
		TQueue<FJob, EQueueMode::Spsc> Pending;
		TQueue<FCompleted, EQueueMode::Spsc> Finished;
		/** 游戏线程上的总在途数，包含待交付的结果。 */
		int32 InFlight = 0;
		/** 唯一账号数据库工作线程及休眠事件。 */
		TUniquePtr<FRunnableThread> Thread;
		FEvent* Wake = nullptr;
		TAtomic<bool> bStopping{false};
		FTSTicker::FDelegateHandle Ticker;
		/** 后台任务共享的数据库和会话。 */
		FAccountStore Store;

		/** 把原协议结果转成 UE HTTPServer 的响应。 */
		static void Respond(const FHttpResultCallback& Callback, FLxAccountReply Reply, EAccountRoute Route)
		{
			const bool bText = Route == EAccountRoute::Health || Route == EAccountRoute::Ticket;
			auto Response = FHttpServerResponse::Create(MoveTemp(Reply.Archive), bText ? TEXT("text/plain") : TEXT("application/json"));
			Response->Code = static_cast<EHttpServerResponseCodes>(Reply.Code);
			Response->Headers.Add(TEXT("Cache-Control"), {TEXT("no-store")});
			if (!Reply.Account.IsEmpty()) Response->Headers.Add(TEXT("X-Account-ID"), {MoveTemp(Reply.Account)});
			if (!Reply.Session.IsEmpty()) Response->Headers.Add(TEXT("X-Session-Token"), {MoveTemp(Reply.Session)});
			if (Reply.Revision >= 0) Response->Headers.Add(TEXT("ETag"), {FString::Printf(TEXT("\"%lld\""), Reply.Revision)});
			Callback(MoveTemp(Response));
		}

		/** 保留现有外部 URI，内部存档接口仅通过进程内调用。 */
		bool Bind(const TCHAR* Path, EHttpServerRequestVerbs Verb, EAccountRoute Route)
		{
			auto Handle = Router->BindRoute(FHttpPath(Path), Verb, FHttpRequestHandler::CreateLambda(
				[this, Route](const FHttpServerRequest& Request, const FHttpResultCallback& OnComplete)
				{
					if (Request.Body.Num() > MaxArchiveBytes) { Respond(OnComplete, {413}, Route); return true; }
					FAccountHttpInput Input{Header(Request, TEXT("Authorization")), ParseRevision(Header(Request, TEXT("If-Match"))),
						Request.PeerAddress ? Request.PeerAddress->ToString(false) : FString(), Request.Body};
					if (!Submit([Route, Input = MoveTemp(Input)](FAccountStore& Account) { return Account.Dispatch(Route, Input); },
						[OnComplete, Route](FLxAccountReply&& Reply) { Respond(OnComplete, MoveTemp(Reply), Route); }, true))
						Respond(OnComplete, {503}, Route);
					return true;
				}));
			if (!Handle) return false;
			Routes.Add(MoveTemp(Handle));
			return true;
		}

		/** 在游戏线程发送 HTTP 结果及触发控制器回调。 */
		bool Poll(float)
		{
			FCompleted Entry;
			while (Finished.Dequeue(Entry))
			{
				--InFlight;
				if (Entry.Completion) Entry.Completion(MoveTemp(Entry.Result));
			}
			return true;
		}
	};

}

/** 仅在专用服务器需要时加载的账号实现模块。 */
class FLxDedicatedAccountRuntimeModule final : public IModuleInterface, public ILxDedicatedAccountBackend
{
public:
	/** 注册同进程账号接口，加载模块本身不启动任何监听。 */
	void StartupModule() override
	{
		IModularFeatures::Get().RegisterModularFeature(FeatureName(), this);
	}

	/** 解绑 HTTP 和工作线程后注销接口。 */
	void ShutdownModule() override
	{
		Stop();
		IModularFeatures::Get().UnregisterModularFeature(FeatureName(), this);
	}

	/** 准备现有 SQLite 并启动账号服务。 */
	bool Start(int32 Port, const FString& DatabasePath) override
	{
		if (Service) return true;
		if (Port < 1 || Port > 65535 || DatabasePath.IsEmpty()) return false;
		auto NewService = MakeUnique<FAccountService>();
		if (!NewService->Initialize(Port, DatabasePath)) return false;
		Service = MoveTemp(NewService);
		return true;
	}

	/** 检查服务是否已经启动。 */
	bool IsRunning() override { return Service.IsValid(); }

	/** 停止服务并等待后台提交。 */
	void Stop() override { Service.Reset(); }

	/** 将进场票据交给账号线程兑换。 */
	bool Redeem(FString Ticket, FLxAccountCompletion Completion) override
	{
		return Service && Service->Submit([Ticket = MoveTemp(Ticket)](FAccountStore& Store)
			{ return Store.Redeem(Ticket); }, MoveTemp(Completion));
	}

	/** 条件写入角色，最终提交成功时释放租约。 */
	bool Save(FString Session, int64 Revision, FString Archive, bool bFinal, FLxAccountCompletion Completion) override
	{
		return Service && Service->Submit([Session = MoveTemp(Session), Revision, Archive = MoveTemp(Archive), bFinal](FAccountStore& Store)
			{ return Store.Save(Session, Revision, Utf8Bytes(Archive), bFinal); }, MoveTemp(Completion));
	}

	/** 刷新当前角色的在线租约。 */
	bool Renew(FString Session, FLxAccountCompletion Completion) override
	{
		return Service && Service->Submit([Session = MoveTemp(Session)](FAccountStore& Store)
			{ return Store.HeartbeatWorld(Session, false); }, MoveTemp(Completion));
	}

	/** 异步释放不再使用的角色租约。 */
	void Release(FString Session) override
	{
		if (Service && !Session.IsEmpty())
			Service->Submit([Session = MoveTemp(Session)](FAccountStore& Store)
				{ return Store.HeartbeatWorld(Session, true); }, {});
	}

private:
	/** 模块拥有唯一的监听与后台工作线程。 */
	TUniquePtr<FAccountService> Service;
};

IMPLEMENT_MODULE(FLxDedicatedAccountRuntimeModule, LxDedicatedAccountRuntime)
