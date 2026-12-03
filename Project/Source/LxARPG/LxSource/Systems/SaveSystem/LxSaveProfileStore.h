#pragma once

#include "CoreMinimal.h"
#include "LxSaveProfiles.h"
#include "LxSaveProfileStore.generated.h"

class ULxGameSaveData;

/** 服务器确认角色归档后，本地目录方可切换到该提交。 */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FLxWriteAccountCharacterArchive, const FString&, FString&);

/** 管理独立角色档、地图档和双副本目录；所有写入通过目录切换后才可见。 */
UCLASS(BlueprintType, DisplayName="多存档仓库")
class LXARPG_API ULxSaveProfileStore : public UObject
{
	GENERATED_BODY()
public:
	/** 加载目录；默认迁移旧档，维护工具可先只读加载，完成备份后再显式转换。 */
	bool Initialize(const FString& InPrefix, int32 InUserIndex, const FString& LegacySlot, bool bMigrateLocations = true);
	/** 将当前账号的角色快照导入本机，保留同账号的本地地图。 */
	bool ImportCharacterArchive(const FString& Json);
	/** 绑定通过已登录账号提交个人角色进度的接口。 */
	void SetCharacterArchiveWriter(FLxWriteAccountCharacterArchive Writer) { ArchiveWriter = MoveTemp(Writer); }
	/** 生成两组独立的精简压缩快照，逐项回读比较后更新双目录，保留原有进度与时间。 */
	bool CompactStorage();
	/** 获取已验证的目录，返回空表示损坏或未初始化。 */
	UFUNCTION(BlueprintPure, Category="存档|目录", DisplayName="获取存档目录")
	ULxSaveCatalog* GetCatalog() const { return Catalog; }
	/** 获取读取失败原因，可直接显示在菜单中。 */
	UFUNCTION(BlueprintPure, Category="存档|目录", DisplayName="获取存档错误")
	FString GetLastError() const { return LastError; }
	/** 只读加载一个角色，不修改最后游玩记录或任何快照。 */
	ULxCharacterProfileSave* ReadCharacter(const FGuid& ID);
	/** 只读加载地图状态，不组合角色；旧目录的元数据镜像用于兼容补齐。 */
	ULxGameSaveData* ReadWorld(const FGuid& WorldID);
	/** 组合角色与地图数据，为现有存档组件提供一次会话的独立缓存。 */
	ULxGameSaveData* ReadSession(const FGuid& CharacterID, const FGuid& WorldID);
	/** 创建初始角色档，允许同一角色类型创建多个实例。 */
	FGuid CreateCharacter(const FString& Name, const FLxCharacterSaveRecord& Record);
	/** 删除指定角色目录项并清除继续目标，地图快照不受影响。 */
	bool DeleteCharacter(const FGuid& CharacterID);
	/** 创建没有单位覆盖数据的新地图档，位置由该地图独立管理。 */
	FGuid CreateWorld(const FString& Name);
	/** 仅删除指定地图目录项，保留所有角色快照并清除失效的地图引用。 */
	bool DeleteWorld(const FGuid& WorldID);
	/** 记录正式开始游玩的时间，不改变原有继续游戏的已保存角色地图组合。 */
	bool RecordWorldVisit(const FGuid& WorldID, const FGuid& CharacterID = FGuid());
	/** 写出角色与地图新快照，两者都成功后再提交目录；失败保留上次完整记录。 */
	bool SaveSession(const FGuid& CharacterID, const FGuid& WorldID, const ULxGameSaveData* Session, double AdditionalPlaySeconds = 0.00);
	/** 仅提交指定角色的个人进度，不改写本机地图、最近地图和继续游戏组合。 */
	bool SaveCharacterOnly(const FGuid& CharacterID, const FLxCharacterSaveRecord& Record);
	/** 仅正式成功进入游戏后记录最后游玩的组合。 */
	bool MarkPlayed(const FGuid& CharacterID, const FGuid& WorldID);
private:
	/** 序列化候选目录中的角色档并交给账号服务。 */
	bool WriteCharacterArchive(const ULxSaveCatalog& Next);
	/** 只在角色快照改变时调用的同步接口。 */
	FLxWriteAccountCharacterArchive ArchiveWriter;
	/** 从账号档读取的专用服下线位置，本地模式保存角色时原样保留。 */
	TMap<FGuid, FLxPlayerLogoutLocation> AccountDedicatedLocations;
	/** 事务迁移旧角色下线位置与地图元数据，原快照由双目录回收策略保留。 */
	bool MigrateWorldLocations();
	/** 在新槽位中完成位置迁移和内容精简，验证全部快照后仅提交一次目录。 */
	bool RewriteSnapshots();
	/** 双目录交替提交并回读验证，成功后替换内存目录。 */
	bool CommitCatalog(ULxSaveCatalog* Next);
	/** 检查目录身份、槽位和所引用快照是否完整。 */
	bool ValidateCatalog(const ULxSaveCatalog* Data) const;
	/** 创建本仓库独占的新快照槽位。 */
	FString NewSlot(const TCHAR* Kind) const;
	/** 当前成功提交的目录。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="存档|目录", DisplayName="当前目录")
	TObjectPtr<ULxSaveCatalog> Catalog;
	/** 文件命名前缀，自动化测试使用随机值隔离真实存档。 */
	FString Prefix;
	/** 平台存档用户索引。 */
	int32 UserIndex = 0;
	/** 当前有效目录副本，下一次写另一个槽。 */
	int32 CatalogSide = 0;
	/** 最近失败原因。 */
	FString LastError;
};
