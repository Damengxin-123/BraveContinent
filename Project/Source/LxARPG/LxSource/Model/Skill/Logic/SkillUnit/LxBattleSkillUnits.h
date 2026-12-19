#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LxDirectHitAreaSkillUnitActor.h"
#include "LxSummonCreatureSkillUnitActor.h"
#include "LxStraightProjectileSkillUnitActor.h"
#include "LxSingleRaySkillUnitActor.h"
#include "LxBattleSkillUnits.generated.h"

class ALxBaseCharacter;

/** 对同一目标的减速与定身分别计时，结束后重新取当前角色属性。 */
UCLASS()
class LXARPG_API ULxSkillMovementRestriction : public UActorComponent
{
    GENERATED_BODY()
  public:
    /** 开启服务端倍率同步。 */
    ULxSkillMovementRestriction();
    /** 从角色速度计算中读取当前控制倍率。 */
    float GetFactor() const
    {
        return Factor;
    }
    /** 对目标施加或刷新同档控制，保留原有定身和减速时长。 */
    static void Apply(ACharacter *Target, bool bRoot, float SlowFactor = 0.50f, float SlowSeconds = 2.00f);
    /** 注册有独立到期时间的疾行增益，同类取最高倍率。 */
    static void ApplyHaste(ACharacter* Target, float Bonus, float Duration);
    /** 声明移动倍率的复制。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &Out) const override;

  private:
    /** 用现有属性、步态和最新控制倍率重算速度。 */
    UFUNCTION() void RefreshSpeed();
    /** 重新计算两种控制的交集并安排下一次到期。 */
    void UpdateTimers();
    /** 服务端计算的合成倍率。 */
    UPROPERTY(ReplicatedUsing = RefreshSpeed) float Factor = 1.00f;
    /** 每档减速独立到期，合成时取当前最低移动倍率。 */
    TMap<float, double> SlowExpiries;
    /** 定身到期世界时间（秒）。 */
    double RootUntil = 0.00;
    /** 各档疾行增益的到期时间。 */
    TMap<float, double> HasteExpiries;
    /** 所有控制共用的到期定时器。 */
    FTimerHandle Expiry;
};

/** 配合通用范围检测的战斗动作。 */
UENUM(BlueprintType, meta = (DisplayName = "范围技能动作"))
enum class ELxBattleFieldAction : uint8
{
    Frost UMETA(DisplayName = "寒霜新星"),
    Spin UMETA(DisplayName = "旋风斩"),
    Dash UMETA(DisplayName = "暗影突袭"),
    Slam UMETA(DisplayName = "碎岩重击"),
    Roots UMETA(DisplayName = "荆棘缠绕"),
    Shield UMETA(DisplayName = "重盾猛击")
};

/** 复用范围单元的敌我筛选、命中次数和词条结算，并补充动作与控制。 */
UCLASS(Blueprintable, meta = (DisplayName = "战斗范围单元"))
class LXARPG_API ALxBattleFieldUnit : public ALxDirectHitAreaSkillUnitActor
{
    GENERATED_BODY()
  public:
    /** 创建判定球与范围提示。 */
    ALxBattleFieldUnit();
    /** 对齐施法位置并开始范围检测。 */
    virtual void ActivateSkillUnit_Implementation() override;
    /** 此单元在施法与命中时使用的战斗动作。 */
    UPROPERTY(EditDefaultsOnly, Category = "技能|动作", meta = (DisplayName = "范围动作")) ELxBattleFieldAction Action;
    /** 与动作对应的既有粒子表现。 */
    UPROPERTY(EditDefaultsOnly, Category = "技能|动作", meta = (DisplayName = "动作特效"))
    TObjectPtr<class UNiagaraSystem> Effect;
    /** 实际作用范围与提示半径（米）。 */
    UPROPERTY(EditDefaultsOnly, Category = "技能|动作", meta = (DisplayName = "作用半径（米）", ClampMin = "0.10"))
    float RadiusMeters = 2.00f;

  private:
    /** 旋风斩重新扫描当前位置周围的目标。 */
    void SweepAgain();
    /** 旋风斩的后续挥击间隔。 */
    FTimerHandle SpinTimer;
    /** 已筛选命中后施加对应控制或击退。 */
    void ReactToHit(ALxSkillUnitActor *Unit, const FLxSkillUnitResult &Hit);
    /** 权威范围形状。 */
    UPROPERTY() TObjectPtr<class USphereComponent> Sphere;
    /** 随技能复制的范围提示。 */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
};

/** 短时跟随释放者、主动寻找敌人并通过召唤单元命中出口造成伤害。 */
UCLASS(Blueprintable, meta = (DisplayName = "骷髅守卫单元"))
class LXARPG_API ALxSkeletonGuardUnit : public ALxSummonCreatureSkillUnitActor
{
    GENERATED_BODY()
  public:
    /** 初始化守卫外观和移动碰撞。 */
    ALxSkeletonGuardUnit();
    /** 开始有限时长的召唤。 */
    virtual void ActivateSkillUnit_Implementation() override;
    /** 追随或接近敌人并挥击。 */
    virtual void Tick(float DeltaSeconds) override;

  private:
    /** 形状由守卫蓝图选择。 */
    UPROPERTY(VisibleAnywhere, Category = "技能|召唤", meta = (DisplayName = "骷髅模型"))
    TObjectPtr<UStaticMeshComponent> Figure;
    /** 下一次自主攻击的世界时间（秒）。 */
    double NextAttack = 0.00;
    /** 本次召唤的到期世界时间（秒）。 */
    double Expires = 0.00;
};

/** 复用直线投射物的移动、穿透次数与阻挡处理。 */
UCLASS(Blueprintable, meta = (DisplayName = "贯穿箭单元"))
class LXARPG_API ALxPiercingArrowUnit : public ALxStraightProjectileSkillUnitActor
{
    GENERATED_BODY()
  public:
    /** 建立箭体和随箭移动的判定球。 */
    ALxPiercingArrowUnit();

  protected:
    /** 使用箭头的可扫掠碰撞体阻挡墙体，同时保持对角色的穿透。 */
    virtual void ConfigureProjectilePrimaryCollision() override;
};

/** 缓慢飞行并能穿过一个敌人的球形闪电。 */
UCLASS(meta=(DisplayName="球形闪电单元"))
class LXARPG_API ALxLightningOrbUnit : public ALxStraightProjectileSkillUnitActor
{
    GENERATED_BODY()
public:
    /** 建立雷球的球面表现与碰撞。 */
    ALxLightningOrbUnit();
protected:
    /** 以球体作为飞行扫掠的根碰撞。 */
    virtual void ConfigureProjectilePrimaryCollision() override;
};

/** 复用单次射线的目标筛选与场景遮挡。 */
UCLASS(Blueprintable, meta = (DisplayName = "雷霆射线单元"))
class LXARPG_API ALxLightningRayUnit : public ALxSingleRaySkillUnitActor
{
    GENERATED_BODY()
  public:
    /** 放置朝向施法方向的射线胶囊与电弧外观。 */
    ALxLightningRayUnit();
    /** 从武器重击的有效接触点引出至多两次雷弧。 */
    static void EmitHammerChain(ALxBaseCharacter& Caster, const FLxSkillUnitResult& Hit);
};
