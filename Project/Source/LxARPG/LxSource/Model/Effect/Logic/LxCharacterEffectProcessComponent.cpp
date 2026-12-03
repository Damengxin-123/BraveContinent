#include "LxCharacterEffectProcessComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxAreaSkillUnitActor.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"

#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/Logic/LxDamageCalculationFlow.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectCacheComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitActor.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "Perception/AISense_Damage.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterLifecycleAttributeObject.h"

namespace
{
	/** 将常驻或临时战斗状态转化为本次承伤的免疫规则，保留混合包中可承受的分量。 */
	bool FilterDamageByCharacterStates(const ULxCharacterAttributeComponent* Attributes, TArray<FLxDamageEffect>& Effects)
	{
		if (!Attributes) return false;
		if (!Attributes->HasStateTag(LxTag_CharacterState_Combat_DamageImmunity)) return false;

		FGameplayTagContainer CombatStates;
		Attributes->GetStateTagsByCategory(LxTag_CharacterState_Combat, CombatStates);
		const FString StatePrefix = LxTag_CharacterState_Combat_DamageImmunity.GetTag().ToString() + TEXT(".");
		const FString DamagePrefix = LxTag_CommonEffect_DamageEffect.GetTag().ToString() + TEXT(".");
		FGameplayTagContainer ImmuneTypes;
		for (const FGameplayTag& State : CombatStates)
		{
			FString TypeSuffix = State.ToString();
			if (TypeSuffix.RemoveFromStart(StatePrefix))
			{
				const FGameplayTag Type = FGameplayTag::RequestGameplayTag(FName(DamagePrefix + TypeSuffix), false);
				if (Type.IsValid()) ImmuneTypes.AddTag(Type);
			}
		}
		if (ImmuneTypes.IsEmpty() || Effects.IsEmpty()) return false;

		Effects.RemoveAll([&ImmuneTypes](FLxDamageEffect& Effect)
		{
			// 旧伤害包可能只提供总值或伤害标签，细分包则以各分量自身的类型为准。
			const bool bImmuneToEffectType = Effect.DamageTags.HasAny(ImmuneTypes)
				|| (!Effect.DamageTags.HasTag(LxTag_CommonEffect_DamageEffect)
					&& LxTag_CommonEffect_DamageEffect_Normal.GetTag().MatchesAny(ImmuneTypes));
			if (Effect.DamageValues.IsEmpty()) return bImmuneToEffectType;

			const int32 Removed = Effect.DamageValues.RemoveAll([&ImmuneTypes, bImmuneToEffectType](const FLxDamageValue& Value)
			{
				return Value.DamageTypeTag.IsValid() ? Value.DamageTypeTag.MatchesAny(ImmuneTypes) : bImmuneToEffectType;
			});
			if (Removed == 0) return false;
			const FGameplayTagContainer PreviousTags = Effect.DamageTags;
			for (const FGameplayTag& Tag : PreviousTags)
				if (Tag.MatchesAny(ImmuneTypes)) Effect.DamageTags.RemoveTag(Tag);
			Effect.DamageValue = 0.00f;
			for (const FLxDamageValue& Value : Effect.DamageValues)
				Effect.DamageValue += FMath::Max(0.00f, Value.DamageValue);
			return Effect.DamageValues.IsEmpty();
		});
		return Effects.IsEmpty();
	}

	/** 根据效果包来源生成持续效果缓存句柄。 */
	FName MakePersistentEffectCacheHandle(const FLxEffectPackage& EffectPackage)
	{
		return ULxCharacterEffectCacheModule::MakeEffectCacheHandle(EffectPackage.SourceContext);
	}

	/** 构建持续效果中的即时结算部分，属性修饰交给效果缓存组件统一刷新。 */
	FLxEffectPackage MakePersistentEffectImmediatePackage(const FLxEffectPackage& EffectPackage)
	{
		FLxEffectPackage ImmediatePackage = EffectPackage;
		ImmediatePackage.AttributeModifierEffects.Reset();
		return ImmediatePackage;
	}
}

ULxCharacterEffectProcessModule::ULxCharacterEffectProcessModule() = default;

void ULxCharacterEffectProcessModule::OnModuleInitialize()
{
	CacheOwnerComponents();
	EnsureDamageCalculationFlow();
}

void ULxCharacterEffectProcessModule::ProcessSkillHitEffects(ULxSkill* SourceSkill,
	const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets,
	bool bPersistentEffect, ALxSkillUnitActor* PersistentSourceSkillUnit)
{
	CacheOwnerComponents();
	if (SourceSkill == nullptr || DataTransferComponent == nullptr || HitTargets.IsEmpty())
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

	for (AActor* HitTarget : HitTargets)
	{
		if (!IsValid(HitTarget))
		{
			continue;
		}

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
				if (bPersistentEffect)
				{
					if (const ULxCharacterEffectComponent* TargetEffectComponent =
						HitTarget->FindComponentByClass<ULxCharacterEffectComponent>())
					{
						ULxCharacterEffectCacheModule* TargetEffectCacheModule = TargetEffectComponent->GetCacheModule();
						if (TargetEffectCacheModule != nullptr)
						{
							const FName EffectCacheHandle = MakePersistentEffectCacheHandle(OutgoingEffectPackage);
							TargetEffectCacheModule->ApplyOrUpdateCachedEffectPackage(EffectCacheHandle, OutgoingEffectPackage);

							const FLxEffectPackage ImmediatePackage = MakePersistentEffectImmediatePackage(OutgoingEffectPackage);
							if (!ImmediatePackage.IsEmpty())
							{
								DataTransferComponent->SendEffectPackageToTarget(ImmediatePackage, HitTarget);
							}
							continue;
						}
					}
				}

				DataTransferComponent->SendEffectPackageToTarget(OutgoingEffectPackage, HitTarget);
			}
		}
	}
}

void ULxCharacterEffectProcessModule::RemovePersistentSkillEffects(ALxSkillUnitActor* SourceSkillUnit,
	const TArray<AActor*>& EffectTargets)
{
	CacheOwnerComponents();
	if (!IsValid(SourceSkillUnit) || !DataTransferComponent)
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
		if (const ULxCharacterEffectComponent* TargetEffectComponent =
			EffectTarget->FindComponentByClass<ULxCharacterEffectComponent>())
		{
			if (ULxCharacterEffectCacheModule* TargetEffectCacheModule = TargetEffectComponent->GetCacheModule())
			{
				TargetEffectCacheModule->RemoveCachedEffectPackage(MakePersistentEffectCacheHandle(RemovalPackage));
			}
		}

		DataTransferComponent->SendEffectPackageToTarget(RemovalPackage, EffectTarget);
	}
}

bool ULxCharacterEffectProcessModule::BuildOutgoingEffectPackage(const FLxEffectPackage& InSourceEffectPackage, AActor* TargetActor, FLxEffectPackage& OutEffectPackage)
{
	OutEffectPackage = FLxEffectPackage();
	CacheOwnerComponents();
	EnsureDamageCalculationFlow();
	if (DataTransferComponent == nullptr || TargetActor == nullptr)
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

	FLxDamageCalculationContext DamageContext;
	DamageContext.SourceActor = OutEffectPackage.SourceContext.SourceActor;
	DamageContext.TargetActor = TargetActor;
	DamageContext.SourceDataTransferComponent = DataTransferComponent;
	if (const ALxBaseCharacter* TargetCharacter = Cast<ALxBaseCharacter>(TargetActor))
	{
		DamageContext.TargetDataTransferComponent = TargetCharacter->GetCharacterDataTransferComponent();
	}

	DamageContext.InputEffectPackage = OutEffectPackage;
	DamageContext.OutputEffectPackage = OutEffectPackage;
	DamageContext.DamageEffects = OutEffectPackage.DamageEffects;

	DamageContext = DamageCalculationFlow->CalculateOutgoingDamage(DamageContext);
	DamageCalculationFlow->OnDamageCalculationFinished.Broadcast(DamageContext);
	OutEffectPackage = MoveTemp(DamageContext.OutputEffectPackage);
	OutEffectPackage.FeedbackFlow = InSourceEffectPackage.FeedbackFlow;
	OutEffectPackage.DamageEffects = MoveTemp(DamageContext.DamageEffects);
	return !OutEffectPackage.IsEmpty() || OutEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource;
}

bool ULxCharacterEffectProcessModule::ReceiveIncomingEffectPackage(const FLxEffectPackage& InEffectPackage, FLxDamageReceiveResult& OutDamageReceiveResult, bool bApplyResult)
{
	OutDamageReceiveResult = FLxDamageReceiveResult();
	const ALxBaseCharacter* Target = GetCharacterOwner();
	if (Target && !InEffectPackage.DamageEffects.IsEmpty()
		&& (Target->IsInvulnerable() || FLxCompanionCombat::BlocksDamage(InEffectPackage.SourceContext.SourceActor, Target)))
	{
		OutDamageReceiveResult.bIgnoredDamage = true;
		return true;
	}
	CacheOwnerComponents();
	EnsureDamageCalculationFlow();
	if (DamageCalculationFlow == nullptr || DataTransferComponent == nullptr)
	{
		return false;
	}

	FLxDamageCalculationContext DamageContext;
	DamageContext.SourceActor = InEffectPackage.SourceContext.SourceActor;
	DamageContext.TargetActor = GetOwner();
	DamageContext.SourceDataTransferComponent = nullptr;
	if (const ALxBaseCharacter* SourceCharacter = Cast<ALxBaseCharacter>(InEffectPackage.SourceContext.SourceActor))
	{
		DamageContext.SourceDataTransferComponent = SourceCharacter->GetCharacterDataTransferComponent();
	}
	DamageContext.TargetDataTransferComponent = DataTransferComponent;
	DamageContext.InputEffectPackage = InEffectPackage;
	DamageContext.DamageEffects = InEffectPackage.DamageEffects;
	const bool bIgnoredByState = FilterDamageByCharacterStates(
		Target ? Target->GetCharacterAttributeComponent() : nullptr, DamageContext.DamageEffects);
	// 自定义受击蓝图可直接执行护甲与护盾结算，输入上下文必须继承输出端已判定的暴击。
	DamageContext.bCriticalHit = DamageContext.DamageEffects.ContainsByPredicate(
		[](const FLxDamageEffect& Effect) { return Effect.bCriticalHit; });

    // 格挡先缩减整包伤害，再交给可替换的护甲、护盾及生命承伤流程。
    float Reduction = 0.0f;
    if (DataTransferComponent) DataTransferComponent->QueryCharacterAttributeValue(LxTag_Attribute_Combat_BlockDamageReduction, Reduction);
    const float Remaining = 1.0f - FMath::Clamp(Reduction, 0.0f, 1.0f);
    for (FLxDamageEffect& Effect : DamageContext.DamageEffects)
    {
        if (!Effect.bBlocked) continue;
        Effect.DamageValue *= Remaining;
        for (FLxDamageValue& Value : Effect.DamageValues)
        {
            Value.DamageValue *= Remaining;
            Value.SourceAttributeRatio *= Remaining;
        }
        Effect.bBlocked = false;
    }
    DamageContext.InputEffectPackage.DamageEffects = DamageContext.DamageEffects;
	if (bIgnoredByState) DamageContext.bIgnoredDamage = true;
	else DamageContext = DamageCalculationFlow->CalculateIncomingDamage(DamageContext);
	DamageCalculationFlow->OnDamageCalculationFinished.Broadcast(DamageContext);

	OutDamageReceiveResult.ShieldDamageValue = DamageContext.ShieldDamageValue;
	OutDamageReceiveResult.HealthDamageValue = DamageContext.HealthDamageValue;
	OutDamageReceiveResult.bCriticalHit = DamageContext.bCriticalHit;
	OutDamageReceiveResult.bIgnoredDamage = DamageContext.bIgnoredDamage;
	OutDamageReceiveResult.DamageArea = Cast<ALxAreaSkillUnitActor>(InEffectPackage.DamageSkillUnit.Get());
	OutDamageReceiveResult.PresentationDamageType = FGameplayTag();
	float LargestSpecialDamage = 0.00f;
	for (const FLxDamageEffect& Effect : DamageContext.DamageEffects)
	{
		for (const FLxDamageValue& Value : Effect.DamageValues)
		{
			if (Value.DamageTypeTag.IsValid() && Value.DamageTypeTag != LxTag_CommonEffect_DamageEffect_Normal
				&& FMath::IsFinite(Value.DamageValue) && Value.DamageValue > LargestSpecialDamage)
			{
				LargestSpecialDamage = Value.DamageValue;
				OutDamageReceiveResult.PresentationDamageType = Value.DamageTypeTag;
			}
		}
	}
	if (OutDamageReceiveResult.IsEmpty())
	{
		return false;
	}

	if (bApplyResult)
	{
		auto* Attributes = GetCharacterOwner() ? GetCharacterOwner()->GetCharacterAttributeComponent() : nullptr;
		FLxResourceAttributeData Health;
		if (Attributes && Attributes->GetLifecycleAttributeObject() && Attributes->IsCharacterAlive()
			&& Attributes->GetRuntimeAttributeSet() && Attributes->GetRuntimeAttributeSet()->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)
			&& Health.Value > 0.0f && OutDamageReceiveResult.HealthDamageValue >= Health.Value)
		{
			auto Impact = InEffectPackage.Impact;
			if (Impact.Direction.IsNearlyZero() && IsValid(DamageContext.SourceActor))
				Impact.Direction = (GetOwner()->GetActorLocation() - DamageContext.SourceActor->GetActorLocation()).GetSafeNormal();
			Attributes->GetLifecycleAttributeObject()->RecordFatalImpact(Impact);
			if (auto* Monster = Cast<ALxAICharacter>(GetOwner())) Monster->RecordFieldKiller(DamageContext.SourceActor);
		}
		const bool bBlocked = InEffectPackage.DamageEffects.ContainsByPredicate([](const FLxDamageEffect& Effect) { return Effect.bBlocked; });
		if (!bBlocked && !OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f)
		{
			const FVector Point = InEffectPackage.Impact.bHasPoint ? InEffectPackage.Impact.Point : GetOwner()->GetActorLocation();
			ULxGameplayAudioComponent::EmitAt(GetOwner(), ELxGameplaySound::Impact, Point);
		}
		// 在致命伤触发离队前记录已结算伤害，预览和免疫不影响协战。
		if (!OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f)
			FLxCompanionCombat::RecordHit(DamageContext.SourceActor, GetCharacterOwner());
		ApplyDamageReceiveResultToTarget(OutDamageReceiveResult);
		if (OutDamageReceiveResult.bCriticalHit && !OutDamageReceiveResult.bIgnoredDamage)
		{
			if (auto* Flow = InEffectPackage.FeedbackFlow.Get()) Flow->ReportCritical(GetOwner());
		}

		// 将自定义效果伤害同步到 AI 伤害感知，保证受击角色能立即识别攻击来源。
		if (IsValid(DamageContext.SourceActor) && DamageContext.SourceActor != GetOwner())
		{
			UAISense_Damage::ReportDamageEvent(this, GetOwner(), DamageContext.SourceActor,
				OutDamageReceiveResult.GetTotalDamageValue(), DamageContext.SourceActor->GetActorLocation(),
				GetOwner()->GetActorLocation());
		}
		// 仅实际应用伤害后通知受击监听者，预览计算不能生成受击记录或AI敌对记忆。
		OnCharacterDamageReceived.Broadcast(OutDamageReceiveResult, DamageContext.SourceActor);
	}

	return true;
}

void ULxCharacterEffectProcessModule::CacheOwnerComponents()
{
	const ALxBaseCharacter* OwnerCharacter = GetCharacterOwner();
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	DataTransferComponent = OwnerCharacter->GetCharacterDataTransferComponent();
}

void ULxCharacterEffectProcessModule::EnsureDamageCalculationFlow()
{
	if (DamageCalculationFlow == nullptr)
	{
		TSubclassOf<ULxDamageCalculationFlow> FlowClass = ULxDamageCalculationFlow::StaticClass();
		if (const ULxGameSettings* GameSettings = GetDefault<ULxGameSettings>())
		{
			if (GameSettings->DamageCalculationFlowClass != nullptr)
			{
				FlowClass = GameSettings->DamageCalculationFlowClass;
			}
		}

		DamageCalculationFlow = NewObject<ULxDamageCalculationFlow>(this, FlowClass, TEXT("RuntimeEffectCalculationFlow"));
	}
}

void ULxCharacterEffectProcessModule::BuildEffectPackagesFromSkillEntries(ULxSkill* SourceSkill,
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

void ULxCharacterEffectProcessModule::ApplyDamageReceiveResultToTarget(const FLxDamageReceiveResult& InDamageReceiveResult)
{
	if (DataTransferComponent == nullptr || InDamageReceiveResult.IsEmpty())
	{
		return;
	}

	FLxEffectPackage DamageRecoveryPackage;
	DamageRecoveryPackage.SourceContext.SourceType = ELxEffectPackageSource::Other;
	DamageRecoveryPackage.SourceContext.SourceActor = GetOwner();
	DamageRecoveryPackage.SourceContext.SourceObject = this;
	DamageRecoveryPackage.TargetActor = GetOwner();
	DamageRecoveryPackage.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;

	if (InDamageReceiveResult.ShieldDamageValue > 0.f)
	{
		FLxAttributeRecoveryEffect ShieldDamageEffect;
		ShieldDamageEffect.AttributeIDTag = LxTag_Attribute_Resource_Shield;
		ShieldDamageEffect.RecoveryOperation = ELxAttributeModifierOperation::AddValue;
		ShieldDamageEffect.RecoveryValue = -InDamageReceiveResult.ShieldDamageValue;
		DamageRecoveryPackage.AttributeRecoveryEffects.Add(ShieldDamageEffect);
	}

	if (InDamageReceiveResult.HealthDamageValue > 0.f)
	{
		FLxAttributeRecoveryEffect HealthDamageEffect;
		HealthDamageEffect.AttributeIDTag = LxTag_Attribute_Resource_Health;
		HealthDamageEffect.RecoveryOperation = ELxAttributeModifierOperation::AddValue;
		HealthDamageEffect.RecoveryValue = -InDamageReceiveResult.HealthDamageValue;
		DamageRecoveryPackage.AttributeRecoveryEffects.Add(HealthDamageEffect);
	}

	if (!DamageRecoveryPackage.AttributeRecoveryEffects.IsEmpty())
	{
		DataTransferComponent->ApplyEffectPackage(DamageRecoveryPackage);
	}
}
