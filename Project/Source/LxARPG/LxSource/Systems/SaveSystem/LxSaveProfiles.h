#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LxCharacterSaveData.h"
#include "LxWorldSaveData.h"
#include "LxSaveProfiles.generated.h"

/** 目录中的通用存档摘要，档案 ID 与角色种类标签相互独立。 */
USTRUCT(BlueprintType, DisplayName="存档摘要")
struct LXARPG_API FLxSaveProfile
{
	GENERATED_BODY()
	/** 档案稳定身份；同类型角色也拥有不同 ID。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="档案ID")
	FGuid ID;
	/** 用户可见名称。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="存档名称")
	FString Name;
	/** 目录当前引用的完整快照槽位。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="快照槽位")
	FString Slot;
	/** 最近成功保存时间，统一使用 UTC。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="保存时间")
	FDateTime SavedAt;
	/** 角色或地图档最初创建的 UTC 时间；旧目录缺少此字段时保持未记录。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="创建时间")
	FDateTime CreatedAt;
	/** 兼容旧界面的最后打开时间镜像，普通保存不再推进此时间。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="最后游玩时间")
	FDateTime LastPlayedAt;
	/** 地图最近成功打开时间的目录镜像，正式数据保存在地图快照内。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="最后打开时间")
	FDateTime LastOpenedAt;
	/** 地图档累计正式游玩秒数；持久化时保留小数点后两位，不计菜单和加载时间。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="游玩总时长（秒）", meta=(Units="s", ClampMin="0.00"))
	double TotalPlaySeconds = 0.00;
	/** 最近使用的地图档，仅角色摘要使用。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="最近地图档ID")
	FGuid LastWorldID;
};

/** 全局目录仅保存索引，不加载地图单位即可列出存档。 */
UCLASS(BlueprintType, DisplayName="存档目录")
class LXARPG_API ULxSaveCatalog : public USaveGame
{
	GENERATED_BODY()
public:
	/** 缺失版本字段按旧版读取；新目录由仓库显式写入版本二，避免默认值变更误判旧档。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="格式版本")
	int32 Version = 1;
	/** 双目录副本使用的递增提交序号。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="提交序号")
	int64 Revision = 0;
	/** 独立角色档案列表。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="角色存档")
	TArray<FLxSaveProfile> Characters;
	/** 独立地图档案列表。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="地图存档")
	TArray<FLxSaveProfile> Worlds;
	/** 最后成功保存的正式会话角色；仅浏览、新建或进入游戏不会修改继续目标。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="最后游玩角色")
	FGuid LastCharacterID;
	/** 最后成功保存的正式会话地图档，与角色身份在同一次目录提交中更新。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|目录", DisplayName="最后游玩地图")
	FGuid LastWorldID;
};

/** 单个角色的独立文件，地图单位不会进入该文件。 */
UCLASS(BlueprintType, DisplayName="独立角色存档")
class LXARPG_API ULxCharacterProfileSave : public USaveGame
{
	GENERATED_BODY()
public:
	/** 缺失版本字段按旧版读取；新角色由仓库显式写入版本二以持久保存版本标记。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|角色", DisplayName="格式版本")
	int32 Version = 1;
	/** 此文件所属档案的独立 ID。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|角色", DisplayName="角色档案ID")
	FGuid ID;
	/** 个人进度、唯一角色索引和外观；旧位置仅用于一次性迁移并在新文件中清空。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="存档|角色", DisplayName="角色记录")
	FLxCharacterSaveRecord Record;
};

/** 账号快照中的一个角色，不含本机槽名和地图状态。 */
USTRUCT()
struct FLxAccountCharacterRecord
{
	GENERATED_BODY()

	/** 独立角色档案身份。 */
	UPROPERTY()
	FGuid ID;
	/** 玩家可见的角色档案名称。 */
	UPROPERTY()
	FString Name;
	/** 仅专用服务器更新的下线位置，旧档默认没有坐标。 */
	UPROPERTY()
	FLxPlayerLogoutLocation DedicatedLocation;
	/** 用原来的角色存档结构承载背包、装备、任务和职业等个人进度。 */
	UPROPERTY()
	FLxCharacterSaveRecord Record;
};

/** 登录服务器保存的完整账号角色集合。 */
USTRUCT()
struct FLxAccountCharacterArchive
{
	GENERATED_BODY()

	/** 角色同步格式版本。 */
	UPROPERTY()
	int32 Version = 1;
	/** 账号名下的所有角色档案。 */
	UPROPERTY()
	TArray<FLxAccountCharacterRecord> Characters;
};
