#pragma once

#include "Engine/StaticMeshActor.h"
#include "GameplayTagContainer.h"
#include "LxRuneResource.generated.h"

class ALxBaseCharacter;

/** 可由采集符文收取材料的场景资源。 */
UCLASS(Abstract, Blueprintable, meta=(DisplayName="符文采集资源"))
class LXARPG_API ALxRuneResource : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    /** 启用服务器管理的采集节点。 */
    ALxRuneResource();
    /** 在背包成功收取后扣减剩余储量。 */
    bool Gather(ALxBaseCharacter* Character, bool bMining, int32 Amount);
protected:
    /** 本节点可采的剩余材料份数。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="材料储量", ClampMin="1"))
    int32 Stock = 4;
    /** 收取后进入背包的材料。 */
    UPROPERTY(EditAnywhere, Category="采集", meta=(DisplayName="产出材料", Categories="物品.材料"))
    FGameplayTag Reward;
private:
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
