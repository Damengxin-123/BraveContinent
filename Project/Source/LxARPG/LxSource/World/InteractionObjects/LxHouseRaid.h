#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxHouseRaid.generated.h"

class ALxAICharacter;
class ALxPlayerBuilding;
class ALxPlayerCharacter;

/** 单个袭击者的临时状态，不保存怪物实例。 */
struct FLxHouseAttacker
{
    /** 由世界持有的怪物。 */
    TWeakObjectPtr<ALxAICharacter> Mob;
    /** 本次接近方向。 */
    FVector Direction = FVector::ZeroVector;
    /** 下一次建筑打击时间（秒）。 */
    double NextStrike = 0.00;
};

/** 服务端住宅袭击和民用塔，共用怪物角色及玩家的效果结算通道。 */
UCLASS(meta=(DisplayName="野外住宅袭击"), HideCategories=(Activation,Tags,Collision,ComponentTick))
class LXARPG_API ULxHouseRaid : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 设置低频巡检和默认怪物。 */
    ULxHouseRaid();
    /** 使用已加载的城内区域及住宅安全区触发盒预判选址。中心为引擎世界坐标。 */
    static bool IsWildSite(UWorld* World, FVector Center, float Side=16.00f);
    /** 返回服务端同步的区域判定。 */
    UFUNCTION(BlueprintPure,Category="住宅|袭击",meta=(DisplayName="住宅位于野外"))
    bool IsWilderness() const { return bWild; }
    /** 当前是否有袭击者。 */
    UFUNCTION(BlueprintPure,Category="住宅|袭击",meta=(DisplayName="住宅正在遭袭"))
    bool IsRaiding() const { return bRaiding; }
    /** 记录住宅的网络状态。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 仅服务端启动定时调度。 */
    virtual void BeginPlay() override;
    /** 清理在场怪物与定时器。 */
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    /** 仅在袭击期间提交遵守角色碰撞的移动输入。 */
    virtual void TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* Fn) override;
    /** 是否启用本住宅的袭击。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|袭击", meta=(DisplayName="启用野外袭击"))
    bool Enabled = true;
    /** 应当是可受击、可正常死亡的怪物。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|袭击", meta=(DisplayName="袭击怪物"))
    TSoftClassPtr<ALxAICharacter> Monster;
    /** 房主在场时累计的间隔。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|袭击", meta=(DisplayName="袭击间隔（秒）",ClampMin="1"))
    float Interval = 600.00f;
    /** 以地块中心为基准。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|袭击", meta=(DisplayName="房主在场距离（米）",ClampMin="1"))
    float Presence = 40.00f;
    /** 同一波的最长活动时间。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|袭击", meta=(DisplayName="袭击时长（秒）",ClampMin="1"))
    float Duration = 60.00f;
    /** 距离塔顶的有效射程。 */
    UPROPERTY(EditDefaultsOnly, Category="住宅|防御塔", meta=(DisplayName="射程（米）",ClampMin="1"))
    float Range = 12.00f;
    /** 单次魔法攻击的基础伤害占来袭怪物最大生命的比例，再按战斗系统结算。 */
    UPROPERTY(EditDefaultsOnly,Category="住宅|防御塔",meta=(DisplayName="单次伤害比例",ClampMin="0.01",ClampMax="1"))
    float ShotFraction = 0.12f;
private:
    /** 由服务端更新的区域和波次状态。 */
    UPROPERTY(Replicated) bool bWild = false;
    UPROPERTY(Replicated) bool bRaiding = false;
    /** 周期巡检、已累计的在线时间、袭击结束时间及塔齐射时间。 */
    uint64 Timer = 0;
    /** 最近一次巡检的实际游戏秒；跨帧延迟时按时间差累计。 */
    double LastPollSeconds = 0.00;
    /** 已累计有效在线时间，单位秒。 */
    double Elapsed = 0.00;
    double Deadline = 0.00;
    double NextShot = 0.00;
    /** 仅管理本住宅生成的怪物。 */
    TArray<FLxHouseAttacker> Attackers;
    /** 检查房主、安全区、生命周期与攻击时机。 */
    void Poll();
    /** 把一波袭击者的生成请求依次加入世界队列。 */
    void BeginWave(ALxPlayerBuilding& House, ALxPlayerCharacter& Player, FVector Center);
    /** 从本波剩余的候选方向中生成至多一只袭击者。 */
    void SpawnWaveAttacker(ALxPlayerBuilding& House, ALxPlayerCharacter& Player, FVector Center, int32 Start, int32& NextDirection);
    /** 清理存活的袭击怪，死亡处理交给原角色。 */
    void StopWave();
    /** 本波请求尚未全部执行。 */
    bool bWaveSpawnPending = false;
    /** 中止波次时递增，作废该波的剩余创建请求。 */
    uint32 WaveRevision = 0;
    /** 前往可攻击的建筑，按接触位置踩踏农田。 */
    void Approach(ALxPlayerBuilding& House, FLxHouseAttacker& Unit, double Now);
    /** 每座塔挑选可见袭击者。 */
    void Defend(ALxPlayerBuilding& House, ALxPlayerCharacter& Player);
    /** 同步短暂的魔法光束与命中闪光。 */
    UFUNCTION(NetMulticast,Unreliable) void Pulse(FVector Start,FVector End,bool Tower);
};
