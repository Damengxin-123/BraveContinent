#include "LxEntryEffectDataModule.h"

#include "LxCharacterDataManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Buff/DataType/LxBuff.h"
#include "LxARPG/LxSource/Core/Database/LxConstValue.h"
#include "Engine/World.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "GameFramework/Actor.h"

#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

void ULxEntryEffectDataModule::BuildBaseEntries(const TArray<FLxEntryQuote>& Quotes, FGameplayTag CharacterTag, FLxEffectPackage& Result)
{
	Result = FLxEffectPackage();
	for (const FLxEntryQuote& Quote : Quotes)
	{
		const ULxEntryObjectBase* Entry = ULxEntryObjectBase::CreateEnterObject(this, Quote);
		const ELxEntryType Type = Entry ? Entry->GetEntryType() : ELxEntryType::NoneEntryType;
		if (Type == ELxEntryType::AttributeGain || Type == ELxEntryType::AttributeInfluence || Type == ELxEntryType::ChangeState)
		{
			Entry->AppendEffectsToPackage(Result);
		}
		else if (Quote.EntryID.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("角色基础词条 %s 无法解析为常驻属性或状态，角色属性配置 %s。"),
				*Quote.EntryID.ToString(), *CharacterTag.ToString());
		}
	}
}

void ULxEntryEffectDataModule::ApplyItemEffects(const FLxEffectPackage& Package)
{
	auto* Transaction = GetTransaction();
	if (!Transaction) return;
	if (Package.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource && !Package.DamageEffects.IsEmpty())
	{
		// 装备、职业、增益列表刷新不能产生命中，周期伤害在时钟到期时另行投递。
		FLxEffectPackage Persistent = Package;
		Persistent.DamageEffects.Reset();
		Transaction->ReceiveEffectPackage(Persistent);
		return;
	}
	Transaction->ReceiveEffectPackage(Package);
}

void ULxEntryEffectDataModule::ApplyResolvedEffects(const FLxEffectPackage& RuntimeEffectPackage)
{
	auto* Transaction = GetTransaction();
	if (!Transaction || EffectDepth >= 16) return;
	TGuardValue<int32> Guard(EffectDepth, EffectDepth + 1);
	{
		if (RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
			Transaction->ReplacePersistentSource(RuntimeEffectPackage);
		else if (!RuntimeEffectPackage.AttributeModifierEffects.IsEmpty())
			Transaction->ReceiveAttributeModifierEffects(RuntimeEffectPackage.SourceContext, RuntimeEffectPackage.ApplyPolicy,
				RuntimeEffectPackage.AttributeModifierEffects);

		if (!RuntimeEffectPackage.AttributeRecoveryEffects.IsEmpty())
		{
			Transaction->ReceiveAttributeRecoveryEffects(RuntimeEffectPackage.AttributeRecoveryEffects);
		}
	}

	{
		if (RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
		{
			Transaction->RemoveStateTagsFromSource(RuntimeEffectPackage.SourceContext.MakeSourceKey());
		}
		for (const FLxStateChangeEffect& StateEffect : RuntimeEffectPackage.StateChangeEffects)
		{
			if (!StateEffect.StateCategoryTag.IsValid() || !StateEffect.StateTag.IsValid())
			{
				continue;
			}

			switch (StateEffect.Operation)
			{
			case ELxStateEffectOperation::Add:
				if (StateEffect.bMaintainBySource || RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
					Transaction->AddStateTagFromSource(StateEffect.StateCategoryTag, StateEffect.StateTag, RuntimeEffectPackage.SourceContext.MakeSourceKey());
				else
					Transaction->AddStateTag(StateEffect.StateCategoryTag, StateEffect.StateTag);
				break;
			case ELxStateEffectOperation::Remove:
				Transaction->RemoveStateTag(StateEffect.StateCategoryTag, StateEffect.StateTag);
				break;
			case ELxStateEffectOperation::Toggle:
				if (Transaction->HasStateTagInCategory(StateEffect.StateCategoryTag, StateEffect.StateTag))
				{
					Transaction->RemoveStateTag(StateEffect.StateCategoryTag, StateEffect.StateTag);
				}
				else
				{
					Transaction->AddStateTag(StateEffect.StateCategoryTag, StateEffect.StateTag);
				}
				break;
			}
		}
	}

	{
		if (RuntimeEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Equipment
			&& RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
		{
			SyncEquipmentBuffGrantEffects(RuntimeEffectPackage.BuffGrantEffects);
		}
		else if (RuntimeEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Profession
			&& !RuntimeEffectPackage.BuffGrantEffects.IsEmpty())
		{
			SyncProfessionBuffGrantEffects(RuntimeEffectPackage.BuffGrantEffects);
		}
		else if (RuntimeEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Buff
			&& RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
		{
			return;
		}
		else
		{
			for (const FLxBuffGrantEffect& BuffEffect : RuntimeEffectPackage.BuffGrantEffects)
			{
				if (!BuffEffect.BuffIDTag.IsValid())
				{
					continue;
				}

				Transaction->AddBuffFromSourceContext(BuffEffect.BuffIDTag, BuffEffect.EffectProportion,
					BuffEffect.Duration, RuntimeEffectPackage.SourceContext, BuffEffect.bMaintainBySource || (RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource
						&& RuntimeEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Skill));
			}
		}
	}

	{
		TArray<FGameplayTag> SkillItemIDTags;
		for (const FLxSkillGrantEffect& SkillGrantEffect : RuntimeEffectPackage.SkillGrantEffects)
		{
			if (!SkillGrantEffect.SkillItemIDTag.IsValid())
			{
				continue;
			}

			SkillItemIDTags.AddUnique(SkillGrantEffect.SkillItemIDTag);
		}

		if (RuntimeEffectPackage.SourceContext.SourceType == ELxEffectPackageSource::Equipment
			&& RuntimeEffectPackage.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
		{
			// 装备词条按完整快照同步，卸装后的空列表同样需要回收旧技能。
			TArray<ULxItemSlotData*> Slots;
			Transaction->GetAllEquipment(Slots);
			if (!Slots.IsEmpty())
			{
				const auto* MainSlot = Slots[0];
				const auto* Weapon = MainSlot ? Cast<ULxEquipment>(MainSlot->GetItem()) : nullptr;
				if (Weapon)
					for (FGameplayTag Tag : Weapon->GetBasicAttackSkills()) SkillItemIDTags.AddUnique(Tag);
			}
			// 卫兵铁盾派生由装备技能快照授予和回收，职业授予仍独立保留。
			if (Transaction->HasEquippedItem(TEXT("物品.装备.副手.盾牌.卫兵盾")))
				SkillItemIDTags.AddUnique(FGameplayTag::RequestGameplayTag(TEXT("物品.技能.重盾猛击")));
			Transaction->SyncEquipmentGrantedSkillItems(SkillItemIDTags);
		}
		else if (!SkillItemIDTags.IsEmpty())
		{
			Transaction->AddSkillItemsByTagID(SkillItemIDTags);
		}
	}

	{
		for (const FLxProfessionGrantEffect& ProfessionGrantEffect : RuntimeEffectPackage.ProfessionGrantEffects)
		{
			if (!ProfessionGrantEffect.ProfessionIDTag.IsValid())
			{
				continue;
			}

			Transaction->GrantProfession(ProfessionGrantEffect.ProfessionIDTag,
				ProfessionGrantEffect.ProfessionLevel, ProfessionGrantEffect.bCanUpgrade);
		}
	}
}

void ULxEntryEffectDataModule::SyncEquipmentBuffGrantEffects(const TArray<FLxBuffGrantEffect>& InBuffGrantEffects)
{
	auto* Transaction = GetTransaction();
	if (!Transaction)
	{
		EquipmentBuffSourceCounts.Reset();
		return;
	}

	TMap<FGameplayTag, int32> NewEquipmentBuffSourceCounts;
	for (const FLxBuffGrantEffect& BuffEffect : InBuffGrantEffects)
	{
		if (!BuffEffect.BuffIDTag.IsValid())
		{
			continue;
		}

		int32& NewSourceCount = NewEquipmentBuffSourceCounts.FindOrAdd(BuffEffect.BuffIDTag);
		++NewSourceCount;
	}

	for (const TPair<FGameplayTag, int32>& OldBuffSourceCount : EquipmentBuffSourceCounts)
	{
		const int32 NewSourceCount = NewEquipmentBuffSourceCounts.FindRef(OldBuffSourceCount.Key);
		const int32 RemovedSourceCount = OldBuffSourceCount.Value - NewSourceCount;
		if (RemovedSourceCount > 0)
		{
			Transaction->RemoveBuffSourceReferenceByTagID(OldBuffSourceCount.Key, ELxCharacterEntrySource::Equipment, RemovedSourceCount);
		}
	}

	TMap<FGameplayTag, int32> RemainingAddedSourceCounts;
	for (const TPair<FGameplayTag, int32>& NewBuffSourceCount : NewEquipmentBuffSourceCounts)
	{
		const int32 OldSourceCount = EquipmentBuffSourceCounts.FindRef(NewBuffSourceCount.Key);
		const int32 AddedSourceCount = NewBuffSourceCount.Value - OldSourceCount;
		if (AddedSourceCount > 0)
		{
			RemainingAddedSourceCounts.Add(NewBuffSourceCount.Key, AddedSourceCount);
		}
	}

	for (const FLxBuffGrantEffect& BuffEffect : InBuffGrantEffects)
	{
		if (!BuffEffect.BuffIDTag.IsValid())
		{
			continue;
		}

		int32* RemainingAddedSourceCount = RemainingAddedSourceCounts.Find(BuffEffect.BuffIDTag);
		if (RemainingAddedSourceCount == nullptr || *RemainingAddedSourceCount <= 0)
		{
			continue;
		}

		Transaction->AddBuff(BuffEffect.BuffIDTag, BuffEffect.EffectProportion, BuffEffect.Duration, ELxCharacterEntrySource::Equipment);
		--(*RemainingAddedSourceCount);
	}

	EquipmentBuffSourceCounts = MoveTemp(NewEquipmentBuffSourceCounts);
}

void ULxEntryEffectDataModule::SyncProfessionBuffGrantEffects(const TArray<FLxBuffGrantEffect>& InBuffGrantEffects)
{
	auto* Transaction = GetTransaction();
	if (!Transaction)
	{
		ProfessionBuffSourceCounts.Reset();
		return;
	}

	for (const TPair<FGameplayTag, int32>& OldBuffSourceCount : ProfessionBuffSourceCounts)
	{
		if (OldBuffSourceCount.Value > 0)
		{
			Transaction->RemoveBuffSourceReferenceByTagID(OldBuffSourceCount.Key, ELxCharacterEntrySource::Profession, OldBuffSourceCount.Value);
		}
	}

	ProfessionBuffSourceCounts.Reset();
	for (const FLxBuffGrantEffect& BuffEffect : InBuffGrantEffects)
	{
		if (!BuffEffect.BuffIDTag.IsValid())
		{
			continue;
		}

		Transaction->AddBuff(BuffEffect.BuffIDTag, BuffEffect.EffectProportion, BuffEffect.Duration, ELxCharacterEntrySource::Profession);
		int32& SourceCount = ProfessionBuffSourceCounts.FindOrAdd(BuffEffect.BuffIDTag);
		++SourceCount;
	}
}

void ULxEntryEffectDataModule::RefreshEquipmentEntryPackage()
{
	TArray<TObjectPtr<ULxEntryObjectBase>> EntryList;
	auto* Transaction = GetTransaction();
	if (!Transaction) return;
	TArray<ULxItemSlotData*> Slots;
	Transaction->GetAllEquipment(Slots);
	for (const auto& Slot : Slots)
	{
		if (Slot && Slot->IsValid()) EntryList.Append(Slot->GetItem()->GetItemEntryList());
	}
	FLxEffectPackage Package;
	Package.SourceContext.SourceType = ELxEffectPackageSource::Equipment;
	Package.SourceContext.SourceName = TEXT("装备");
	Package.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	Package.TargetActor = GetOwner();

	EquippedTriggerEntries.Reset();
	for (ULxEntryObjectBase* Entry : EntryList)
	{
		auto* Grant = Cast<ULxEntryObjectCreateBuff>(Entry);
		if (Grant && Grant->GetCreateBuffData().Trigger != ELxEquipmentTrigger::Immediate)
			EquippedTriggerEntries.Add(Grant);
		else if (Entry && Entry->GetEntryBase())
		{
			const auto* Item = Cast<ULxEquipment>(Entry->GetOuter());
			Entry->AppendEffectsToPackage(Package, Item ? Item->GetItemEntryEffectMultiplier() : 1.0f);
		}
	}
	ApplyItemEffects(Package);
}

void ULxEntryEffectDataModule::HandleEquipmentSkillFeedback(const FLxSkillFeedback& Feedback)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	// 增益广播可以导致换装，先收集本次事件匹配的效果再投递。
	FLxEffectPackage Grants;
	Grants.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	Grants.SourceContext.SourceType = ELxEffectPackageSource::Other;
	Grants.SourceContext.SourceActor = GetOwner();
	Grants.SourceContext.SourceName = TEXT("装备触发");
	Grants.TargetActor = GetOwner();
	for (const ULxEntryObjectCreateBuff* Entry : EquippedTriggerEntries)
	{
		const FLxEntryCreateBuff& Rule = Entry->GetCreateBuffData();
		bool bMatches = Rule.Trigger == Feedback.Event;
		if (Rule.Trigger == ELxEquipmentTrigger::TargetKind)
			bMatches = Feedback.Event == ELxEquipmentTrigger::Hit && Feedback.TargetKinds.HasTag(Rule.RequiredKind);
		if (Rule.Trigger == ELxEquipmentTrigger::DistinctTargets)
			bMatches = Feedback.Event == ELxEquipmentTrigger::Hit && Feedback.bNewTarget && Feedback.DistinctTargets == Rule.TargetCount;
		if (!bMatches || !Rule.BuffIDTag.IsValid()) continue;
		const ULxEquipment* Equipment = Cast<ULxEquipment>(Entry->GetOuter());
		auto& Grant = Grants.BuffGrantEffects.AddDefaulted_GetRef();
		Grant.BuffIDTag = Rule.BuffIDTag;
		Grant.Duration = Rule.BuffDuration;
		Grant.EffectProportion = Entry->GetEntryQuote().EntryProportion * (Equipment ? Equipment->GetItemEntryEffectMultiplier() : 1.0f);
	}
	if (!Grants.BuffGrantEffects.IsEmpty()) ApplyItemEffects(Grants);
}

void ULxEntryEffectDataModule::RefreshBuffEntryPackage()
{
	FLxEffectPackage EffectPackage;
	EffectPackage.SourceContext.SourceType = ELxEffectPackageSource::Buff;
	EffectPackage.SourceContext.SourceName = FName(*StaticEnum<ELxCharacterEntrySource>()->GetNameStringByValue(
		static_cast<int64>(ELxCharacterEntrySource::Buff)));
	EffectPackage.TargetActor = GetOwner();
	EffectPackage.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;

	TArray<ULxBuff*> BuffList;
	auto* Transaction = GetTransaction();
	if (!Transaction) return;
	Transaction->GetActiveBuffs(BuffList);
	RefreshSchedule(BuffList);
	for (ULxBuff* BuffLogic : BuffList)
	{
		const float Scale = Transaction->GetBuffEffectProportion(BuffLogic);
		for (ULxEntryObjectBase* Entry : BuffLogic->GetItemEntryList())
		{
			// 恢复和扣减只在周期到达时结算，不能随列表刷新重复执行。
			if (Entry && Entry->GetEntryBase() && Entry->GetEntryType() != ELxEntryType::AttributeRecovery
				&& Entry->GetEntryType() != ELxEntryType::Damage)
				Entry->AppendEffectsToPackage(EffectPackage, Scale);
		}
	}
	ApplyItemEffects(EffectPackage);
}

void ULxEntryEffectDataModule::RefreshProfessionEffectPackages()
{
	// 职业事实在客户端只用于显示，属性和 Buff 结果由服务器各自同步。
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;

	TArray<FLxEffectPackage> Packages;
	auto* Transaction = GetTransaction();
	if (!Transaction) return;
	Transaction->BuildAllProfessionEffectPackages(Packages);
	TMap<FName, FLxEffectSourceContext> Sources;
	TArray<FLxBuffGrantEffect> Grants;
	for (auto& Package : Packages)
	{
		Sources.Add(Package.SourceContext.MakeSourceKey(), Package.SourceContext);
		Grants.Append(Package.BuffGrantEffects);
		Package.BuffGrantEffects.Reset();
		ApplyItemEffects(Package);
	}
	for (const auto& Previous : ProfessionSources)
	{
		if (Sources.Contains(Previous.Key)) continue;
		FLxEffectPackage Empty;
		Empty.SourceContext = Previous.Value;
		Empty.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
		ApplyItemEffects(Empty);
	}
	ProfessionSources = MoveTemp(Sources);
	SyncProfessionBuffGrantEffects(Grants);
}

void ULxEntryEffectDataModule::HandleBackpackItemUsed(ULxItemBase* UsedItem)
{
	if (UsedItem == nullptr)
	{
		return;
	}

	FLxEffectPackage Package;
	Package.SourceContext.SourceType = ELxEffectPackageSource::Backpack;
	Package.SourceContext.SourceActor = GetOwner();
	Package.TargetActor = GetOwner();
	Package.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	for (ULxEntryObjectBase* Entry : UsedItem->GetItemEntryList())
		if (Entry && Entry->GetEntryBase()) Entry->AppendEffectsToPackage(Package);
	ApplyItemEffects(Package);
}

namespace
{
	/** 周期从实例加入时开始，按百分之一秒取整，常驻修正不参与轮询。 */
	double GetManagedEntryInterval(const ULxEntryObjectBase* Entry)
	{
		if (!IsValid(Entry) || !Entry->GetEntryBase()) return 0.00;
		switch (Entry->GetEntryType())
		{
		case ELxEntryType::Damage:
		case ELxEntryType::AttributeRecovery:
		case ELxEntryType::CreateBuff:
		case ELxEntryType::GrantSkill:
		case ELxEntryType::GrantProfession:
			break;
		default:
			return 0.00;
		}
		const double Interval = Entry->GetEntryQuote().EntryCD;
		return FMath::IsFinite(Interval)
			? FMath::Max<double>(BUFF_COMPONENT_TIMER_INTERVAL, FMath::RoundToDouble(Interval * 100.00) / 100.00)
			: 0.00;
	}
}

void ULxEntryEffectDataModule::RefreshSchedule(const TArray<ULxBuff*>& Buffs)
{
	auto* Transaction = GetTransaction();
	auto* World = GetWorld();
	if (!Transaction || !World || !GetOwner() || !GetOwner()->HasAuthority()) return;

	TMap<TWeakObjectPtr<ULxEntryObjectBase>, double> Active;
	bool bCountdown = false;
	for (ULxBuff* Buff : Buffs)
	{
		double Start, End;
		bool bMaintained;
		if (!Transaction->ReadBuffTiming(Buff, Start, End, bMaintained)) continue;
		bCountdown |= End >= 0.00 && (!bMaintained || Buff->GetRemainingDuration() > 0.00f);
		for (ULxEntryObjectBase* Entry : Buff->GetItemEntryList())
		{
			const double Interval = GetManagedEntryInterval(Entry);
			if (Interval <= 0.00) continue;
			const double* Existing = NextActivation.Find(Entry);
			Active.Add(Entry, Existing ? *Existing : Start + Interval);
		}
	}
	NextActivation = MoveTemp(Active);
	if (!bCountdown && NextActivation.IsEmpty() && PoisonEnd < 0.00 && ChargeEnd < 0.00)
	{
		StopClock();
	}
	else EnsureClock();
}

void ULxEntryEffectDataModule::ProcessDueEntries()
{
	auto* Transaction = GetTransaction();
	if (!Transaction || !GetWorld() || !GetOwner() || !GetOwner()->HasAuthority())
	{
		Shutdown();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bTimedCombat = PoisonEnd >= 0.00 || ChargeEnd >= 0.00;
	AdvanceCombatEffects(Now);
	TArray<ULxBuff*> Buffs;
	Transaction->GetActiveBuffs(Buffs);
	bool bChanged = false;
	bool bReschedule = Buffs.IsEmpty() || (bTimedCombat && PoisonEnd < 0.00 && ChargeEnd < 0.00);
	for (ULxBuff* Buff : Buffs)
	{
		// 效果回调可移除其他实例，每次都重新核对仍然有效的来源。
		double Start, End;
		bool bMaintained;
		if (!IsValid(Buff) || !Transaction->ReadBuffTiming(Buff, Start, End, bMaintained)) continue;
		const bool bTimed = End >= 0.00;
		const bool bExpired = bTimed && !bMaintained && Now + KINDA_SMALL_NUMBER >= End;
		if (bTimed)
		{
			const float Remaining = static_cast<float>(FMath::RoundToDouble(FMath::Max(0.00, End - Now) * 100.00) / 100.00);
			if (Remaining != Buff->GetRemainingDuration())
			{
				Transaction->UpdateBuffRemaining(Buff, Remaining);
				bChanged = true;
				bReschedule |= bMaintained && Remaining == 0.00f;
			}
		}

		// 只结算截至失效时刻已走完的周期，包含恰好落在结束时刻的最后一次。
		const double Cutoff = bExpired ? End : Now;
		const bool bBlocked = Buff->RequiresNonCombatPeriods() && RecentlyInCombat();
		FLxEffectPackage Package;
		Package.SourceContext.SourceType = ELxEffectPackageSource::Buff;
		Package.SourceContext.SourceName = TEXT("增益周期");
		Package.SourceContext.SourceActor = GetOwner();
		Package.SourceContext.SourceObject = Buff;
		Package.TargetActor = GetOwner();
		Package.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
		const float Scale = Transaction->GetBuffEffectProportion(Buff);
		for (ULxEntryObjectBase* Entry : Buff->GetItemEntryList())
		{
			double* Next = NextActivation.Find(Entry);
			if (!Next || *Next > Cutoff + KINDA_SMALL_NUMBER) continue;
			const double Interval = GetManagedEntryInterval(Entry);
			if (Interval <= 0.00) continue;
			// 长帧可能跨过多次触发；到期时按有效窗口补齐，避免提前移除漏算。
			const double Due = 1.00 + FMath::FloorToDouble((Cutoff + KINDA_SMALL_NUMBER - *Next) / Interval);
			*Next += Due * Interval;
			if (bBlocked) continue;
			for (double Count = 0.00; Count < Due; ++Count)
				Entry->AppendEffectsToPackage(Package, Scale);
		}
		if (!Package.IsEmpty())
		{
			ApplyItemEffects(Package);
			bChanged = true;
		}
		// 结算可能重入并续期，避免用旧的截止时刻移除新状态。
		if (bExpired && Transaction->ReadBuffTiming(Buff, Start, End, bMaintained)
			&& !bMaintained && End >= 0.00 && End <= Now + KINDA_SMALL_NUMBER)
		{
			Transaction->RemoveBuff(Buff);
		}
	}
	if (bChanged) Transaction->PublishBuffTiming();
	if (bReschedule)
	{
		Transaction->GetActiveBuffs(Buffs);
		RefreshSchedule(Buffs);
	}
}

void ULxEntryEffectDataModule::Shutdown()
{
	StopClock();
	NextActivation.Reset();
	EquippedTriggerEntries.Reset();
	EquipmentBuffSourceCounts.Reset();
	ProfessionBuffSourceCounts.Reset();
	ProfessionSources.Reset();
	LastCombatTime = -1.00;
	NextPoison = PoisonEnd = ChargeEnd = -1.00;
	PoisonSource.Reset();
}

bool ULxEntryEffectDataModule::RecentlyInCombat() const
{
	return GetWorld() && LastCombatTime >= 0.00 && GetWorld()->GetTimeSeconds() - LastCombatTime < 5.00;
}

void ULxEntryEffectDataModule::EnsureClock()
{
	if (!GetWorld()) return;
	auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>();
	if (Queue && !Queue->Subscribed(ELxPulse::Effects, this))
		Queue->Subscribe(ELxPulse::Effects, this, FSimpleDelegate::CreateUObject(this, &ThisClass::ProcessDueEntries));
}

void ULxEntryEffectDataModule::StopClock()
{
	if (auto* Queue = GetWorld() ? GetWorld()->GetSubsystem<ULxWorldScheduler>() : nullptr)
		Queue->Subscribe(ELxPulse::Effects, this);
}

void ULxEntryEffectDataModule::StartPoison(AActor* Source)
{
	auto* T = GetTransaction();
	if (!GetWorld() || !T) return;
	const auto Poison = FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.中毒"), false);
	if (!Poison.IsValid()) return;
	PoisonSource = Source;
	NextPoison = GetWorld()->GetTimeSeconds() + 1.00;
	PoisonEnd = GetWorld()->GetTimeSeconds() + 6.00;
	T->AddStateTagFromSource(LxTag_CharacterState_ElementAbnormal, Poison, TEXT("野外怪物中毒"));
	EnsureClock();
}

void ULxEntryEffectDataModule::ClearPoison()
{
	NextPoison = PoisonEnd = -1.00;
	PoisonSource.Reset();
	if (auto* T = GetTransaction())
	{
		T->RemoveStateTagsFromSource(TEXT("野外怪物中毒"));
		TArray<ULxBuff*> Active;
		T->GetActiveBuffs(Active);
		RefreshSchedule(Active);
	}
}

void ULxEntryEffectDataModule::StartCharge(float Percent)
{
	auto* T = GetTransaction();
	if (!GetWorld() || !T) return;
	FLxEffectPackage Charge;
	Charge.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
	Charge.SourceContext.SourceActor = GetOwner();
	Charge.SourceContext.SourceName = TEXT("兽裔种族充能");
	auto& Modifier = Charge.AttributeModifierEffects.AddDefaulted_GetRef();
	Modifier.AttributeIDTag = LxTag_Attribute_Resource_Mana;
	Modifier.ModifierTarget = ELxAttributeModifierTarget::ToOutputPerSecond;
	Modifier.ModifierOperation = ELxAttributeModifierOperation::AddTotalPercent;
	Modifier.ModifierValue = Percent;
	ChargeEnd = GetWorld()->GetTimeSeconds() + 4.00;
	T->ApplyOrUpdateCachedEffectPackage(Charge.SourceContext.SourceName, Charge);
	EnsureClock();
}

void ULxEntryEffectDataModule::AdvanceCombatEffects(double Now)
{
	auto* T = GetTransaction();
	if (!T) return;
	if (ChargeEnd >= 0.00 && Now + KINDA_SMALL_NUMBER >= ChargeEnd)
	{
		ChargeEnd = -1.00;
		T->RemoveCachedEffectPackage(TEXT("兽裔种族充能"));
	}
	if (PoisonEnd < 0.00) return;
	while (NextPoison >= 0.00 && NextPoison <= FMath::Min(Now, PoisonEnd) + KINDA_SMALL_NUMBER && T->IsCharacterAlive())
	{
		NextPoison += 1.00;
		FLxEffectPackage Tick;
		Tick.SourceContext.SourceType = ELxEffectPackageSource::Other;
		Tick.SourceContext.SourceActor = PoisonSource.Get();
		Tick.SourceContext.SourceName = TEXT("野外怪物中毒");
		Tick.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
		auto& Damage = Tick.DamageEffects.AddDefaulted_GetRef();
		Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
		auto& Value = Damage.DamageValues.AddDefaulted_GetRef();
		Value.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.毒素伤害"));
		Value.DamageValue = Damage.DamageValue = 3.00f;
		Damage.DamageTags.AddTag(Value.DamageTypeTag);
		FLxEffectPackage Outgoing;
		auto* Source = PoisonSource.IsValid() ? PoisonSource->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (Source && Source->BuildOutgoingEffectPackage(Tick, GetOwner(), Outgoing)) T->ReceiveEffectPackage(Outgoing);
		else T->ReceiveEffectPackage(Tick);
	}
	if (!T->IsCharacterAlive() || Now + KINDA_SMALL_NUMBER >= PoisonEnd) ClearPoison();
}
