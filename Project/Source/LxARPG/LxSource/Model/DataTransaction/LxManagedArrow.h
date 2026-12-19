#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "LxManagedArrow.generated.h"

/** 由服务器推进和结算命中的猎弓箭矢。 */
UCLASS(DisplayName="战斗箭矢")
class LXARPG_API ALxManagedArrow : public AActor
{
    GENERATED_BODY()
public:
    /** 建立可复制的箭体。 */
    ALxManagedArrow();
    /** 记录实际发射者，支持没有旧角色基类的战斗参与者。 */
    TWeakObjectPtr<AActor> Shooter;
    /** 按本次已经结算的弹药和拉弦比例设置飞行及伤害。 */
    void Configure(float Draw, bool bMagic, FGameplayTag Ammo = {}, FName LauncherId = NAME_None);

    /** 远程武器的暴击提升只在实体箭的首次结算时读取。 */
    float GetCriticalChanceBonus() const { return CriticalChanceBonus; }
    /** 检查允许用作普通弓箭弹药的背包物品。 */
    static bool IsPhysicalAmmo(FGameplayTag Ammo);
    /** 扫掠本帧航段并结算首次碰撞。 */
    virtual void Tick(float DeltaSeconds) override;
private:
    /** 向指定角色投递单次箭矢伤害，允许为实体弹药附加穿透。 */
    bool ApplyArrowDamage(AActor* Target, float Amount, FVector Point, bool bInitialHit, bool bBlocked = false);
    /** 每次由原施射者结算流血，保留击杀归属。 */
    void TickBleeding();
    /** 本次发射随箭体携带的已扣除弹药，不依赖施射者后续切换。 */
    FGameplayTag ConsumedAmmo;
    /** 实体箭离弦时的弓标识，后续换装不改变已经飞行的箭。 */
    FName Launcher = NAME_None;
    /** 海风猎弓的远程暴击加成，以 0 至 1 表示。 */
    float CriticalChanceBonus = 0.00f;
    /** 流血跟踪弱引用，离开世界或死亡后立即停止。 */
    TWeakObjectPtr<AActor> BleedingTarget;
    /** 每秒结算一次流血。 */
    FTimerHandle BleedingTimer;
    /** 锯齿箭共结算三个流血周期。 */
    int32 BleedingTicksRemaining = 0;
    /** 剩余射程，单位为米。 */
    float RemainingMeters = 0.00f;
    /** 当前箭速，单位为米每秒。 */
    float Speed = 0.00f;
    /** 本次命中基础伤害。 */
    float Damage = 0.00f;
};
