#include "LxManagedDamageCalculationFlow.h"
#include "NativeGameplayTags.h"
#include "LxManagedArrow.h"
#include "LxARPG/LxSource/Model/Buff/DataType/LxBuff.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"

namespace
{
	/** 原生毒素伤害类型，确保独立加载战斗模块时已注册。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(ManagedPoisonDamage, TEXT("通用效果.伤害效果.毒素伤害"));
	/** 仅按参与者读取新事务入口，不在蓝图上下文中暴露组件对象。 */
	ULxCharacterDataTransactionComponent* ResolveDamageTransaction(AActor* Actor)
	{
		return IsValid(Actor) ? Actor->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	}

	/** 供毒系魔物及中毒伤害使用的类型。 */
	FGameplayTag ManagedPoisonDamageTag() { return ManagedPoisonDamage; }

	/** 当前生效的药剂按伤害类型分别提供抗性，物理伤害沿用原计算。 */
	FVector2f ManagedGetPotionResistance(ULxCharacterDataTransactionComponent* Data)
	{
		FVector2f Resistance(0.00f, 0.00f);
		if (!Data) return Resistance;
		TArray<ULxBuff*> Active;
		Data->GetActiveBuffs(Active);
		for (ULxBuff* Buff : Active)
		{
			const FName Name = Buff->ItemIDTag().GetTagName();
			if (Name == TEXT("物品.buff.冰霜抗性")) Resistance.X = 0.40f;
			if (Name == TEXT("物品.buff.属性提升效果.毒素抗性")) Resistance.Y = 0.50f;
		}
		return Resistance;
	}

	/** 读取数值属性，缺失时使用默认值。 */
	float ManagedGetAttributeSingleValue(ULxCharacterDataTransactionComponent* DataTransactionComponent, FGameplayTag AttributeIDTag, float DefaultValue = 0.f)
	{
		float AttributeValue = DefaultValue;
		return DataTransactionComponent != nullptr && DataTransactionComponent->QueryCharacterAttributeValue(AttributeIDTag, AttributeValue) ? AttributeValue : DefaultValue;
	}

	/** 读取区间或单值伤害来源。 */
	float ManagedGetDamageSourceValue(ULxCharacterDataTransactionComponent* DataTransactionComponent, FGameplayTag AttributeIDTag)
	{
		FLxRangeAttributeData RangeAttribute;
		if (DataTransactionComponent != nullptr && DataTransactionComponent->GetRangeAttribute(AttributeIDTag, RangeAttribute))
		{
			const float LowerValue = RangeAttribute.Value - RangeAttribute.Value * RangeAttribute.DownwardFloatingRatio;
			const float UpperValue = RangeAttribute.Value + RangeAttribute.Value * RangeAttribute.UpwardFloatingRatio;
			return FMath::FRandRange(FMath::Min(LowerValue, UpperValue), FMath::Max(LowerValue, UpperValue));
		}
		return ManagedGetAttributeSingleValue(DataTransactionComponent, AttributeIDTag);
	}

	/** 将旧单值补成普通伤害明细。 */
	void ManagedNormalizeDamageEffect(FLxDamageEffect& InOutDamageEffect)
	{
		if (InOutDamageEffect.DamageValues.IsEmpty() && InOutDamageEffect.DamageValue > 0.f)
		{
			FLxDamageValue DamageValue;
			DamageValue.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
			DamageValue.DamageValue = InOutDamageEffect.DamageValue;
			InOutDamageEffect.DamageValues.Add(DamageValue);
		}
	}

	/** 按来源属性生成伤害；属性缺失时查询函数直接返回零。 */
	void ManagedResolveDamageValueFromSourceAttribute(ULxCharacterDataTransactionComponent* SourceDataTransactionComponent, FLxDamageValue& InOutDamageValue)
	{
		if (!InOutDamageValue.SourceAttributeIDTag.IsValid())
		{
			return;
		}

		const float SourceValue = FMath::Max(0.f, ManagedGetDamageSourceValue(SourceDataTransactionComponent, InOutDamageValue.SourceAttributeIDTag));
		InOutDamageValue.DamageValue = SourceValue * FMath::Max(0.f, InOutDamageValue.SourceAttributeRatio);
		// 输出副本已转换为定值，保留输入包中的来源，避免承伤时重掷属性并覆盖暴击和蓄力。
		InOutDamageValue.SourceAttributeIDTag = FGameplayTag();
	}

	/** 归一化伤害明细并更新总伤害缓存。 */
	void ManagedRefreshDamageEffectTotalValue(FLxDamageEffect& InOutDamageEffect)
	{
		ManagedNormalizeDamageEffect(InOutDamageEffect);
		float TotalDamageValue = 0.f;
		for (const FLxDamageValue& DamageValue : InOutDamageEffect.DamageValues)
		{
			TotalDamageValue += FMath::Max(0.f, DamageValue.DamageValue);
		}

		InOutDamageEffect.DamageValue = TotalDamageValue;
	}

	/** 汇总非负伤害。 */
	float ManagedGetTotalDamageValue(const TArray<FLxDamageEffect>& DamageEffects)
	{
		float TotalDamageValue = 0.f;
		for (const FLxDamageEffect& DamageEffect : DamageEffects)
		{
			for (const FLxDamageValue& DamageValue : DamageEffect.DamageValues)
			{
				TotalDamageValue += FMath::Max(0.f, DamageValue.DamageValue);
			}
		}

		return TotalDamageValue;
	}
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::CalculateOutgoingDamage_Implementation(const FLxManagedDamageContext& InDamageContext)
{
	FLxManagedDamageContext ResultContext = GenerateDamageFromSourceAttributes(InDamageContext);
	if (ResultContext.DamageEffects.IsEmpty())
	{
		ResultContext = CalculateAttackPowerDamageOutput(ResultContext);
	}

	ResultContext = CalculateCriticalDamageOutput(ResultContext);
	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::CalculateIncomingDamage_Implementation(const FLxManagedDamageContext& InDamageContext)
{
	FLxManagedDamageContext ResultContext = CalculateDefenseDamageReduction(InDamageContext);
	ResultContext = ApplyShieldHealthDamageSettlement(ResultContext);
	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::GenerateDamageFromSourceAttributes(const FLxManagedDamageContext& InDamageContext)
{
	FLxManagedDamageContext ResultContext = InDamageContext;
	if (ResultContext.DamageEffects.IsEmpty())
	{
		ResultContext.DamageEffects = ResultContext.InputEffectPackage.DamageEffects;
	}

	for (FLxDamageEffect& DamageEffect : ResultContext.DamageEffects)
	{
		ResultContext.bCriticalHit |= DamageEffect.bCriticalHit;

		for (FLxDamageValue& DamageValue : DamageEffect.DamageValues)
		{
			ManagedResolveDamageValueFromSourceAttribute(ResolveDamageTransaction(ResultContext.SourceActor), DamageValue);
		}

		ManagedRefreshDamageEffectTotalValue(DamageEffect);
	}

	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::CalculateAttackPowerDamageOutput(const FLxManagedDamageContext& InDamageContext)
{
	// 蓝图和原生流程统一处理已有伤害包。固定伤害也要拆成明细才能参与护盾与减伤结算。
	if (!InDamageContext.DamageEffects.IsEmpty() || !InDamageContext.InputEffectPackage.DamageEffects.IsEmpty())
		return GenerateDamageFromSourceAttributes(InDamageContext);

	FLxManagedDamageContext ResultContext = InDamageContext;

	const float RolledDamageValue = FMath::Max(0.f, ManagedGetDamageSourceValue(ResolveDamageTransaction(ResultContext.SourceActor), LxTag_Attribute_Combat_AttackPower));
	if (FMath::IsNearlyZero(RolledDamageValue))
	{
		return ResultContext;
	}

	FLxDamageValue DamageValue;
	DamageValue.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
	DamageValue.DamageValue = RolledDamageValue;

	FLxDamageEffect DamageEffect;
	DamageEffect.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
	DamageEffect.DamageValue = RolledDamageValue;
	DamageEffect.DamageValues.Add(DamageValue);
	ResultContext.DamageEffects.Add(DamageEffect);
	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::CalculateCriticalDamageOutput(const FLxManagedDamageContext& InDamageContext)
{
	FLxManagedDamageContext ResultContext = InDamageContext;
	if (ResultContext.DamageEffects.IsEmpty())
	{
		return ResultContext;
	}

	const auto* Arrow = Cast<ALxManagedArrow>(ResultContext.InputEffectPackage.SourceContext.SourceObject.Get());
	const float BowBonus = Arrow ? Arrow->GetCriticalChanceBonus() : 0.00f;
	const auto* Gear = ResolveDamageTransaction(ResultContext.SourceActor);
	const bool bSpellOrb = Gear && ResultContext.InputEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Skill
		&& Gear->HasEquippedItem(TEXT("物品.装备.副手.水晶球.村里最好的水晶球"));
	const float GemCritical = Gear && ResultContext.InputEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Skill
		? 0.03f * Gear->CountEquippedGems(TEXT("物品.材料.精细切割红宝石")) : 0.00f;
	const float CriticalChance = FMath::Clamp(ManagedGetAttributeSingleValue(ResolveDamageTransaction(ResultContext.SourceActor),
		LxTag_Attribute_Judgement_CriticalChance) + BowBonus + GemCritical + (bSpellOrb ? 0.05f : 0.00f), 0.00f, 1.00f);
	if (CriticalChance <= 0.00f || FMath::FRand() > CriticalChance)
	{
		return ResultContext;
	}

	float CriticalDamageMultiplier = DefaultCriticalDamageMultiplier;
	const float CriticalDamagePercent = ManagedGetAttributeSingleValue(ResolveDamageTransaction(ResultContext.SourceActor), LxTag_Attribute_Combat_CriticalDamage, 0.f);
	if (CriticalDamagePercent > 0.f)
	{
		CriticalDamageMultiplier = 1.f + CriticalDamagePercent;
	}

	CriticalDamageMultiplier = FMath::Max(1.f, CriticalDamageMultiplier);
	ResultContext.bCriticalHit = true;
	for (FLxDamageEffect& DamageEffect : ResultContext.DamageEffects)
	{
		ManagedNormalizeDamageEffect(DamageEffect);
		DamageEffect.bCriticalHit = true;
		DamageEffect.DamageValue *= CriticalDamageMultiplier;
		for (FLxDamageValue& DamageValue : DamageEffect.DamageValues)
		{
			DamageValue.DamageValue *= CriticalDamageMultiplier;
		}
	}

	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::CalculateDefenseDamageReduction(const FLxManagedDamageContext& InDamageContext)
{
	// 直接收到的伤害包可能没有经过攻击方计算，零护甲时也必须先生成明细。
	FLxManagedDamageContext ResultContext = GenerateDamageFromSourceAttributes(InDamageContext);
	const float DefenseValue = FMath::Max(0.f, ManagedGetAttributeSingleValue(ResolveDamageTransaction(ResultContext.TargetActor), LxTag_Attribute_Combat_Armor));
	ResultContext.DefenseValue = DefenseValue;
	const FVector2f Resistance = ManagedGetPotionResistance(ResolveDamageTransaction(ResultContext.TargetActor));
	const auto* Gear = ResolveDamageTransaction(ResultContext.TargetActor);
	float ElementResistance = 0.00f;
	if (Gear && Gear->HasEquippedItem(TEXT("物品.装备.胸甲.星耀胸甲"))) ElementResistance += 0.15f;
	if (Gear && Gear->HasEquippedItem(TEXT("物品.装备.手套.星纹织法手套"))) ElementResistance += 0.08f;
	const bool bNatureGuard = Gear && Gear->HasEquippedItem(TEXT("物品.装备.胸甲.琥珀胸甲"));
	if (FMath::IsNearlyZero(DefenseValue) && Resistance.IsZero() && ElementResistance == 0.00f && !bNatureGuard) return ResultContext;

	for (FLxDamageEffect& DamageEffect : ResultContext.DamageEffects)
	{
		ManagedNormalizeDamageEffect(DamageEffect);
		float TotalReducedDamageValue = 0.f;
		const float EffectiveDefense = DefenseValue * (1.00f - FMath::Clamp(DamageEffect.ArmorPenetration, 0.00f, 1.00f));
		for (FLxDamageValue& DamageValue : DamageEffect.DamageValues)
		{
			const float SourceDamageValue = FMath::Max(0.f, DamageValue.DamageValue);
			DamageValue.DamageValue = SourceDamageValue > 0.f ? SourceDamageValue * SourceDamageValue / (SourceDamageValue + EffectiveDefense) : 0.f;
			if (DamageValue.DamageTypeTag.GetTagName() == TEXT("通用效果.伤害效果.冰霜伤害")) DamageValue.DamageValue *= 1.00f - Resistance.X;
			if (DamageValue.DamageTypeTag.MatchesTag(ManagedPoisonDamageTag())) DamageValue.DamageValue *= 1.00f - Resistance.Y;
			if (LxDamageTypes::IsElemental(DamageValue.DamageTypeTag)) DamageValue.DamageValue *= 1.00f - ElementResistance;
			if (bNatureGuard && DamageValue.DamageTypeTag.GetTagName() == TEXT("通用效果.伤害效果.自然伤害")) DamageValue.DamageValue *= 0.88f;
			TotalReducedDamageValue += DamageValue.DamageValue;
		}
		DamageEffect.DamageValue = TotalReducedDamageValue;
	}

	return ResultContext;
}

FLxManagedDamageContext ULxManagedDamageCalculationFlow::ApplyShieldHealthDamageSettlement(const FLxManagedDamageContext& InDamageContext)
{
	FLxManagedDamageContext ResultContext = InDamageContext;

	const float TotalDamageValue = ManagedGetTotalDamageValue(ResultContext.DamageEffects);
	if (FMath::IsNearlyZero(TotalDamageValue))
	{
		return ResultContext;
	}

	const float ShieldValue = FMath::Max(0.f, ManagedGetAttributeSingleValue(ResolveDamageTransaction(ResultContext.TargetActor), LxTag_Attribute_Resource_Shield));
	float ShieldableDamage = 0.00f;
	float PotentialShieldDamage = 0.00f;
	for (const FLxDamageEffect& Effect : ResultContext.DamageEffects)
	{
		const float ShieldShare = 1.00f - FMath::Clamp(Effect.ShieldPenetration, 0.00f, 1.00f);
		for (const FLxDamageValue& Value : Effect.DamageValues)
		{
			const float Damage = FMath::Max(0.00f, Value.DamageValue) * ShieldShare;
			ShieldableDamage += Damage;
			PotentialShieldDamage += Damage * FMath::Max(1.00f, Effect.ShieldDamageMultiplier);
		}
	}
	ResultContext.ShieldDamageValue = FMath::Min(ShieldValue, PotentialShieldDamage);
	const float AbsorbedShare = PotentialShieldDamage > 0.00f ? ResultContext.ShieldDamageValue / PotentialShieldDamage : 0.00f;
	ResultContext.HealthDamageValue = FMath::Max(0.00f, TotalDamageValue - ShieldableDamage * AbsorbedShare);
	return ResultContext;
}
