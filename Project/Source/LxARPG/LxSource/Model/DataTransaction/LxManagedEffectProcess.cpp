#include "LxManagedEffectModules.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxEntryEffectDataModule.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxTacticalSmoke.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"

#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitActor.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "Perception/AISense_Damage.h"
namespace
{
	/** 将常驻或临时战斗状态转化为本次承伤的免疫规则，保留混合包中可承受的分量。 */
	bool FilterManagedDamageByStates(const ULxCharacterDataTransactionComponent* Attributes, TArray<FLxDamageEffect>& Effects)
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

	/** 查询当前角色的新事务入口，普通参与者也能独立参与结算。 */
	ULxCharacterDataTransactionComponent* FindEffectTransaction(const AActor* Actor)
	{
		return IsValid(Actor) ? Actor->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	}

	/** 读取本次结算使用的独立生命余额。 */
	bool ManagedBelowHalfHealth(const ULxCharacterDataTransactionComponent* Data)
	{
		FLxResourceAttributeData Health;
		return Data && Data->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)
			&& Health.Value > 0.00f && Health.Value < Health.ValueLimit * 0.50f;
	}

	/** 队伍伤害过滤使用新阵营模块，同时保留非战斗行为树的免伤规则。 */
	bool ManagedBlocksDamage(AActor* Source, const ALxBaseCharacter* Target, const ULxCharacterDataTransactionComponent* Data)
	{
		if (Data->HasStateTag(LxTag_CharacterState_Combat_Invulnerable)) return true;
		const auto* AI = Cast<ALxAICharacter>(Target);
		const auto* Tree = AI ? Cast<ULxNpcBehaviorTree>(AI->GetCharacterBehaviorTree()) : nullptr;
		if (Tree && Tree->bImmuneToDamage) return true;
		const auto* Attacker = FLxCompanionCombat::ResolveSource(Source);
		if (!Target || !Attacker) return false;
		if (const auto* Ally = Cast<ALxAICharacter>(Attacker); Ally && Ally->GetPartyLeader())
		{
			const auto* AttackerData = FindEffectTransaction(Attacker);
			return !AttackerData || AttackerData->GetCharacterFactionRelation(Target) != ELxCharacterFactionRelation::Hostile;
		}
		return AI && AI->GetPartyLeader() && Data->GetCharacterFactionRelation(Attacker) == ELxCharacterFactionRelation::Friendly;
	}
}

void ULxManagedEffectProcessModule::TryApplyMonsterPoison(ALxAICharacter& Attacker)
{
	auto* T = GetTransaction();
	if (!T || !T->IsCharacterAlive() || GetOwner() == &Attacker || FMath::FRand() >= Attacker.GetPoisonHitChance()) return;
	GetManager()->EntryEffects->StartPoison(&Attacker);
}

bool ULxManagedEffectProcessModule::ReceiveIncomingEffectPackage(const FLxEffectPackage& InEffectPackage, FLxDamageReceiveResult& OutDamageReceiveResult, bool bApplyResult)
{
	OutDamageReceiveResult = FLxDamageReceiveResult();
	const ALxBaseCharacter* Target = GetCharacterOwner();
	const auto* SmokeAttacker = Cast<ALxAICharacter>(InEffectPackage.SourceContext.SourceActor);
	if (bApplyResult && Target && SmokeAttacker && !SmokeAttacker->GetPartyLeader() && !InEffectPackage.DamageEffects.IsEmpty()
		&& ALxTacticalSmoke::Obscures(*SmokeAttacker, *Target) && FMath::FRand() < 0.45f)
	{
		OutDamageReceiveResult.bIgnoredDamage = true;
		return true;
	}
	auto* Transaction = GetTransaction();
	if (!Transaction || !GetOwner()) return false;
	if (!InEffectPackage.DamageEffects.IsEmpty() && ManagedBlocksDamage(InEffectPackage.SourceContext.SourceActor, Target, Transaction))
	{
		OutDamageReceiveResult.bIgnoredDamage = true;
		return true;
	}
	EnsureDamageCalculationFlow();
	if (!DamageCalculationFlow)
	{
		return false;
	}

	FLxManagedDamageContext DamageContext;
	DamageContext.SourceActor = InEffectPackage.SourceContext.SourceActor;
	DamageContext.TargetActor = GetOwner();
	DamageContext.InputEffectPackage = InEffectPackage;
	DamageContext.DamageEffects = InEffectPackage.DamageEffects;
	const auto* Defender = Cast<ALxPlayerCharacter>(GetCharacterOwner());
	const auto* AttackerCharacter = Cast<ALxBaseCharacter>(DamageContext.SourceActor);
	// 仅实际的敌对直接命中会尝试半兽人闪避，伤害预览和持续异常不掷概率。
	const bool bPeriodic = InEffectPackage.SourceContext.SourceName == TEXT("野外怪物中毒")
		|| InEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Buff;
	const bool bDirectContact = !bPeriodic && InEffectPackage.Impact.bHasPoint
		&& !Cast<ALxElementAbnormalAttachSkillUnitActor>(InEffectPackage.SourceContext.SourceObject.Get());
	const bool bAncestryEvaded = bApplyResult && bDirectContact && Defender && AttackerCharacter
		&& Defender->GetCharacterRace() == ELxCharacterRaceType::Beastmen_1
		&& Transaction->GetCharacterFactionRelation(AttackerCharacter) == ELxCharacterFactionRelation::Hostile
		&& FMath::FRand() < 0.06f;
	const bool bIgnoredByState = bAncestryEvaded || FilterManagedDamageByStates(
		Transaction, DamageContext.DamageEffects);
	if (Defender && Defender->GetCharacterRace() == ELxCharacterRaceType::Beastmen_2 && ManagedBelowHalfHealth(Transaction))
	{
		for (auto& Effect : DamageContext.DamageEffects)
			for (auto& Value : Effect.DamageValues)
				if (Value.DamageTypeTag == LxTag_CommonEffect_DamageEffect_Normal)
				{
					const float Reduction = Value.DamageValue * 0.10f;
					Value.DamageValue -= Reduction;
					Effect.DamageValue -= Reduction;
				}
	}
	// 自定义受击蓝图可直接执行护甲与护盾结算，输入上下文必须继承输出端已判定的暴击。
	DamageContext.bCriticalHit = DamageContext.DamageEffects.ContainsByPredicate(
		[](const FLxDamageEffect& Effect) { return Effect.bCriticalHit; });

    // 格挡先缩减整包伤害，再交给可替换的护甲、护盾及生命承伤流程。
    float Reduction = 0.0f;
    if (Transaction) Transaction->QueryCharacterAttributeValue(LxTag_Attribute_Combat_BlockDamageReduction, Reduction);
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
	Transaction->OnDamageCalculationFinished.Broadcast(DamageContext);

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
		FLxResourceAttributeData Health;
		if (IsValid(Transaction) && Transaction->IsCharacterAlive()
			&& Transaction->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)
			&& Health.Value > 0.0f && OutDamageReceiveResult.HealthDamageValue >= Health.Value)
		{
			auto Impact = InEffectPackage.Impact;
			if (Impact.Direction.IsNearlyZero() && IsValid(DamageContext.SourceActor))
				Impact.Direction = (GetOwner()->GetActorLocation() - DamageContext.SourceActor->GetActorLocation()).GetSafeNormal();
			Transaction->RecordFatalImpact(Impact);
			if (auto* Monster = Cast<ALxAICharacter>(GetOwner())) Monster->RecordFieldKiller(DamageContext.SourceActor);
		}
		const bool bBlocked = InEffectPackage.DamageEffects.ContainsByPredicate([](const FLxDamageEffect& Effect) { return Effect.bBlocked; });
		if (!bBlocked && !OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f)
		{
			const FVector Point = InEffectPackage.Impact.bHasPoint ? InEffectPackage.Impact.Point : GetOwner()->GetActorLocation();
			if (Target) ULxGameplayAudioComponent::EmitAt(GetOwner(), ELxGameplaySound::Impact, Point);
		}
		// 在致命伤触发离队前记录已结算伤害，预览和免疫不影响协战。
		if (!OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f)
		{
			Transaction->RecordCombatActivity();
			auto* SourceData = FindEffectTransaction(DamageContext.SourceActor);
			if (SourceData) SourceData->RecordCombatActivity();
			RecordPartyHit(DamageContext.SourceActor);
			if (!bBlocked && bDirectContact && SourceData && SourceData != Transaction)
				if (auto* SourceManager = SourceData->ResolveDataManagement())
					SourceManager->EffectProcess->RecordAncestryHit(InEffectPackage.SourceContext.SourceIDTag);
		}
		ApplyDamageReceiveResultToTarget(OutDamageReceiveResult);
		if (!bBlocked && !bPeriodic && !OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f
			&& !Cast<ALxElementAbnormalAttachSkillUnitActor>(InEffectPackage.SourceContext.SourceObject.Get()))
		{
			if (auto* Monster = Cast<ALxAICharacter>(DamageContext.SourceActor); Monster && Monster->GetPoisonHitChance() > 0.00f)
				TryApplyMonsterPoison(*Monster);
		}
		if (OutDamageReceiveResult.bCriticalHit && !OutDamageReceiveResult.bIgnoredDamage)
		{
			if (auto* Flow = InEffectPackage.FeedbackFlow.Get()) Flow->ReportCritical(GetOwner());
		}

		// 将自定义效果伤害同步到 AI 伤害感知，保证受击角色能立即识别攻击来源。
		if (Target && IsValid(DamageContext.SourceActor) && DamageContext.SourceActor != GetOwner())
		{
			UAISense_Damage::ReportDamageEvent(this, GetOwner(), DamageContext.SourceActor,
				OutDamageReceiveResult.GetTotalDamageValue(), DamageContext.SourceActor->GetActorLocation(),
				GetOwner()->GetActorLocation());
		}
		// 仅实际应用伤害后通知受击监听者，预览计算不能生成受击记录或AI敌对记忆。
		Transaction->OnCharacterDamageReceived.Broadcast(OutDamageReceiveResult, DamageContext.SourceActor);
		if (IsValid(GetOwner()) && IsValid(Transaction) && Transaction->IsCharacterAlive()
			&& !OutDamageReceiveResult.bIgnoredDamage && OutDamageReceiveResult.GetTotalDamageValue() > 0.00f
			&& InEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Equipment
			&& Transaction && Transaction->HasEquippedItem(TEXT("物品.装备.胸甲.琥珀胸甲")))
		{
			auto* Attacker = DamageContext.SourceActor.Get();
			if (IsValid(Attacker) && Attacker != GetOwner())
			{
				// 仅近战武器伤害触发。反伤使用角色效果来源，避免两件护甲反复触发。
				FLxEffectPackage Retaliation;
				Retaliation.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
				Retaliation.SourceContext.SourceActor = GetOwner();
				Retaliation.SourceContext.SourceObject = GetOwner();
				Retaliation.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
				auto& Value = Retaliation.DamageEffects.AddDefaulted_GetRef().DamageValues.AddDefaulted_GetRef();
				Value.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.自然伤害"));
				Value.DamageValue = OutDamageReceiveResult.GetTotalDamageValue() * 0.10f;
				Transaction->SendEffectPackageToTarget(Retaliation, Attacker);
			}
		}
	}

	return true;
}


void ULxManagedEffectProcessModule::EnsureDamageCalculationFlow()
{
	if (DamageCalculationFlow) return;
	UClass* Class = GetManager()->DamageFlowClass.Get();
	if (!Class) Class = GetDefault<ULxGameSettings>()->ManagedDamageFlowClass.LoadSynchronous();
	if (!Class || Class->HasAnyClassFlags(CLASS_Abstract)) Class = ULxManagedDamageCalculationFlow::StaticClass();
	DamageCalculationFlow = NewObject<ULxManagedDamageCalculationFlow>(this, Class, TEXT("事务伤害计算流程"));
}

void ULxManagedEffectProcessModule::ApplyDamageReceiveResultToTarget(const FLxDamageReceiveResult& InDamageReceiveResult)
{
	auto* Transaction = GetTransaction();
	if (Transaction == nullptr || InDamageReceiveResult.IsEmpty())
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
		Transaction->ReceiveAttributeRecoveryEffects(DamageRecoveryPackage.AttributeRecoveryEffects);
	}
}


void ULxManagedEffectProcessModule::RecordPartyHit(AActor* Source)
{
	auto* Target = GetCharacterOwner();
	auto* Attacker = FLxCompanionCombat::ResolveSource(Source);
	if (!Target || !Attacker || Target == Attacker || !GetWorld()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (auto* Player = Cast<ALxPlayerCharacter>(Attacker))
	{
		auto* Data = FindEffectTransaction(Player);
		if (Data && Data->GetCharacterFactionRelation(Target) == ELxCharacterFactionRelation::Hostile)
			if (auto* Manager = Data->ResolveDataManagement())
			{
				Manager->EffectProcess->LastPartyTarget = Target;
				Manager->EffectProcess->LastPartyHitSeconds = Now;
			}
	}
	auto* Data = FindEffectTransaction(FLxCompanionCombat::GetPartyOwner(Target));
	if (Data && Data->GetCharacterFactionRelation(Attacker) == ELxCharacterFactionRelation::Hostile)
		if (auto* Manager = Data->ResolveDataManagement())
		{
			Manager->EffectProcess->LastPartyThreat = Attacker;
			Manager->EffectProcess->LastPartyThreatSeconds = Now;
		}
}

void ULxManagedEffectProcessModule::RecordAncestryHit(FGameplayTag SkillID)
{
	const auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	if (!Player || !GetWorld()) return;
	float Percent = 0.00f;
	if (Player->GetCharacterRace() == ELxCharacterRaceType::Beastmen_1)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastHitTime > 4.00) ConsecutiveHits = 0;
		LastHitTime = Now;
		if (++ConsecutiveHits < 3) return;
		ConsecutiveHits = 0;
		Percent = 10.00f;
	}
	else if (Player->GetCharacterRace() == ELxCharacterRaceType::Beastmen_2
		&& (SkillID.GetTagName() == TEXT("物品.技能.碎岩重击") || SkillID.GetTagName() == TEXT("物品.技能.旋风斩")))
	{
		Percent = 12.00f;
	}
	if (Percent > 0.00f) GetManager()->EntryEffects->StartCharge(Percent);
}
