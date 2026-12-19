#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageCalculationTypes.h"
#include "LxManagedDamageCalculationFlow.generated.h"

/** 伤害计算上下文，贯穿一次输出或接收伤害的完整流程。 */
USTRUCT(BlueprintType, DisplayName="角色事务伤害计算上下文")
struct LXARPG_API FLxManagedDamageContext
{
	GENERATED_BODY()

	/** 发起伤害的角色或单位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="伤害来源角色")
	TObjectPtr<AActor> SourceActor = nullptr;

	/** 接收伤害的角色或单位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="伤害目标角色")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 输入效果包。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="输入效果包")
	FLxEffectPackage InputEffectPackage;

	/** 输出效果包。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="输出效果包")
	FLxEffectPackage OutputEffectPackage;

	/** 当前流程中正在计算的伤害效果列表。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="伤害效果列表")
	TArray<FLxDamageEffect> DamageEffects;

	/** 本次伤害是否触发暴击。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="是否暴击")
	bool bCriticalHit = false;

	/** 本次伤害是否被无敌等状态忽略。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="是否忽略伤害")
	bool bIgnoredDamage = false;


	/** 本次由护盾承受的伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="护盾承受伤害")
	float ShieldDamageValue = 0.f;

	/** 本次由生命承受的伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="生命承受伤害")
	float HealthDamageValue = 0.f;

	/** 本次读取到的目标防御力。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算", DisplayName="目标防御力")
	float DefenseValue = 0.f;
};

/** 伤害计算完成事件。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxManagedDamageCalculationFinished, const FLxManagedDamageContext&);

/** 伤害计算流程配置类型，蓝图子类可以重写流程 API 并手动串联各级计算函数。 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced, DisplayName="角色事务伤害计算流程")
class LXARPG_API ULxManagedDamageCalculationFlow : public UObject
{
	GENERATED_BODY()

public:
	/** 执行伤害输出流程 API，蓝图子类可重写后自行串联攻击力、暴击等计算函数。 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="伤害计算|流程API", DisplayName="计算伤害输出流程")
	FLxManagedDamageContext CalculateOutgoingDamage(const FLxManagedDamageContext& InDamageContext);
	/** 执行默认伤害计算节点。 */
	virtual FLxManagedDamageContext CalculateOutgoingDamage_Implementation(const FLxManagedDamageContext& InDamageContext);

	/** 执行伤害接收流程 API，蓝图子类可重写后自行串联防御、资源结算等计算函数。 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category="伤害计算|流程API", DisplayName="计算伤害接收流程")
	FLxManagedDamageContext CalculateIncomingDamage(const FLxManagedDamageContext& InDamageContext);
	/** 执行默认伤害计算节点。 */
	virtual FLxManagedDamageContext CalculateIncomingDamage_Implementation(const FLxManagedDamageContext& InDamageContext);

	/** 按技能伤害配置读取来源角色属性，并按倍率生成对应类型伤害。 */
	UFUNCTION(BlueprintCallable, Category="伤害计算|输出节点", DisplayName="节点-按来源属性生成技能伤害")
	FLxManagedDamageContext GenerateDamageFromSourceAttributes(const FLxManagedDamageContext& InDamageContext);

	/** 按攻击力上下限随机生成普通伤害。 */
	UFUNCTION(BlueprintCallable, Category="伤害计算|输出节点", DisplayName="节点-攻击力生成普通伤害")
	FLxManagedDamageContext CalculateAttackPowerDamageOutput(const FLxManagedDamageContext& InDamageContext);

	/** 按暴击率和暴击伤害放大当前伤害。 */
	UFUNCTION(BlueprintCallable, Category="伤害计算|输出节点", DisplayName="节点-计算暴击伤害")
	FLxManagedDamageContext CalculateCriticalDamageOutput(const FLxManagedDamageContext& InDamageContext);

	/** 按目标防御力递减公式降低当前伤害。 */
	UFUNCTION(BlueprintCallable, Category="伤害计算|接收节点", DisplayName="节点-计算防御减伤")
	FLxManagedDamageContext CalculateDefenseDamageReduction(const FLxManagedDamageContext& InDamageContext);

	/** 将最终伤害拆分为护盾和生命承受，，由目标的效果处理模块统一扣除资源。 */
	UFUNCTION(BlueprintCallable, Category="伤害计算|接收节点", DisplayName="节点-结算护盾生命伤害")
	FLxManagedDamageContext ApplyShieldHealthDamageSettlement(const FLxManagedDamageContext& InDamageContext);

	/** 伤害计算完成事件。 */
	FOnLxManagedDamageCalculationFinished OnDamageCalculationFinished;

protected:
	/** 没有配置暴击伤害属性时使用的默认暴击倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="伤害计算|默认参数", DisplayName="默认暴击倍率")
	float DefaultCriticalDamageMultiplier = 2.f;
};
