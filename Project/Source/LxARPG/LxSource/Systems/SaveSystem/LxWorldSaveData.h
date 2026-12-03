#pragma once

#include "CoreMinimal.h"
#include "LxWorldSaveData.generated.h"

class AController;
class APlayerController;
class UWorld;

/** 主机身份只取服务器首个本地控制器，不把客户端或角色类型误认为主机。 */
namespace LxWorldSave
{
	/** 获取当前主机控制器，专用服务器没有本地主机。 */
	LXARPG_API APlayerController* GetHostController(const UWorld* World);
	/** 查询一个控制器是否拥有地图公共的主机位置。 */
	LXARPG_API bool IsHostController(const AController* Controller);
}

/** 地图内玩家的下线位置，长度统一以米保存，不依赖角色种族或配置标签。 */
USTRUCT(BlueprintType, DisplayName="地图玩家下线位置")
struct LXARPG_API FLxPlayerLogoutLocation
{
	GENERATED_BODY()
	/** 规范基础关卡路径，防止把另一地图的位置用于当前关卡。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="所属关卡")
	FSoftObjectPath LevelPath;
	/** 玩家世界坐标，单位为米，写入时保留两位小数。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="下线位置（米）", meta=(Units="m"))
	FVector LocationMeters = FVector::ZeroVector;
	/** 玩家下线朝向，写入时保留两位小数。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="下线朝向", meta=(Units="deg"))
	FRotator Rotation = FRotator::ZeroRotator;
	/** 记录是否包含可使用的位置，零坐标本身仍然合法。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="已记录下线位置")
	bool bHasLocation = false;
	/** 从引擎厘米变换采集，统一转换成保留两位小数的米坐标。 */
	bool Capture(const FTransform& Transform, const FSoftObjectPath& InLevelPath);
	/** 检查记录完整且没有无效浮点数。 */
	bool IsValid() const;
	/** 在引擎创建角色的边界处转换回厘米，缩放由角色蓝图决定。 */
	FTransform ToEngineTransform() const;
};

/** 地图档自身的元数据和玩家位置；角色档案只保留个人进度与外观。 */
USTRUCT(BlueprintType, DisplayName="地图存档状态")
struct LXARPG_API FLxWorldSaveState
{
	GENERATED_BODY()
	/** 地图档案的稳定身份。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图", DisplayName="地图存档身份")
	FGuid WorldID;
	/** 地图最初创建的 UTC 时间，保存和打开都不改写。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图", DisplayName="创建时间")
	FDateTime CreatedAt;
	/** 最近成功打开地图的 UTC 时间，普通保存不会改变。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图", DisplayName="最后打开时间")
	FDateTime LastOpenedAt;
	/** 正式游玩累计秒数，保留两位小数，排除主菜单及加载等待。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图", DisplayName="累计游玩时长（秒）", meta=(Units="s", ClampMin="0.00"))
	double TotalPlaySeconds = 0.00;
	/** 主机共用位置，主机更换角色档案后仍从这里创建角色。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="主机下线位置")
	FLxPlayerLogoutLocation HostLocation;
	/** 客户端按唯一角色档案 GUID 保存位置，相同类型的不同角色不会共享。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="存档|地图位置", DisplayName="客户端角色下线位置")
	TMap<FGuid, FLxPlayerLogoutLocation> ClientLocations;
	/** 记录一个玩家的位置；主机位置与角色索引无关，客户端必须有合法索引。 */
	bool RecordPlayerLocation(const FGuid& CharacterIndex, bool bHost, const FLxPlayerLogoutLocation& Location);
	/** 主机读取地图公共位置，客户端优先匹配自身角色索引，否则回退到主机位置。 */
	const FLxPlayerLogoutLocation* FindPlayerLocation(const FGuid& CharacterIndex, bool bHost) const;
};
