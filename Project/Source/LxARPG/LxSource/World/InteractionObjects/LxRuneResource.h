#pragma once

#include "Engine/StaticMeshActor.h"
#include "GameplayTagContainer.h"
#include "LxRuneResource.generated.h"

class ALxBaseCharacter;
class ULxInteractableComponent;

/** 可由采集符文收取材料的场景资源。 */
UCLASS(Abstract, Blueprintable, meta=(DisplayName="符文采集资源"))
class LXARPG_API ALxRuneResource : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    /** 启用服务器管理的采集节点。 */
    ALxRuneResource();
    /** 在背包成功收取后扣减剩余储量。 */
    bool Gather(ALxBaseCharacter* Character, bool bMining, int32 Amount, bool bEnhancedGather = false);
    /** 同步资源储量，用于拾取入口的本地提示。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    /** 保存本轮资源的初始储量，供后续自然补货。 */
    virtual void BeginPlay() override;
    /** 分区卸载时取消补货和时段监听。 */
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** 校验库存、采集熟练要求及世界时段。 */
    bool CanGather(bool bEnhancedGather) const;
    /** 在主机扣减、补货及客户端库存同步后刷新提示。 */
    UFUNCTION()
    virtual void OnStockChanged();
    /** 本节点可采的剩余材料份数。 */
    UPROPERTY(EditAnywhere, ReplicatedUsing=OnStockChanged, Category="采集", meta=(DisplayName="材料储量", ClampMin="1"))
    int32 Stock = 4;
    /** 收取后进入背包的材料。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="产出材料", Categories="物品.材料"))
    FGameplayTag Reward;
    /** 成功采到主要材料时可能同时获得的一份伴生材料。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="伴生产出", Categories="物品.材料"))
    FGameplayTag CompanionReward;
    /** 每次成功采集获得伴生材料的概率。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="伴生概率", ClampMin="0.00", ClampMax="1.00"))
    float CompanionRewardChance = 0.00f;
    /** 对应深伐或裂矿。普通采集不能取走这类资源。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="需要采集修饰符文"))
    bool bRequiresEnhancedGather = false;
    /** 星陨坑等特殊矿点仅在世界夜间提供产物。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="仅夜间可采"))
    bool bNightOnly = false;
    /** 采尽后的补货时间。零沿用一次性资源行为。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="补货时间（秒）", ClampMin="0.00", Units="s"))
    float RestockSeconds = 0.00f;
private:
    /** 到期时恢复初始储量。 */
    void RestoreStock();
    /** 补货只恢复场景设定的储量。 */
    int32 InitialStock = 0;
    /** 仅由权威端持有的补货计时器。 */
    uint64 RestockTimer = 0;
    /** 防止背包通知在同次结算期间重复采集。 */
    bool bGathering = false;
};

/** 可用伐木符文采集的树木。 */
UCLASS(meta=(DisplayName="可采树木"))
class LXARPG_API ALxRuneTimber : public ALxRuneResource
{
    GENERATED_BODY()
public:
    /** 选择树木模型和木材产出。 */
    ALxRuneTimber();
};

/** 可用采矿符文采集的矿脉。 */
UCLASS(meta=(DisplayName="可采矿脉"))
class LXARPG_API ALxRuneVein : public ALxRuneResource
{
    GENERATED_BODY()
public:
    /** 选择矿石模型和矿物产出。 */
    ALxRuneVein();
};

/** 可直接拾取的松散矿晶，共用矿物的储量、补货和时段规则。 */
UCLASS(meta=(DisplayName="可拾取矿晶"))
class LXARPG_API ALxRuneVeinPickup : public ALxRuneVein
{
    GENERATED_BODY()
public:
    /** 建立矿晶的普通拾取入口。 */
    ALxRuneVeinPickup();
    /** 检查当前时段和剩余储量，供交互菜单及主机使用。 */
    bool CanPickUp() const { return Reward.IsValid() && CanGather(false); }
    /** 返回一次拾取的材料标签。 */
    FGameplayTag GetPickupReward() const { return Reward; }
protected:
    /** 使用跨联机实例路径稳定的共享交互树。 */
    virtual void PostInitializeComponents() override;
    /** 监听世界历法变化，使留在交互范围内的角色也可在入夜后拾取。 */
    virtual void BeginPlay() override;
    /** 更新库存变化后的入口。 */
    virtual void OnStockChanged() override;
private:
    /** 共用物品传递流程的交互组件。 */
    UPROPERTY(VisibleAnywhere, Category="采集", meta=(DisplayName="拾取交互"))
    TObjectPtr<ULxInteractableComponent> PickupInteraction;
    /** 仅在可用状态变动时更新入口。 */
    bool bWasAvailable = false;
};
