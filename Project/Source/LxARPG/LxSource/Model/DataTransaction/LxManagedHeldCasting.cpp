#include "LxManagedSkillCastModule.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntryTableConfig.h"
#include "Engine/World.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Core/Database/LxConstValue.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxTrainingDummyCharacter.h"

namespace
{
	/** 琥珀法杖仅在本次技能含火焰伤害词条时增加输出速度。 */
	float ManagedManaOutput(const ULxSkill* Skill, const ULxCharacterDataTransactionComponent& Attributes)
	{
		const float Base = Attributes.GetManaOutputPerSecond();
		if (!Skill || !Skill->FlowAsset
			|| !Attributes.HasEquippedItem(TEXT("物品.装备.武器.法杖.单手法杖.琥珀法杖"))) return Base;
		for (const FLxSkillEntryPackage& Package : Skill->FlowAsset->EntryPackages)
			for (const FLxEntryQuote& Quote : Package.EntryQuotes)
			{
				const FLxEntryBase* Entry = LxEntryConfig::GetEntryData(Quote.EntryID);
				if (Entry && Entry->EntryType == ELxEntryType::Damage
					&& static_cast<const FLxEntryDamage*>(Entry)->DamageTypeTag.GetTagName() == TEXT("通用效果.伤害效果.火焰伤害"))
					return Base * 1.10f;
			}
		return Base;
	}

	/** 将输出预算限制为完整百分位，零碎预算由施法会话继续累积。 */
	double ManagedWholeManaUnits(const double Value)
	{
		return FMath::FloorToDouble(FMath::Max(0.0, Value) * 100.0 + 0.000001) / 100.0;
	}

	/** 按木桩用途记录成功施法。公会基础训练须满充能，自制训练须匹配封装实例。 */
	void RecordManagedPractice(ALxBaseCharacter& Character, const FLxSkillCastContext& Context, bool bFullCharge)
	{
		const auto* Dummy = Cast<ALxTrainingDummyCharacter>(Context.TargetActor.Get());
		if (!Dummy || FVector::DistSquared(Character.GetActorLocation(), Dummy->GetActorLocation()) > FMath::Square(1200.00f))
		{
			return;
		}
		const AController* Controller = Character.GetController();
		if (!Controller || !Controller->LineOfSightTo(Dummy)) return;
		if (auto* Quests = Character.FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			if (bFullCharge && Dummy->ActorHasTag(TEXT("公会充能训练")))
				Quests->RecordItemUse(FGameplayTag::RequestGameplayTag(TEXT("物品.技能.公会充能训练"), false));
			if (Dummy->ActorHasTag(TEXT("自制符文靶场")))
				if (const auto* Item = Cast<ULxSkillItem>(Context.SourceObject.Get()); Item && Item->GetRuneSkillId().IsValid())
					Quests->RecordItemUse(FGameplayTag::RequestGameplayTag(TEXT("物品.技能.自制符文靶场训练"), false), Item->GetRuneSkillId());
		}
	}
}

void ULxManagedSkillCastModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedSkillCastModule, SkillCastState);
	DOREPLIFETIME(ULxManagedSkillCastModule, ActiveCastId);
	DOREPLIFETIME(ULxManagedSkillCastModule, bHoldingSkillCast);
	DOREPLIFETIME(ULxManagedSkillCastModule, HeldSkillId);
	DOREPLIFETIME(ULxManagedSkillCastModule, HeldChargeProgress);
	DOREPLIFETIME(ULxManagedSkillCastModule, ActiveToggleSkillIds);
}

bool ULxManagedSkillCastModule::StartHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid() || !OwnerComponent || !GetOwner()) return false;
	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill) return false;
	const FLxSkillCastContext Context = NormalizeCastContext(InCastContext, InSkillItem);
	if (Skill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle)
		return HandleSkillReleaseInput(Skill, ELxSkillReleaseInputState::Start, Context);
	if (!GetOwner()->HasAuthority())
	{
		bHoldingSkillCast = true;
		HeldSkillId = InSkillItem->ItemIDTag();
		OwnerComponent->ServerHandleSkillItemReleaseInput(HeldSkillId, ELxSkillReleaseInputState::HoldStart,
			Context.TargetActor, Context.AimLocation, Context.bHasAimLocation, Context.AimDirection, Context.bHasAimDirection, FGuid());
		BeginSustainedAimTracking(Skill);
		return true;
	}
	return StartHeldSkill(Skill, Context);
}

bool ULxManagedSkillCastModule::SwitchHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid() || !OwnerComponent || !GetOwner()) return false;
	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill) return false;
	const FLxSkillCastContext Context = NormalizeCastContext(InCastContext, InSkillItem);
	if (Skill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle) { StopHeldSkillCast(true); return true; }
	if (!GetOwner()->HasAuthority())
	{
		if (!bHoldingSkillCast) return StartHeldSkillItem(InSkillItem, Context);
		HeldSkillId = InSkillItem->ItemIDTag();
		bHasPendingHeldAim = false;
		BeginSustainedAimTracking(Skill);
		OwnerComponent->ServerHandleSkillItemReleaseInput(HeldSkillId, ELxSkillReleaseInputState::HoldSwitch,
			Context.TargetActor, Context.AimLocation, Context.bHasAimLocation, Context.AimDirection, Context.bHasAimDirection, FGuid());
		return true;
	}
	return SwitchHeldSkill(Skill, Context);
}

bool ULxManagedSkillCastModule::StartHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() || !OwnerComponent || !InSkill) return false;
	if (InSkill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle) return ToggleSkill(InSkill, InCastContext);
	if (bHoldingSkillCast) return SwitchHeldSkill(InSkill, InCastContext);
	auto* Attributes = GetTransaction();
	if (!Attributes || !Attributes->IsCharacterAlive() || !IsSkillCastIdle() || !OwnerComponent->CanStartSkillCast()
		|| !InitializeSkillForCast(InSkill, InCastContext)) return false;
	bHoldingSkillCast = true;
	bHeldPoseReady = false;
	++HeldSelectionRevision;
	bHeldSustainedStartupPaid = false;
	HeldReleaseCount = 0;
	HeldChargedMana = HeldMaintenanceCredit = HeldOutputRemainder = 0.0;
	HeldMaintenanceCostRemainder = HeldOverdueMaintenanceMana = 0.0;
	LastHeldFreeReleaseTime = -1.0;
	LastHeldManaGameTime = GetWorld()->GetTimeSeconds();
	CachedHeldOutputRate = ManagedManaOutput(InSkill, *Attributes);
	CurrentCastingSkill = InSkill;
	HeldSkillId = ResolveSkillItemIDTag(InSkill);
	const uint32 StartedSelectionRevision = HeldSelectionRevision;
	SetSkillCastState(ELxSkillCastState::Charging);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || StartedSelectionRevision != HeldSelectionRevision) return false;
	SetHeldChargeProgress(0.f);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || StartedSelectionRevision != HeldSelectionRevision) return false;
	Attributes->OnTypedAttributeSnapshotChanged.RemoveAll(this);
	Attributes->OnTypedAttributeSnapshotChanged.AddUniqueDynamic(this, &ULxManagedSkillCastModule::HandleHeldAttributesChanged);
	BeginSustainedAimTracking();
	BeginAnimationSkillRelease(InSkill, ELxManagedReleaseExecution::ManaCharge);
	if (!ActiveCastId.IsValid()) { StopHeldSkillCast(true); return false; }
	ScheduleHeldManaCastUpdate();
	return true;
}

bool ULxManagedSkillCastModule::SwitchHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !InSkill) return false;
	if (InSkill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle) { StopHeldSkillCast(true); return true; }
	if (!bHoldingSkillCast) return StartHeldSkill(InSkill, InCastContext);
	if (CurrentCastingSkill == InSkill)
	{
		CurrentCastContext = NormalizeCastContext(InCastContext);
		InSkill->PrepareSkillForCast(CurrentCastContext);
		return true;
	}
	// 先验证新配置，失败时仍维持原技能，不改变当前动画会话。
	FText Error;
	if (!InSkill->FlowAsset || !InSkill->FlowAsset->Validate(Error)) return false;
	UpdateHeldManaCast();
	if (!bHoldingSkillCast) return false;
	const uint32 PreviousSelectionRevision = HeldSelectionRevision;
	ClearHeldControlledSkill();
	if (!bHoldingSkillCast || PreviousSelectionRevision != HeldSelectionRevision) return false;
	if (!InitializeSkillForCast(InSkill, InCastContext)) { StopHeldSkillCast(true); return false; }
	CurrentCastingSkill = InSkill;
	HeldSkillId = ResolveSkillItemIDTag(InSkill);
	HeldChargedMana = HeldMaintenanceCredit = HeldOutputRemainder = 0.0;
	++HeldSelectionRevision;
	HeldMaintenanceCostRemainder = HeldOverdueMaintenanceMana = 0.0;
	bHeldSustainedStartupPaid = false;
	HeldMaintenanceEndTime = 0.0;
	LastHeldManaGameTime = GetWorld()->GetTimeSeconds();
	const uint32 SwitchedSelectionRevision = HeldSelectionRevision;
	SetSkillCastState(ELxSkillCastState::Charging);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || SwitchedSelectionRevision != HeldSelectionRevision) return false;
	SetHeldChargeProgress(0.f);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || SwitchedSelectionRevision != HeldSelectionRevision) return false;
	BeginSustainedAimTracking(InSkill);
	if (bHeldPoseReady) BeginHeldManaChargeCycle();
	ScheduleHeldManaCastUpdate();
	return true;
}

bool ULxManagedSkillCastModule::ReportHeldCastPoseReady()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !bHoldingSkillCast || bHeldPoseReady || !CurrentCastingSkill) return false;
	bHeldPoseReady = true;
	bReleaseExecuted = true;
	LastHeldManaGameTime = GetWorld()->GetTimeSeconds();
	if (OwnerComponent) OwnerComponent->RequestSetSkillActionPoseHeld(true);
	BeginHeldManaChargeCycle();
	UpdateHeldManaCast();
	return bHoldingSkillCast && bHeldPoseReady;
}

void ULxManagedSkillCastModule::ClearHeldControlledSkill()
{
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Skill) return;
	if (Skill->IsSustainedReleaseActive()) Skill->TryCancelSustainedRelease();
	else Skill->TryCancelSkillRelease();
	Skill->CompleteSkillReleaseTiming();
	Skill->UpdateManaChargeProgress(0.f);
}

bool ULxManagedSkillCastModule::StopHeldSkillCast(bool bCancel)
{
	if (!GetOwner() || !OwnerComponent) return false;
	if (!GetOwner()->HasAuthority())
	{
		const bool bWasHolding = bHoldingSkillCast;
		bHoldingSkillCast = false;
		EndSustainedAimTracking();
		OwnerComponent->ServerHandleSkillItemReleaseInput(HeldSkillId,
			bCancel ? ELxSkillReleaseInputState::HoldCancel : ELxSkillReleaseInputState::HoldEnd,
			nullptr, FVector::ZeroVector, false, FVector::ForwardVector, false, FGuid());
		HeldChargeProgress = 0.f;
		OnRep_HeldCastProgress();
		return bWasHolding;
	}
	if (!bHoldingSkillCast) return false;
	// 松键由服务器补算最后一段供能，不使用客户端显示进度。
	if (!bCancel && bHeldPoseReady && CurrentCastingSkill && !CurrentCastingSkill->IsSustainedReleaseSkill()
		&& CurrentCastingSkill->GetManaCostForRelease() > 0.0f)
	{
		const uint32 Revision = HeldSelectionRevision;
		const FGuid CastId = ActiveCastId;
		AdvanceHeldManaCast(true);
		if (!bHoldingSkillCast || Revision != HeldSelectionRevision || CastId != ActiveCastId) return true;
	}
	// 先撤销按住标志，停止流程发出的回调不能重新进入本次供能。
	bHoldingSkillCast = false;
	++HeldSelectionRevision;
	if (auto* Scheduler = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Scheduler->Cancel(HeldManaTimer);
	HeldManaTimer = 0;
	if (auto* Attributes = GetTransaction()) Attributes->OnTypedAttributeSnapshotChanged.RemoveAll(this);
	ClearHeldControlledSkill();
	EndSustainedAimTracking();
	OwnerComponent->RequestSetSkillActionPoseHeld(false);
	OwnerComponent->RequestStopSkillActionAnimation();
	ClearAnimationSkillRelease(true);
	bHeldPoseReady = bHeldSustainedStartupPaid = false;
	HeldChargedMana = HeldMaintenanceCredit = HeldOutputRemainder = 0.0;
	HeldMaintenanceCostRemainder = HeldOverdueMaintenanceMana = 0.0;
	HeldSkillId = FGameplayTag();
	SetHeldChargeProgress(0.f);
	ResetSkillCastState();
	return true;
}

void ULxManagedSkillCastModule::BeginHeldManaChargeCycle()
{
	ULxSkill* Skill = CurrentCastingSkill.Get();
	const uint32 SelectionRevision = HeldSelectionRevision;
	HeldChargedMana = 0.0;
	SetHeldChargeProgress(0.f);
	if (!bHoldingSkillCast || CurrentCastingSkill != Skill || SelectionRevision != HeldSelectionRevision) return;
	if (Skill && !Skill->BeginSkillCharge()) StopHeldSkillCast(true);
}

void ULxManagedSkillCastModule::UpdateHeldManaCast()
{
	AdvanceHeldManaCast(false);
}

void ULxManagedSkillCastModule::AdvanceHeldManaCast(bool bReleaseOnKeyUp)
{
	if (bUpdatingHeldMana || !bHoldingSkillCast || !GetWorld() || !GetOwner() || !GetOwner()->HasAuthority()) return;
	ALxBaseCharacter* Character = GetCharacterOwner();
	auto* Attributes = GetTransaction();
	if (!Attributes || !Attributes->IsCharacterAlive() || !CurrentCastingSkill) { StopHeldSkillCast(true); return; }
	const auto* RuneItem = Cast<ULxSkillItem>(CurrentCastContext.SourceObject.Get());
	if (Character && Character->IsPlayerControlled() && RuneItem && RuneItem->GetRuneSkillId().IsValid())
	{
		const auto* Backpack = GetTransaction();
		if (!Backpack || !Backpack->CanCastRuneRecipe(RuneItem->GetRuneSkillId())) { StopHeldSkillCast(true); return; }
	}
	if (!bHeldPoseReady) { ScheduleHeldManaCastUpdate(); return; }
	TGuardValue<bool> UpdateGuard(bUpdatingHeldMana, true);
	const uint32 SelectionRevision = HeldSelectionRevision;
	const FGuid SessionCastId = ActiveCastId;
	const double Now = GetWorld()->GetTimeSeconds();
	const double Elapsed = FMath::Max(0.0, Now - LastHeldManaGameTime);
	LastHeldManaGameTime = Now;
	const double RawBudget = CachedHeldOutputRate * Elapsed + HeldOutputRemainder;
	double OutputBudget = ManagedWholeManaUnits(RawBudget);
	HeldOutputRemainder = FMath::Max(0.0, RawBudget - OutputBudget);
	CachedHeldOutputRate = ManagedManaOutput(CurrentCastingSkill.Get(), *Attributes);
	// 单帧限制只防止零费用或异常配置形成无限循环，正常完成时间仍由魔力输出率决定。
	for (int32 Iteration = 0; Iteration < 64 && bHoldingSkillCast && CurrentCastingSkill; ++Iteration)
	{
		ULxSkill* Skill = CurrentCastingSkill.Get();
		// 技能蓝图和属性通知可以同步切换或结束施法，返回后必须确认旧会话仍有效。
		const auto IsCurrentSelection = [this, Skill, SelectionRevision, SessionCastId]()
		{
			return bHoldingSkillCast && CurrentCastingSkill == Skill
				&& SelectionRevision == HeldSelectionRevision && SessionCastId == ActiveCastId;
		};
		Skill->PrepareSkillForCast(CurrentCastContext);
		if (!IsCurrentSelection()) break;
		const bool bSustained = Skill->IsSustainedReleaseSkill();
		const double ManaCost = Skill->GetManaCostForRelease();
		if (!bSustained || !bHeldSustainedStartupPaid)
		{
			if (ManaCost > HeldChargedMana)
			{
				const float Supplied = Attributes->SupplyManaForSkill(static_cast<float>(ManaCost - HeldChargedMana), static_cast<float>(OutputBudget));
				if (!bHoldingSkillCast || CurrentCastingSkill != Skill || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
				// 供给端已扣除完整百分位。将浮点返回值恢复为百分位，防止充能卡在差 0.01。
				HeldChargedMana = FMath::RoundToDouble((HeldChargedMana + Supplied) * 100.00) / 100.00;
				OutputBudget = FMath::Max(0.00, FMath::RoundToDouble((OutputBudget - Supplied) * 100.00) / 100.00);
				SetHeldChargeProgress(static_cast<float>(HeldChargedMana / ManaCost));
				if (!bHoldingSkillCast || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
				if (ManaCost - HeldChargedMana > 0.0001 && !(bReleaseOnKeyUp && !bSustained && HeldChargedMana > 0.0)) break;
			}
			if (bSustained)
			{
				bHeldSustainedStartupPaid = true;
				SetHeldChargeProgress(1.f);
				if (!IsCurrentSelection()) break;
			}
			else
			{
				if (ManaCost <= 0.0 && LastHeldFreeReleaseTime >= 0.0
					&& Now - LastHeldFreeReleaseTime < LxResourceTimeSliceSeconds - 0.0001) break;
				const bool bTimingReady = Skill->CanSkillCharge()
					? Skill->TryBeginChargeSkillReleaseTiming() : Skill->TryBeginDirectSkillReleaseTiming();
				const float Power = bReleaseOnKeyUp && ManaCost > 0.0
					? FMath::Clamp(static_cast<float>(HeldChargedMana / ManaCost), 0.0f, 1.0f) : 1.0f;
				// 执行技能可能同步更新瞄准，保留本次实际使用的上下文。
				const FLxSkillCastContext ReleaseContext = CurrentCastContext;
				const bool bReleased = bTimingReady && (Skill->CanSkillCharge()
					? Skill->ExecuteChargeSkillRelease(Power) : Skill->ExecuteDirectSkillRelease(Power));
				if (!IsCurrentSelection()) break;
				if (!bReleased) { StopHeldSkillCast(true); break; }
				if (!bHoldingSkillCast || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
				Skill->CompleteSkillReleaseTiming();
				++HeldReleaseCount;
				if (Character) RecordManagedPractice(*Character, ReleaseContext, ManaCost > 0.0 && Power >= 0.9999f);
				if (!IsCurrentSelection()) break;
				if (bReleaseOnKeyUp) break;
				if (ManaCost <= 0.0) LastHeldFreeReleaseTime = Now;
				if (!bHoldingSkillCast || CurrentCastingSkill != Skill) break;
				BeginHeldManaChargeCycle();
				if (ManaCost <= 0.0 || OutputBudget <= 0.0) break;
				continue;
			}
		}

		const double RawSliceCost = static_cast<double>(Skill->GetSustainedManaPerSecond()) * LxResourceTimeSliceSeconds;
		const bool bActive = Skill->IsSustainedReleaseActive();
		const double DueSlices = bActive && Now + 0.000001 >= HeldMaintenanceEndTime
			? 1.0 + FMath::FloorToDouble(FMath::Max(0.0, Now - HeldMaintenanceEndTime) / LxResourceTimeSliceSeconds) : 0.0;
		const double RawRequiredCredit = RawSliceCost * FMath::Max(1.0, DueSlices)
			+ HeldMaintenanceCostRemainder + HeldOverdueMaintenanceMana;
		const double RequiredCredit = ManagedWholeManaUnits(RawRequiredCredit);
		if (HeldMaintenanceCredit < RequiredCredit)
		{
			const float Supplied = Attributes->SupplyManaForSkill(static_cast<float>(RequiredCredit - HeldMaintenanceCredit), static_cast<float>(OutputBudget));
			if (!bHoldingSkillCast || CurrentCastingSkill != Skill || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
			HeldMaintenanceCredit = FMath::RoundToDouble((HeldMaintenanceCredit + Supplied) * 100.00) / 100.00;
			OutputBudget = FMath::Max(0.00, FMath::RoundToDouble((OutputBudget - Supplied) * 100.00) / 100.00);
		}
		if (bActive && DueSlices <= 0.0) break;
		if (HeldMaintenanceCredit + 0.0001 < RequiredCredit)
		{
			if (bActive)
			{
				// 卡顿可能跨过多个片尾，保留已运行区间的欠费，不能在恢复时丢掉。
				const double RawOverdueCost = Skill->GetSustainedManaPerSecond()
					* FMath::Max(0.0, Now - HeldMaintenanceEndTime) + HeldMaintenanceCostRemainder;
				const double OverdueCost = ManagedWholeManaUnits(RawOverdueCost);
				HeldOverdueMaintenanceMana = FMath::Max(0.0, OverdueCost - HeldMaintenanceCredit);
				HeldMaintenanceCredit = FMath::Max(0.0, HeldMaintenanceCredit - OverdueCost);
				HeldMaintenanceCostRemainder = FMath::Max(0.0, RawOverdueCost - OverdueCost);
				Skill->TryStopSustainedRelease();
				if (!IsCurrentSelection()) break;
				SetSkillCastState(ELxSkillCastState::Charging);
				if (!IsCurrentSelection()) break;
				Skill->BeginSkillCharge();
				if (!IsCurrentSelection()) break;
			}
			SetHeldChargeProgress(RequiredCredit > 0.0 ? static_cast<float>(HeldMaintenanceCredit / RequiredCredit) : 1.f);
			break;
		}
		HeldMaintenanceCredit = FMath::Max(0.0, HeldMaintenanceCredit - RequiredCredit);
		HeldMaintenanceCostRemainder = FMath::Max(0.0, RawRequiredCredit - RequiredCredit);
		HeldOverdueMaintenanceMana = 0.0;
		if (!bActive)
		{
			const bool bReleased = Skill->TryBeginSustainedSkillReleaseTiming() && Skill->ExecuteSustainedSkillRelease();
			if (!IsCurrentSelection()) break;
			if (!bReleased) { StopHeldSkillCast(true); break; }
			Skill->CompleteSkillReleaseTiming();
			++HeldReleaseCount;
			HeldMaintenanceEndTime = Now + LxResourceTimeSliceSeconds;
			SetSkillCastState(ELxSkillCastState::SustainedReleasing);
		}
		else HeldMaintenanceEndTime += DueSlices * LxResourceTimeSliceSeconds;
		if (!IsCurrentSelection()) break;
		SetHeldChargeProgress(1.f);
		break;
	}
	if (bHoldingSkillCast)
	{
		CachedHeldOutputRate = ManagedManaOutput(CurrentCastingSkill.Get(), *Attributes);
		ScheduleHeldManaCastUpdate();
	}
}

void ULxManagedSkillCastModule::ScheduleHeldManaCastUpdate()
{
	if (!bHoldingSkillCast || !GetWorld() || !GetOwner() || !GetOwner()->HasAuthority()) return;
	double Delay = LxResourceTimeSliceSeconds;
	if (bHeldPoseReady && CurrentCastingSkill)
	{
		double MissingMana = CurrentCastingSkill->GetManaCostForRelease() - HeldChargedMana;
		if (bHeldSustainedStartupPaid)
		{
			MissingMana = FMath::Max(0.0, ManagedWholeManaUnits(CurrentCastingSkill->GetSustainedManaPerSecond() * LxResourceTimeSliceSeconds
				+ HeldMaintenanceCostRemainder + HeldOverdueMaintenanceMana) - HeldMaintenanceCredit);
			if (CurrentCastingSkill->IsSustainedReleaseActive())
				Delay = FMath::Min(Delay, FMath::Max(0.01, HeldMaintenanceEndTime - GetWorld()->GetTimeSeconds()));
		}
		const auto* Attributes = GetTransaction();
		FLxResourceAttributeData Mana;
		const bool bHasMana = Attributes && Attributes->GetResourceAttribute(
				FGameplayTag::RequestGameplayTag(TEXT("属性.资源.魔力值")), Mana) && Mana.Value >= 0.01f;
		if (MissingMana > 0.0 && CachedHeldOutputRate > 0.0 && bHasMana)
			Delay = FMath::Min(Delay, FMath::Max(0.01, MissingMana / CachedHeldOutputRate));
	}
	// 允许不足一个基础片的精确唤醒，保持蓄力完成及松键时序。
	auto* Scheduler = GetWorld()->GetSubsystem<ULxWorldScheduler>();
	Scheduler->Cancel(HeldManaTimer);
	HeldManaTimer = Scheduler->Add(this, FSimpleDelegate::CreateUObject(this,
		&ULxManagedSkillCastModule::UpdateHeldManaCast), FMath::Max(0.01, Delay), ELxWork::Critical, false);
}

void ULxManagedSkillCastModule::HandleHeldAttributesChanged(const FLxTypedAttributeSnapshot& InSnapshot)
{
	if (bHoldingSkillCast && !bUpdatingHeldMana) UpdateHeldManaCast();
}

void ULxManagedSkillCastModule::SetHeldChargeProgress(float InProgress)
{
	HeldChargeProgress = FMath::Clamp(InProgress, 0.f, 1.f);
	if (CurrentCastingSkill) CurrentCastingSkill->UpdateManaChargeProgress(HeldChargeProgress);
	OnHeldSkillChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
	if (auto* T = GetTransaction()) T->OnCastChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
}

void ULxManagedSkillCastModule::OnRep_HeldCastProgress()
{
	if (!bHoldingSkillCast) EndSustainedAimTracking();
	else if (!SustainedAimComponent) BeginSustainedAimTracking();
	OnHeldSkillChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
	if (auto* T = GetTransaction()) T->OnCastChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
}

void ULxManagedSkillCastModule::OnRep_CastState()
{
	if (auto* T = GetTransaction()) T->OnSkillCastStateChanged.Broadcast(SkillCastState);
}
