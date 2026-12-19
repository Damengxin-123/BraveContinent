#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxLevelSettings.generated.h"

/** 常驻关卡的项目设置，启动时由游戏模式读取。 */
UCLASS(NotBlueprintable, DisplayName="关卡配置", HideCategories=(Actor, Input, Collision, Rendering, Replication, Networking, Physics, HLOD, DataLayers, WorldPartition, LevelInstance, Cooking, LOD, Navigation, Tags, AssetUserData, Events, Transform, TransformCommon, Tick, "Actor Tick"))
class LXARPG_API ALxLevelSettings final : public AActor
{
	GENERATED_BODY()
public:
	/** 无需场景组件，始终随关卡加载。 */
	ALxLevelSettings()
	{
#if WITH_EDITORONLY_DATA
		bIsSpatiallyLoaded = false;
#endif
	}

#if WITH_EDITOR
	/** 避免配置因远离玩家而被卸载。 */
	virtual bool CanChangeIsSpatiallyLoadedFlag() const override { return false; }
#endif

	/** 勾选后单机直接控制临时旅人，不登录、不存档。取消后下次启动进入玩法测试，登录并同步数据。 */
	UPROPERTY(EditInstanceOnly, Category="启动设置", DisplayName="启用场景测试")
	bool bSceneTest = true;
};
