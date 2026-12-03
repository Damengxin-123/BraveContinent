#include "LxSkillCastComponent.h"

#include "LxSkill.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Core/Database/LxConstValue.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

namespace
{
	/** 将输出预算限制为完整百分位，零碎预算由施法会话继续累积。 */
	double WholeManaUnits(const double Value)
	{
		return FMath::FloorToDouble(FMath::Max(0.0, Value) * 100.0 + 0.000001) / 100.0;
	}
}

void ULxSkillCastModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxSkillCastModule, bHoldingSkillCast);
	DOREPLIFETIME(ULxSkillCastModule, HeldSkillId);
	DOREPLIFETIME(ULxSkillCastModule, HeldChargeProgress);
	DOREPLIFETIME(ULxSkillCastModule, ActiveToggleSkillIds);
}

bool ULxSkillCastModule::StartHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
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

bool ULxSkillCastModule::SwitchHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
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

bool ULxSkillCastModule::StartHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() || !OwnerComponent || !InSkill) return false;
	if (InSkill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle) return ToggleSkill(InSkill, InCastContext);
	if (bHoldingSkillCast) return SwitchHeldSkill(InSkill, InCastContext);
	ALxBaseCharacter* Character = GetCharacterOwner();
	ULxCharacterAttributeComponent* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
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
	CachedHeldOutputRate = Attributes->GetManaOutputPerSecond();
	CurrentCastingSkill = InSkill;
	HeldSkillId = ResolveSkillItemIDTag(InSkill);
	const uint32 StartedSelectionRevision = HeldSelectionRevision;
	SetSkillCastState(ELxSkillCastState::Charging);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || StartedSelectionRevision != HeldSelectionRevision) return false;
	SetHeldChargeProgress(0.f);
	if (!bHoldingSkillCast || CurrentCastingSkill != InSkill || StartedSelectionRevision != HeldSelectionRevision) return false;
	Attributes->OnTypedAttributeSnapshotChanged.RemoveAll(this);
	Attributes->OnTypedAttributeSnapshotChanged.AddUObject(this, &ULxSkillCastModule::HandleHeldAttributesChanged);
	BeginSustainedAimTracking();
	BeginAnimationSkillRelease(InSkill, ELxPendingSkillReleaseExecution::ManaCharge);
	if (!ActiveCastId.IsValid()) { StopHeldSkillCast(true); return false; }
	ScheduleHeldManaCastUpdate();
	return true;
}

bool ULxSkillCastModule::SwitchHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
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

bool ULxSkillCastModule::ReportHeldCastPoseReady()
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

void ULxSkillCastModule::ClearHeldControlledSkill()
{
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Skill) return;
	if (Skill->IsSustainedReleaseActive()) Skill->TryCancelSustainedRelease();
	else Skill->TryCancelSkillRelease();
	Skill->CompleteSkillReleaseTiming();
	Skill->UpdateManaChargeProgress(0.f);
}

bool ULxSkillCastModule::StopHeldSkillCast(bool bCancel)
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
	GetWorld()->GetTimerManager().ClearTimer(HeldManaTimer);
	if (ALxBaseCharacter* Character = GetCharacterOwner())
		if (ULxCharacterAttributeComponent* Attributes = Character->GetCharacterAttributeComponent())
			Attributes->OnTypedAttributeSnapshotChanged.RemoveAll(this);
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

void ULxSkillCastModule::BeginHeldManaChargeCycle()
{
	ULxSkill* Skill = CurrentCastingSkill.Get();
	const uint32 SelectionRevision = HeldSelectionRevision;
	HeldChargedMana = 0.0;
	SetHeldChargeProgress(0.f);
	if (!bHoldingSkillCast || CurrentCastingSkill != Skill || SelectionRevision != HeldSelectionRevision) return;
	if (Skill && !Skill->BeginSkillCharge()) StopHeldSkillCast(true);
}

void ULxSkillCastModule::UpdateHeldManaCast()
{
	AdvanceHeldManaCast(false);
}

void ULxSkillCastModule::AdvanceHeldManaCast(bool bReleaseOnKeyUp)
{
	if (bUpdatingHeldMana || !bHoldingSkillCast || !GetWorld() || !GetOwner() || !GetOwner()->HasAuthority()) return;
	ALxBaseCharacter* Character = GetCharacterOwner();
	ULxCharacterAttributeComponent* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
	if (!Attributes || !Attributes->IsCharacterAlive() || !CurrentCastingSkill) { StopHeldSkillCast(true); return; }
	if (!bHeldPoseReady) { ScheduleHeldManaCastUpdate(); return; }
	TGuardValue<bool> UpdateGuard(bUpdatingHeldMana, true);
	const uint32 SelectionRevision = HeldSelectionRevision;
	const FGuid SessionCastId = ActiveCastId;
	const double Now = GetWorld()->GetTimeSeconds();
	const double Elapsed = FMath::Max(0.0, Now - LastHeldManaGameTime);
	LastHeldManaGameTime = Now;
	const double RawBudget = CachedHeldOutputRate * Elapsed + HeldOutputRemainder;
	double OutputBudget = WholeManaUnits(RawBudget);
	HeldOutputRemainder = FMath::Max(0.0, RawBudget - OutputBudget);
	CachedHeldOutputRate = Attributes->GetManaOutputPerSecond();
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
				HeldChargedMana += Supplied;
				OutputBudget = FMath::Max(0.0, OutputBudget - Supplied);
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
				const bool bReleased = bTimingReady && (Skill->CanSkillCharge()
					? Skill->ExecuteChargeSkillRelease(Power) : Skill->ExecuteDirectSkillRelease(Power));
				if (!IsCurrentSelection()) break;
				if (!bReleased) { StopHeldSkillCast(true); break; }
				if (!bHoldingSkillCast || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
				Skill->CompleteSkillReleaseTiming();
				++HeldReleaseCount;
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
		const double RequiredCredit = WholeManaUnits(RawRequiredCredit);
		if (HeldMaintenanceCredit < RequiredCredit)
		{
			const float Supplied = Attributes->SupplyManaForSkill(static_cast<float>(RequiredCredit - HeldMaintenanceCredit), static_cast<float>(OutputBudget));
			if (!bHoldingSkillCast || CurrentCastingSkill != Skill || SelectionRevision != HeldSelectionRevision || SessionCastId != ActiveCastId) break;
			HeldMaintenanceCredit += Supplied;
			OutputBudget = FMath::Max(0.0, OutputBudget - Supplied);
		}
		if (bActive && DueSlices <= 0.0) break;
		if (HeldMaintenanceCredit + 0.0001 < RequiredCredit)
		{
			if (bActive)
			{
				// 卡顿可能跨过多个片尾，保留已运行区间的欠费，不能在恢复时丢掉。
				const double RawOverdueCost = Skill->GetSustainedManaPerSecond()
					* FMath::Max(0.0, Now - HeldMaintenanceEndTime) + HeldMaintenanceCostRemainder;
				const double OverdueCost = WholeManaUnits(RawOverdueCost);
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
		CachedHeldOutputRate = Attributes->GetManaOutputPerSecond();
		ScheduleHeldManaCastUpdate();
	}
}

void ULxSkillCastModule::ScheduleHeldManaCastUpdate()
{
	if (!bHoldingSkillCast || !GetWorld() || !GetOwner() || !GetOwner()->HasAuthority()) return;
	double Delay = LxResourceTimeSliceSeconds;
	if (bHeldPoseReady && CurrentCastingSkill)
	{
		double MissingMana = CurrentCastingSkill->GetManaCostForRelease() - HeldChargedMana;
		if (bHeldSustainedStartupPaid)
		{
			MissingMana = FMath::Max(0.0, WholeManaUnits(CurrentCastingSkill->GetSustainedManaPerSecond() * LxResourceTimeSliceSeconds
				+ HeldMaintenanceCostRemainder + HeldOverdueMaintenanceMana) - HeldMaintenanceCredit);
			if (CurrentCastingSkill->IsSustainedReleaseActive())
				Delay = FMath::Min(Delay, FMath::Max(0.01, HeldMaintenanceEndTime - GetWorld()->GetTimeSeconds()));
		}
		const ALxBaseCharacter* Character = GetCharacterOwner();
		const ULxCharacterAttributeComponent* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
		FLxResourceAttributeData Mana;
		const bool bHasMana = Attributes && Attributes->GetRuntimeAttributeSet()
			&& Attributes->GetRuntimeAttributeSet()->GetResourceAttribute(
				FGameplayTag::RequestGameplayTag(TEXT("属性.资源.魔力值")), Mana) && Mana.Value >= 0.01f;
		if (MissingMana > 0.0 && CachedHeldOutputRate > 0.0 && bHasMana)
			Delay = FMath::Min(Delay, FMath::Max(0.01, MissingMana / CachedHeldOutputRate));
	}
	GetWorld()->GetTimerManager().SetTimer(HeldManaTimer, this, &ULxSkillCastModule::UpdateHeldManaCast,
		static_cast<float>(FMath::Max(0.01, Delay)), false);
}

void ULxSkillCastModule::HandleHeldAttributesChanged(const FLxTypedAttributeSnapshot& InSnapshot)
{
	if (bHoldingSkillCast && !bUpdatingHeldMana) UpdateHeldManaCast();
}

void ULxSkillCastModule::SetHeldChargeProgress(float InProgress)
{
	HeldChargeProgress = FMath::Clamp(InProgress, 0.f, 1.f);
	if (CurrentCastingSkill) CurrentCastingSkill->UpdateManaChargeProgress(HeldChargeProgress);
	OnHeldSkillChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
}

void ULxSkillCastModule::OnRep_HeldCastProgress()
{
	if (!bHoldingSkillCast) EndSustainedAimTracking();
	else if (!SustainedAimComponent) BeginSustainedAimTracking();
	OnHeldSkillChargeChanged.Broadcast(HeldSkillId, HeldChargeProgress);
}
