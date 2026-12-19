#include "LxCombatOutputModule.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitActor.h"

AActor* ULxCombatOutputModule::GetOwner() const
{
	const auto* Combat = Cast<ULxCharacterCombatManagementComponent>(GetOuter());
	return Combat ? Combat->GetOwner() : nullptr;
}

ULxCharacterDataTransactionComponent* ULxCombatOutputModule::GetTransaction() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

void ULxCombatOutputModule::ProcessSkillHitEffects(ULxSkill* SourceSkill,
	const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets,
	bool bPersistentEffect, ALxSkillUnitActor* PersistentSourceSkillUnit)
{
	auto* Transaction = GetTransaction();
	if (!GetOwner() || !GetOwner()->HasAuthority() || SourceSkill == nullptr || Transaction == nullptr || HitTargets.IsEmpty())
	{
		return;
	}

	TArray<FLxEffectPackage> SourceEffectPackages;
	BuildEffectPackagesFromSkillEntries(SourceSkill, InSkillEntryPackages, SourceEffectPackages, bPersistentEffect,
		PersistentSourceSkillUnit);
	if (SourceEffectPackages.IsEmpty())
	{
		return;
	}

	TSet<AActor*> Processed;
	for (AActor* HitTarget : HitTargets)
	{
		if (!IsValid(HitTarget) || Processed.Contains(HitTarget))
		{
			continue;
		}

		Processed.Add(HitTarget);
		for (const FLxEffectPackage& SourceEffectPackage : SourceEffectPackages)
		{
			FLxEffectPackage OutgoingEffectPackage;
			if (BuildOutgoingEffectPackage(SourceEffectPackage, HitTarget, OutgoingEffectPackage))
			{
				if (const auto* Hit = SourceSkill->GetDispatchHit())
				{
					OutgoingEffectPackage.DamageSkillUnit = Cast<ALxSkillUnitActor>(Hit->SourceUnit);
					const int32 Index = Hit->HitTargets.IndexOfByKey(HitTarget);
					OutgoingEffectPackage.Impact.Bone = Hit->WeaponHitBone;
					if (Hit->bWeaponHitBlocked)
						for (auto& Effect : OutgoingEffectPackage.DamageEffects) Effect.bBlocked = true;
					if (Hit->HitLocations.IsValidIndex(Index))
					{
						OutgoingEffectPackage.Impact.bHasPoint = true;
						OutgoingEffectPackage.Impact.Point = Hit->HitLocations[Index];
					}
					if (Hit->SourceToTargetDirections.IsValidIndex(Index))
						OutgoingEffectPackage.Impact.Direction = Hit->SourceToTargetDirections[Index];
				}
				OutgoingEffectPackage.ScaleOutgoingDamage(SourceSkill->GetReleasePower());
				Transaction->SendEffectPackageToTarget(OutgoingEffectPackage, HitTarget);
			}
		}
	}
}

void ULxCombatOutputModule::RemovePersistentSkillEffects(ALxSkillUnitActor* SourceSkillUnit,
	const TArray<AActor*>& EffectTargets)
{
	auto* Transaction = GetTransaction();
	if (!IsValid(SourceSkillUnit) || !Transaction)
	{
		return;
	}
	for (AActor* EffectTarget : EffectTargets)
	{
		if (!IsValid(EffectTarget))
		{
			continue;
		}
		FLxEffectPackage RemovalPackage;
		RemovalPackage.SourceContext.SourceType = ELxEffectPackageSource::Skill;
		RemovalPackage.SourceContext.SourceActor = GetOwner();
		RemovalPackage.SourceContext.SourceObject = SourceSkillUnit;
		RemovalPackage.TargetActor = EffectTarget;
		RemovalPackage.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
		Transaction->SendEffectPackageToTarget(RemovalPackage, EffectTarget);
	}
}

bool ULxCombatOutputModule::BuildOutgoingEffectPackage(const FLxEffectPackage& InSourceEffectPackage, AActor* TargetActor, FLxEffectPackage& OutEffectPackage)
{
	OutEffectPackage = FLxEffectPackage();
	auto* Transaction = GetTransaction();
	auto* DamageCalculationFlow = Transaction ? Transaction->GetDamageCalculationFlow() : nullptr;
	if (Transaction == nullptr || TargetActor == nullptr)
	{
		return false;
	}

	OutEffectPackage = InSourceEffectPackage;
	if (OutEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::None)
	{
		OutEffectPackage.SourceContext.SourceType = ELxEffectPackageSource::Skill;
	}

	if (OutEffectPackage.SourceContext.SourceActor == nullptr)
	{
		OutEffectPackage.SourceContext.SourceActor = GetOwner();
	}

	if (OutEffectPackage.SourceContext.SourceObject == nullptr)
	{
		OutEffectPackage.SourceContext.SourceObject = this;
	}

	OutEffectPackage.TargetActor = TargetActor;

	if (OutEffectPackage.DamageEffects.IsEmpty())
	{
		return !OutEffectPackage.IsEmpty() || OutEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource;
	}

	if (DamageCalculationFlow == nullptr)
	{
		OutEffectPackage.DamageEffects.Reset();
		return !OutEffectPackage.IsEmpty() || OutEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource;
	}

	FLxManagedDamageContext DamageContext;
	DamageContext.SourceActor = OutEffectPackage.SourceContext.SourceActor;
	DamageContext.TargetActor = TargetActor;
	DamageContext.InputEffectPackage = OutEffectPackage;
	DamageContext.OutputEffectPackage = OutEffectPackage;
	DamageContext.DamageEffects = OutEffectPackage.DamageEffects;

	DamageContext = DamageCalculationFlow->CalculateOutgoingDamage(DamageContext);
	const auto* SourcePlayer = Cast<ALxPlayerCharacter>(GetOwner());
	const bool bElf = SourcePlayer && SourcePlayer->GetCharacterRace() == ELxCharacterRaceType::Elves;
	const bool bBracelet = Transaction->HasEquippedItem(TEXT("物品.装备.饰品.手镯.精灵藤蔓魔力手镯"));
	const bool bSpell = InSourceEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Skill;
	// 自然共鸣随元素大法师职业存档恢复，仅增幅精灵法术的自然和星辰伤害分量。
	const bool bResonance = bElf && bSpell && Transaction->HasProfession(
		FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.元素使.元素大法师"), false));
	const bool bFireStaff = bSpell
		&& Transaction->HasEquippedItem(TEXT("物品.装备.武器.法杖.单手法杖.琥珀法杖"));
	float StaffBonus = 0.00f;
	if (bSpell)
	{
		if (Transaction->HasEquippedItem(TEXT("物品.装备.武器.法杖.单手法杖.海风法杖"))) StaffBonus = 0.08f;
		else if (Transaction->HasEquippedItem(TEXT("物品.装备.武器.法杖.单手法杖.蓝晶法杖"))) StaffBonus = 0.15f;
		else if (Transaction->HasEquippedItem(TEXT("物品.装备.武器.法杖.单手法杖.星耀法杖"))) StaffBonus = 0.25f;
	}
	// 宝石只增加火焰法术分量，武器普攻沿用既有结算。
	const float GemFire = bSpell
		? 0.12f * Transaction->CountEquippedGems(TEXT("物品.材料.精细切割红宝石"))
			+ 0.04f * Transaction->CountEquippedGems(TEXT("物品.材料.粗糙红宝石")) : 0.00f;
	if (bElf || bBracelet || bFireStaff || StaffBonus > 0.00f || GemFire > 0.00f)
	{
		// 在可替换的输出流程之后应用角色与装备的元素增益。
		const float ElementBonus = (bElf ? 0.10f : 0.00f) + (bBracelet ? 0.10f : 0.00f);
		for (FLxDamageEffect& Effect : DamageContext.DamageEffects)
			for (FLxDamageValue& Value : Effect.DamageValues)
			{
				const bool bFire = Value.DamageTypeTag.GetTagName() == TEXT("通用效果.伤害效果.火焰伤害");
				const FName DamageType = Value.DamageTypeTag.GetTagName();
				const float ResonanceBonus = bResonance && (DamageType == TEXT("通用效果.伤害效果.自然伤害")
					|| DamageType == TEXT("通用效果.伤害效果.星辰伤害")) ? 0.15f : 0.00f;
				const float Bonus = Value.DamageValue * (StaffBonus
					+ (LxDamageTypes::IsElemental(Value.DamageTypeTag) ? ElementBonus : 0.00f)
					+ ResonanceBonus + (bFire ? GemFire + (bFireStaff ? 0.18f : 0.00f) : 0.00f));
				Value.DamageValue += Bonus;
				Effect.DamageValue += Bonus;
			}
	}
	if (SourcePlayer && SourcePlayer->GetCharacterRace() == ELxCharacterRaceType::Beastmen_2)
	{
		// 兽人只增幅物理分量，残血战意不改变同一技能的元素伤害。
		FLxResourceAttributeData Health;
		const bool bLow = Transaction->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)
			&& Health.Value > 0.00f && Health.Value < Health.ValueLimit * 0.50f;
		const float PhysicalBonus = bLow ? 0.20f : 0.08f;
		for (auto& Effect : DamageContext.DamageEffects)
			for (auto& Value : Effect.DamageValues)
				if (Value.DamageTypeTag == LxTag_CommonEffect_DamageEffect_Normal)
				{
					const float Bonus = Value.DamageValue * PhysicalBonus;
					Value.DamageValue += Bonus;
					Effect.DamageValue += Bonus;
				}
	}
	const auto* Beast = Cast<ALxAICharacter>(GetOwner());
	const auto* Leader = Beast && Beast->HasTameableNature() && Beast->IsSummonedCompanion() ? Beast->GetPartyLeader() : nullptr;
	const auto* Jobs = Leader ? Leader->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	const FGameplayTag BeastKing = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.召唤师.荒野兽王"), false);
	if (Jobs && BeastKing.IsValid() && Jobs->HasProfession(BeastKing))
	{
		// 只有带有野兽特征的召唤伙伴获得此协战增益。
		for (FLxDamageEffect& Effect : DamageContext.DamageEffects)
		{
			Effect.DamageValue *= 1.15f;
			for (FLxDamageValue& Value : Effect.DamageValues) Value.DamageValue *= 1.15f;
		}
	}
	DamageCalculationFlow->OnDamageCalculationFinished.Broadcast(DamageContext);
	Transaction->OnDamageCalculationFinished.Broadcast(DamageContext);
	OutEffectPackage = MoveTemp(DamageContext.OutputEffectPackage);
	OutEffectPackage.FeedbackFlow = InSourceEffectPackage.FeedbackFlow;
	OutEffectPackage.DamageEffects = MoveTemp(DamageContext.DamageEffects);
	return !OutEffectPackage.IsEmpty() || OutEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource;
}

void ULxCombatOutputModule::BuildEffectPackagesFromSkillEntries(ULxSkill* SourceSkill,
	const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, TArray<FLxEffectPackage>& OutEffectPackages,
	bool bPersistentEffect, ALxSkillUnitActor* PersistentSourceSkillUnit) const
{
	OutEffectPackages.Reset();
	if (SourceSkill == nullptr)
	{
		return;
	}

	const TArray<FLxSkillEntryPackage>& SourceEntryPackages = InSkillEntryPackages.IsEmpty()
		? SourceSkill->GetSkillEntryPackages()
		: InSkillEntryPackages;

	for (const FLxSkillEntryPackage& SkillEntryPackage : SourceEntryPackages)
	{
		if (SkillEntryPackage.IsEmpty())
		{
			continue;
		}

		FLxEffectPackage EntryEffectPackage;
		EntryEffectPackage.FeedbackFlow = Cast<ALxSkillFlowExecution>(SourceSkill->GetOuter());
		EntryEffectPackage.SourceContext.SourceType = ELxEffectPackageSource::Skill;
		EntryEffectPackage.SourceContext.SourceActor = GetOwner();
		EntryEffectPackage.SourceContext.SourceObject = SourceSkill;
		EntryEffectPackage.SourceContext.SourceIDTag = SourceSkill->GetSkillIDTag();
		EntryEffectPackage.SourceContext.SourceName = SourceSkill->GetFName();
		if (bPersistentEffect && IsValid(PersistentSourceSkillUnit))
		{
			// 持续效果以技能单元实例作为来源，避免同一技能的多个持续单元互相覆盖或误撤回。
			EntryEffectPackage.SourceContext.SourceObject = PersistentSourceSkillUnit;
			EntryEffectPackage.SourceContext.SourceIDTag = FGameplayTag();
			EntryEffectPackage.SourceContext.SourceName = NAME_None;
		}
		EntryEffectPackage.ApplyPolicy = bPersistentEffect
			? ELxEffectPackageApplyPolicy::ReplaceSameSource
			: ELxEffectPackageApplyPolicy::Instant;

		for (const FLxEntryQuote& EntryQuote : SkillEntryPackage.EntryQuotes)
		{
			ULxEntryObjectBase* EntryObject = ULxEntryObjectBase::CreateEnterObject(SourceSkill, EntryQuote);
			if (EntryObject == nullptr || EntryObject->GetEntryBase() == nullptr)
			{
				continue;
			}

			EntryObject->AppendEffectsToPackage(EntryEffectPackage);
		}

		for (FLxDamageEffect& Damage : EntryEffectPackage.DamageEffects)
			Damage.ShieldDamageMultiplier = SkillEntryPackage.ShieldDamageMultiplier;
		if (!EntryEffectPackage.IsEmpty())
		{
			OutEffectPackages.Add(MoveTemp(EntryEffectPackage));
		}
	}

	if (bPersistentEffect && OutEffectPackages.Num() > 1)
	{
		FLxEffectPackage CombinedPackage = MoveTemp(OutEffectPackages[0]);
		for (int32 PackageIndex = 1; PackageIndex < OutEffectPackages.Num(); ++PackageIndex)
		{
			const FLxEffectPackage& Package = OutEffectPackages[PackageIndex];
			CombinedPackage.AttributeModifierEffects.Append(Package.AttributeModifierEffects);
			CombinedPackage.AttributeRecoveryEffects.Append(Package.AttributeRecoveryEffects);
			CombinedPackage.DamageEffects.Append(Package.DamageEffects);
			CombinedPackage.StateChangeEffects.Append(Package.StateChangeEffects);
			CombinedPackage.BuffGrantEffects.Append(Package.BuffGrantEffects);
			CombinedPackage.SkillGrantEffects.Append(Package.SkillGrantEffects);
			CombinedPackage.ProfessionGrantEffects.Append(Package.ProfessionGrantEffects);
		}
		OutEffectPackages.Reset();
		OutEffectPackages.Add(MoveTemp(CombinedPackage));
	}
}
