#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxChestInteractionActor.generated.h"
class UStaticMeshComponent;
class UBoxComponent;
class ULxInteractiveUnitComponent;
class ULxBreakableComponent;

/** 宝箱外观载体；所有交互与开合功能由交互功能组件承担。 */
UCLASS(Blueprintable, meta=(DisplayName="宝箱交互"), HideCategories=(Input, HLOD, Replication, Actor, Cooking, DataLayers))
class LXARPG_API ALxChestInteractionActor : public AActor
{
    GENERATED_BODY()
public:
    /** 创建仅有箱体和盖子的两网格结构与统一功能组件。 */
    ALxChestInteractionActor();
    /** 绑定耐久破坏表现，并让现有箱体参与武器扫掠。 */
    virtual void PostInitializeComponents() override;
    /** 编辑器中刷新已有部件，不重复创建网格或碰撞。 */
    virtual void OnConstruction(const FTransform& Transform) override;
    /** 宝箱主体的现成静态网格。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="宝箱外观", meta=(DisplayName="箱体"))
    TObjectPtr<UStaticMeshComponent> Body;
    /** 具有独立轴心的盖子网格。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="宝箱外观", meta=(DisplayName="盖子"))
    TObjectPtr<UStaticMeshComponent> Lid;
    /** 蓝图中可编辑大小与相对位置的查询盒体；不参与实体阻挡。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="交互范围", meta=(DisplayName="交互范围"))
    TObjectPtr<UBoxComponent> InteractionRange;
    /** 唯一交互功能入口，库存、范围、表现均在组件中配置。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="交互功能", meta=(DisplayName="交互功能组件"))
    TObjectPtr<ULxInteractiveUnitComponent> InteractionFunctions;

    /** 处理攻击伤害和可复用耐久。 */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="宝箱|破坏", meta=(DisplayName="可破坏组件"))
    TObjectPtr<ULxBreakableComponent> Breakable;

    /** 恢复开箱后的耐久和破坏外观。 */
    void RestoreChestAppearance(bool bOpened, bool bBroken);

protected:
    /** 蓝图可替换破盖网格、生成碎片和控制额外破坏表现。 */
    UFUNCTION(BlueprintImplementableEvent, Category="宝箱|破坏", DisplayName="宝箱已破坏")
    void OnChestBroken();

private:
    /** 权威端结算宝箱，并在所有端更新破盖表现。 */
    UFUNCTION()
    void HandleBroken();
    /** 客户端复用原盖子恢复显示和碰撞。 */
    void RestoreLid();

};
