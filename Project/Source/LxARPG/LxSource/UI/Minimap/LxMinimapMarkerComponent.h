#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxMinimapTypes.h"
#include "LxMinimapMarkerComponent.generated.h"

/** 挂到地点、NPC或任务对象上的小地图标记，无需组件逐帧更新。 */
UCLASS(ClassGroup=(HUD), meta=(BlueprintSpawnableComponent, DisplayName="小地图标记", Category="HUD|小地图"),
    HideCategories=(Collision, Physics, Navigation, Replication, Cooking, AssetUserData, ComponentTick, Tags))
class LXARPG_API ULxMinimapMarkerComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    /** 默认禁用逐帧逻辑；读取标记时自动使用对象当前位置。 */
    ULxMinimapMarkerComponent();

    /** 编辑图标、类别、边缘箭头及任务筛选，位置由组件自动提供。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD|小地图", meta=(DisplayName="地图标记", ShowOnlyInnerProperties))
    FLxMinimapMarker Marker;

    /** 获取当前标记，将引擎世界坐标统一换算为米。 */
    UFUNCTION(BlueprintPure, Category="HUD|小地图", meta=(DisplayName="获取地图标记"))
    FLxMinimapMarker GetMarker() const;

protected:
    /** 游戏开始时向当前世界的注册表登记。 */
    virtual void BeginPlay() override;

    /** 组件移除、对象销毁或关卡卸载时解除登记。 */
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
