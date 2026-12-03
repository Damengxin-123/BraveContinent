#include "LxSkillCastComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"

#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxSkill.h"

namespace
{
	/** 客户端按住施法瞄准的上报周期，单位为秒；不随图像帧率增加网络请求。 */
	constexpr float HeldAimUpdateIntervalSeconds = 0.10f;

	/** 瞄准点相对施法角色允许的最远距离，单位为米，仅在引擎坐标边界换算为厘米。 */
	constexpr double MaxHeldAimDistanceMeters = 10000.00;
}

ULxSkillCastModule::ULxSkillCastModule()
{
}

void ULxSkillCastModule::InitializeModule(ULxCharacterCombatComponent* InOwnerComponent)
{
	Super::InitializeModule(InOwnerComponent);
	CurrentCastContext = MakeSkillCastContext(this);
}

void ULxSkillCastModule::ShutdownModule()
{
	StopAllToggleSkills();
	CancelCurrentSkillRelease();
	EndSustainedAimTracking();
	Super::ShutdownModule();
}

FLxSkillCastContext ULxSkillCastModule::MakeSkillCastContext(UObject* SourceObject, AActor* TargetActor,
	FVector AimLocation, bool bHasAimLocation, FVector AimDirection, bool bHasAimDirection) const
{
	FLxSkillCastContext CastContext;
	CastContext.WorldContextObject = const_cast<ULxSkillCastModule*>(this);
	CastContext.CasterActor = GetOwner();
	CastContext.TargetActor = TargetActor;
	CastContext.SourceObject = SourceObject;
	CastContext.AimLocation = AimLocation;
	CastContext.bHasAimLocation = bHasAimLocation;
	CastContext.AimDirection = bHasAimDirection ? AimDirection.GetSafeNormal() : AimDirection;
	CastContext.bHasAimDirection = bHasAimDirection;

	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		CastContext.InstigatorController = OwnerPawn->GetController();
	}
	else if (const AActor* OwnerActor = GetOwner())
	{
		CastContext.InstigatorController = OwnerActor->GetInstigatorController();
	}

	if (const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner()))
	{
		CastContext.SpawnTransform = OwnerCharacter->GetSkillReleaseAnchorTransform();
		CastContext.bOverrideSpawnTransform = false;
	}
	else if (const AActor* OwnerActor = GetOwner())
	{
		CastContext.SpawnTransform = OwnerActor->GetActorTransform();
	}

	return CastContext;
}

bool ULxSkillCastModule::InitializeSkillForCast(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || !InSkill->FlowAsset)
	{
		return false;
	}
	if (InSkill->FlowAsset)
	{
		FText Error;
		if (!InSkill->FlowAsset->Validate(Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("拒绝释放未完成的技能流程：%s"), *Error.ToString());
			return false;
		}
	}

	CurrentCastContext = NormalizeCastContext(InCastContext);
	InSkill->OnSkillHitEntriesReady.RemoveAll(this);
	InSkill->OnSkillHitEntriesReady.AddUObject(this, &ULxSkillCastModule::HandleSkillHitEntriesReady);
	InSkill->OnPersistentSkillHitEntriesReady.RemoveAll(this);
	InSkill->OnPersistentSkillHitEntriesReady.AddUObject(this, &ULxSkillCastModule::HandlePersistentSkillHitEntriesReady);
	InSkill->OnSkillEffectsRemoved.RemoveAll(this);
	InSkill->OnSkillEffectsRemoved.AddUObject(this, &ULxSkillCastModule::HandleSkillEffectsRemoved);
	InSkill->PrepareSkillForCast(CurrentCastContext);
	return true;
}

bool ULxSkillCastModule::ReleaseSkillDirectly(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	SetSkillCastState(ELxSkillCastState::DirectReleasing);
	CurrentCastingSkill = InSkill;
	if (!InSkill->TryBeginDirectSkillReleaseTiming())
	{
		ResetSkillCastState();
		return false;
	}

	BeginAnimationSkillRelease(InSkill, ELxPendingSkillReleaseExecution::Direct);
	return true;
}

bool ULxSkillCastModule::StartSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	SetSkillCastState(ELxSkillCastState::Charging);
	CurrentCastingSkill = InSkill;
	ChargingSkill = InSkill;
	ChargingSkillItem = nullptr;
	if (!InSkill->BeginSkillCharge())
	{
		ResetSkillCastState();
		return false;
	}

	return true;
}

bool ULxSkillCastModule::EndSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	ULxSkill* SkillToEnd = InSkill ? InSkill : ChargingSkill.Get();
	if (SkillCastState != ELxSkillCastState::Charging || SkillToEnd == nullptr
		|| SkillToEnd != CurrentCastingSkill || !InitializeSkillForCast(SkillToEnd, InCastContext)
		|| !SkillToEnd->TryBeginChargeSkillReleaseTiming())
	{
		return false;
	}

	ChargingSkill = nullptr;
	ChargingSkillItem = nullptr;
	SetSkillCastState(ELxSkillCastState::DirectReleasing);
	BeginAnimationSkillRelease(SkillToEnd, ELxPendingSkillReleaseExecution::Charge);
	return true;
}

bool ULxSkillCastModule::StartSustainedRelease(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	SetSkillCastState(ELxSkillCastState::SustainedReleasing);
	CurrentCastingSkill = InSkill;
	SustainedSkill = InSkill;
	if (!InSkill->TryBeginSustainedSkillReleaseTiming())
	{
		ResetSkillCastState();
		return false;
	}

	BeginAnimationSkillRelease(InSkill, ELxPendingSkillReleaseExecution::Sustained);
	BeginSustainedAimTracking();
	return true;
}

bool ULxSkillCastModule::StopSustainedRelease(ULxSkill* InSkill)
{
	ULxSkill* SkillToStop = InSkill ? InSkill : SustainedSkill.Get();
	if (SkillCastState != ELxSkillCastState::SustainedReleasing || !SkillToStop
		|| SkillToStop != CurrentCastingSkill || SkillToStop != SustainedSkill)
	{
		return false;
	}

	ClearAnimationSkillRelease(true);
	const bool bStopped = SkillToStop->TryStopSustainedRelease();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	EndSustainedAimTracking();
	ResetSkillCastState();
	return bStopped;
}

bool ULxSkillCastModule::CancelSustainedRelease(ULxSkill* InSkill)
{
	ULxSkill* SkillToCancel = InSkill ? InSkill : SustainedSkill.Get();
	if (SkillCastState != ELxSkillCastState::SustainedReleasing || !SkillToCancel
		|| SkillToCancel != CurrentCastingSkill || SkillToCancel != SustainedSkill)
	{
		return false;
	}

	ClearAnimationSkillRelease(true);
	const bool bCancelled = SkillToCancel->TryCancelSustainedRelease();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	EndSustainedAimTracking();
	ResetSkillCastState();
	return bCancelled;
}

bool ULxSkillCastModule::CancelCurrentSkillRelease()
{
	if (bHoldingSkillCast) return StopHeldSkillCast(true);
	if (IsSkillCastIdle())
	{
		return false;
	}

	ULxSkill* SkillToCancel = CurrentCastingSkill.Get();
	bool bCancelled = false;
	if (SkillToCancel)
	{
		ClearAnimationSkillRelease(true);
		bCancelled = SkillCastState == ELxSkillCastState::SustainedReleasing
			? SkillToCancel->TryCancelSustainedRelease()
			: SkillToCancel->TryCancelSkillRelease();
		if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	}

	EndSustainedAimTracking();
	ResetSkillCastState();
	return bCancelled;
}

bool ULxSkillCastModule::FinishCurrentSkillRelease(ULxSkill* InSkill)
{
	if (bHoldingSkillCast && InSkill == CurrentCastingSkill) return true;
	if (IsSkillCastIdle() || InSkill == nullptr || InSkill != CurrentCastingSkill
		|| PendingSkillReleaseExecution != ELxPendingSkillReleaseExecution::None)
	{
		return false;
	}

	EndSustainedAimTracking();
	ResetSkillCastState();
	return true;
}

bool ULxSkillCastModule::HandleSkillReleaseInput(ULxSkill* InSkill, ELxSkillReleaseInputState InInputState, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || InInputState == ELxSkillReleaseInputState::None)
	{
		return false;
	}

	if (AActor* OwnerActor = GetOwner(); OwnerActor && !OwnerActor->HasAuthority())
	{
		const FGameplayTag SkillItemIDTag = ResolveSkillItemIDTag(InSkill);
		if (!SkillItemIDTag.IsValid())
		{
			return false;
		}

		const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext);
		if (OwnerComponent == nullptr) return false;
		const auto* Item = Cast<ULxSkillItem>(InSkill->GetOuter());
		OwnerComponent->ServerHandleSkillItemReleaseInput(SkillItemIDTag, InInputState, SkillContext.TargetActor,
			SkillContext.AimLocation, SkillContext.bHasAimLocation,
			SkillContext.AimDirection, SkillContext.bHasAimDirection, Item ? Item->GetRuneSkillId() : FGuid());
		return true;
	}

	return HandleSkillReleaseInputAuthority(InSkill, InInputState, InCastContext);
}

bool ULxSkillCastModule::HandleSkillReleaseInputAuthority(ULxSkill* InSkill,
	ELxSkillReleaseInputState InInputState, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || InInputState == ELxSkillReleaseInputState::None)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext);
	switch (InSkill->GetSkillReleaseType())
	{
	case ELxSkillReleaseType::Toggle:
		if (InInputState == ELxSkillReleaseInputState::Start) return ToggleSkill(InSkill, SkillContext);
		// 松开不关闭后台效果；只有再次按下才切换。
		return InInputState == ELxSkillReleaseInputState::End;
	case ELxSkillReleaseType::DirectRelease:
		if (InInputState == InSkill->GetDirectReleaseInputState())
		{
			if (InSkill->ShouldStopPersistentSkillOnRepeatedRelease() && InSkill->IsPersistentSkillUnitGroupActive())
			{
				return InSkill->TryStopPersistentSkillUnitGroup();
			}
			return ReleaseSkillDirectly(InSkill, SkillContext);
		}
		break;
	case ELxSkillReleaseType::ChargeRelease:
		if (InInputState == ELxSkillReleaseInputState::Start)
		{
			return StartSkillCharge(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::End)
		{
			return EndSkillCharge(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::Cancel && ChargingSkill == InSkill)
		{
			return CancelCurrentSkillRelease();
		}
		break;
	case ELxSkillReleaseType::SustainedRelease:
		if (InInputState == ELxSkillReleaseInputState::Start)
		{
			return StartSustainedRelease(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::End)
		{
			return StopSustainedRelease(InSkill);
		}
		if (InInputState == ELxSkillReleaseInputState::Cancel)
		{
			return CancelSustainedRelease(InSkill);
		}
		break;
	default:
		break;
	}

	return false;
}

void ULxSkillCastModule::HandleSkillItemReleaseInputFromServer(FGameplayTag InSkillItemIDTag,
	ELxSkillReleaseInputState InInputState, AActor* InTargetActor, FVector_NetQuantize InAimLocation,
	bool bInHasAimLocation, FVector_NetQuantizeNormal InAimDirection, bool bInHasAimDirection, FGuid InRuneSkillId)
{
	if (InInputState == ELxSkillReleaseInputState::HoldEnd || InInputState == ELxSkillReleaseInputState::HoldCancel)
	{
		StopHeldSkillCast(InInputState == ELxSkillReleaseInputState::HoldCancel);
		return;
	}
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	ULxSkillBackpackModule* SkillBackpack = OwnerCharacter ? OwnerCharacter->GetSkillBackpackComponent() : nullptr;
	ULxSkillItem* SkillItem = SkillBackpack
		? (InRuneSkillId.IsValid() ? SkillBackpack->FindRuneSkill(InRuneSkillId)
			: SkillBackpack->FindSkillItemByTagID(InSkillItemIDTag)) : nullptr;
	if (SkillItem && SkillItem->ItemIDTag() != InSkillItemIDTag) return;
	if (InRuneSkillId.IsValid() && (InInputState == ELxSkillReleaseInputState::HoldStart
		|| InInputState == ELxSkillReleaseInputState::HoldSwitch)) return;
	ULxSkill* Skill = SkillItem ? SkillItem->GetOrCreateSkillObject() : nullptr;
	if (!Skill)
	{
		return;
	}

	FLxSkillCastContext ServerContext = MakeSkillCastContext(SkillItem, InTargetActor,
		InAimLocation, bInHasAimLocation, InAimDirection, bInHasAimDirection);
	if (InInputState == ELxSkillReleaseInputState::HoldStart) { StartHeldSkill(Skill, ServerContext); return; }
	if (InInputState == ELxSkillReleaseInputState::HoldSwitch) { SwitchHeldSkill(Skill, ServerContext); return; }
	HandleSkillReleaseInputAuthority(Skill, InInputState, ServerContext);
}

void ULxSkillCastModule::PlaySkillActionAnimation(FGuid InCastId, FGameplayTag InSkillId, ELxCharacterMotionType InMotionType)
{
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterBehaviorControlComponent* BehaviorControlComponent = OwnerCharacter
		? OwnerCharacter->GetCharacterBehaviorControlComponent()
		: nullptr;
	if (!BehaviorControlComponent)
	{
		return;
	}

	FLxCharacterMotionSignal ActionMotionSignal;
	ActionMotionSignal.MotionType = InMotionType;
	ActionMotionSignal.SkillId = InSkillId;
	// 即时战斗资产可统一调整动作节奏，命中仍由动作里的正式通知结算。
	const auto* AICharacter = Cast<ALxAICharacter>(OwnerCharacter);
	const auto* InstantTree = AICharacter ? AICharacter->GetInstantCombatTree() : nullptr;
	ActionMotionSignal.MotionSpeed = InstantTree && (LxCharacterMotion::IsAttack(InMotionType) || InMotionType == ELxCharacterMotionType::Skill)
		? InstantTree->AttackAnimationRate : 1.00f;
	ActionMotionSignal.CastId = InCastId;
	ActionMotionSignal.bLoop = ActionMotionSignal.MotionType == ELxCharacterMotionType::Defend;
	BehaviorControlComponent->SendActionAnimationMotionSignal(ActionMotionSignal);
}

void ULxSkillCastModule::StopSkillActionAnimation()
{
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterBehaviorControlComponent* BehaviorControlComponent = OwnerCharacter
		? OwnerCharacter->GetCharacterBehaviorControlComponent()
		: nullptr;
	if (!BehaviorControlComponent)
	{
		return;
	}

	FLxCharacterMotionSignal ActionMotionSignal;
	ActionMotionSignal.MotionType = ELxCharacterMotionType::None;
	ActionMotionSignal.MotionSpeed = 0.0f;
	ActionMotionSignal.bLoop = ActionMotionSignal.MotionType == ELxCharacterMotionType::Defend;
	BehaviorControlComponent->SendActionAnimationMotionSignal(ActionMotionSignal);
}

void ULxSkillCastModule::BeginAnimationSkillRelease(ULxSkill* InSkill,
	ELxPendingSkillReleaseExecution InExecutionType)
{
	if (!InSkill || !GetWorld())
	{
		if (InSkill)
		{
			InSkill->CancelSkillReleaseTiming();
		}
		ResetSkillCastState();
		return;
	}

	ClearAnimationSkillRelease(false);
	PendingSkillReleaseExecution = InExecutionType;
	ActiveCastId = FGuid::NewGuid();
	ActiveSkillId = ResolveSkillItemIDTag(InSkill);
	bReleaseExecuted = false;
	ELxCharacterMotionType MotionType = InSkill->AnimationMotionType;
	if (const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner()))
		if (const ULxCharacterBehaviorControlComponent* Behavior = Character->GetCharacterBehaviorControlComponent())
		{
			const ELxCharacterMotionType BehaviorType = Behavior->GetCurrentMotionType();
			if (BehaviorType == ELxCharacterMotionType::Attack || BehaviorType == ELxCharacterMotionType::RangedAttack
				|| BehaviorType == ELxCharacterMotionType::Defend) MotionType = BehaviorType;
		}
	if (OwnerComponent) OwnerComponent->RequestPlaySkillActionAnimation(ActiveCastId, ActiveSkillId, MotionType);

}

void ULxSkillCastModule::ExecuteAnimationSkillRelease()
{
	if (bHoldingSkillCast && PendingSkillReleaseExecution == ELxPendingSkillReleaseExecution::ManaCharge)
	{
		ReportHeldCastPoseReady();
		return;
	}
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Skill)
	{
		ClearAnimationSkillRelease(false);
		ResetSkillCastState();
		return;
	}

	// 先消费执行点，技能蓝图回调即使重入也不能再次创建实体。
	if (bReleaseExecuted) return;
	bReleaseExecuted = true;
	const FGuid ExecutingCast = ActiveCastId;
	bool bSucceeded = false;
	switch (PendingSkillReleaseExecution)
	{
	case ELxPendingSkillReleaseExecution::Direct:
		bSucceeded = Skill->ExecuteDirectSkillRelease();
		break;
	case ELxPendingSkillReleaseExecution::Charge:
		bSucceeded = Skill->ExecuteChargeSkillRelease();
		break;
	case ELxPendingSkillReleaseExecution::Sustained:
		bSucceeded = Skill->ExecuteSustainedSkillRelease();
		break;
	default:
		break;
	}
	if (bSucceeded)
	{
		LastSuccessfulCast = ExecutingCast;
		LastSuccessfulTime = GetWorld()->GetTimeSeconds();
	}
	else
	{
		// 流程创建失败必须解除动画和持续释放占用，不能等同于已经执行成功。
		CancelCurrentSkillRelease();
	}
}

void ULxSkillCastModule::HandleAnimationEvent(const FLxCharacterAnimationEvent& Event)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CurrentCastingSkill
		|| !Event.bActionChannel || !ActiveCastId.IsValid() || Event.CastId != ActiveCastId
		|| Event.SkillId != ActiveSkillId || PendingSkillReleaseExecution == ELxPendingSkillReleaseExecution::None)
	{
		return;
	}
	const auto* Flow = CurrentCastingSkill->FlowAsset.Get();
	const FName Release = Flow ? Flow->ReleaseNotify : FLxCharacterAnimationEvent::ReleaseName();
	if (Event.NotifyName == Release) ExecuteAnimationSkillRelease();
	else if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName()) CompleteAnimationSkillRelease();
}

void ULxSkillCastModule::CompleteAnimationSkillRelease()
{
	if (bHoldingSkillCast && bHeldPoseReady) return;
	if (!bReleaseExecuted)
	{
		CancelCurrentSkillRelease();
		return;
	}
	const FGuid FinishingCast = ActiveCastId;
	if (auto* Visual = GetOwner()->FindComponentByClass<ULxEquipmentVisualComponent>())
		Visual->CloseWeaponWindow(FinishingCast, true);
	// 最后一次扫掠可能触发死亡或打断，不能清除回调中新建的施法。
	if (FinishingCast != ActiveCastId) return;
	ActiveCastId.Invalidate();
	ULxSkill* Skill = CurrentCastingSkill.Get();
	const ELxPendingSkillReleaseExecution CompletedExecution = PendingSkillReleaseExecution;
	PendingSkillReleaseExecution = ELxPendingSkillReleaseExecution::None;
	if (!Skill)
	{
		ResetSkillCastState();
		return;
	}

	Skill->CompleteSkillReleaseTiming();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	if (CompletedExecution != ELxPendingSkillReleaseExecution::Sustained
		&& !Skill->ShouldHoldReleaseStateUntilExplicitFinish())
	{
		ResetSkillCastState();
	}
}

void ULxSkillCastModule::ClearAnimationSkillRelease(bool bCancelSkillTiming)
{
	if (ActiveCastId.IsValid() && GetOwner())
		if (auto* Visual = GetOwner()->FindComponentByClass<ULxEquipmentVisualComponent>())
			Visual->CloseWeaponWindow(ActiveCastId, false);
	ActiveCastId.Invalidate();
	ActiveSkillId = FGameplayTag();
	bReleaseExecuted = false;

	if (bCancelSkillTiming && CurrentCastingSkill)
	{
		CurrentCastingSkill->CancelSkillReleaseTiming();
	}
	PendingSkillReleaseExecution = ELxPendingSkillReleaseExecution::None;
}

FGameplayTag ULxSkillCastModule::ResolveSkillItemIDTag(const ULxSkill* InSkill) const
{
	ULxSkillItem* SkillItem = InSkill ? Cast<ULxSkillItem>(InSkill->GetOuter()) : nullptr;
	return SkillItem && SkillItem->ItemIsValid() ? SkillItem->ItemIDTag() : FGameplayTag();
}

bool ULxSkillCastModule::ReleaseSkillItemDirectly(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext, InSkillItem);
	return HandleSkillReleaseInput(Skill, Skill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle
		? ELxSkillReleaseInputState::Start : Skill->GetDirectReleaseInputState(), SkillContext);
}

bool ULxSkillCastModule::StartUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext, InSkillItem);
	const bool bHandled = HandleSkillReleaseInput(Skill, ELxSkillReleaseInputState::Start, SkillContext);
	if (bHandled && Skill->CanSkillCharge())
	{
		ChargingSkillItem = InSkillItem;
	}
	else if (bHandled && Skill->IsSustainedReleaseSkill())
	{
		SustainedSkillItem = InSkillItem;
	}
	return bHandled;
}

bool ULxSkillCastModule::EndUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	ULxSkillItem* SkillItemToEnd = InSkillItem
		? InSkillItem
		: (SustainedSkillItem ? SustainedSkillItem.Get() : ChargingSkillItem.Get());
	if (!SkillItemToEnd || !SkillItemToEnd->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = SkillItemToEnd->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	return HandleSkillReleaseInput(Skill, ELxSkillReleaseInputState::End, NormalizeCastContext(InCastContext, SkillItemToEnd));
}

FLxSkillCastContext ULxSkillCastModule::NormalizeCastContext(const FLxSkillCastContext& InCastContext, UObject* SourceObject) const
{
	FLxSkillCastContext Result = InCastContext;
	if (!Result.WorldContextObject)
	{
		Result.WorldContextObject = const_cast<ULxSkillCastModule*>(this);
	}

	if (!Result.CasterActor)
	{
		Result.CasterActor = GetOwner();
	}

	if (!Result.InstigatorController)
	{
		if (const APawn* CasterPawn = Cast<APawn>(Result.CasterActor))
		{
			Result.InstigatorController = CasterPawn->GetController();
		}
		else if (const AActor* CasterActor = Result.CasterActor)
		{
			Result.InstigatorController = CasterActor->GetInstigatorController();
		}
	}

	if (!Result.SourceObject)
	{
		Result.SourceObject = SourceObject ? SourceObject : const_cast<ULxSkillCastModule*>(this);
	}

	if (!Result.bOverrideSpawnTransform && Result.CasterActor)
	{
		if (const ALxBaseCharacter* CasterCharacter = Cast<ALxBaseCharacter>(Result.CasterActor))
		{
			Result.SpawnTransform = CasterCharacter->GetSkillReleaseAnchorTransform();
		}
		else
		{
			Result.SpawnTransform = Result.CasterActor->GetActorTransform();
		}
	}

	if (Result.bHasAimDirection)
	{
		Result.AimDirection = Result.AimDirection.GetSafeNormal();
	}

	return Result;
}
void ULxSkillCastModule::ResetSkillCastState()
{
	ClearAnimationSkillRelease(false);
	CurrentCastingSkill = nullptr;
	ChargingSkill = nullptr;
	ChargingSkillItem = nullptr;
	SustainedSkill = nullptr;
	SustainedSkillItem = nullptr;
	// 先清空引用再广播空闲状态，允许监听者安全提交下一次释放请求。
	SetSkillCastState(ELxSkillCastState::Idle);
}

void ULxSkillCastModule::SetSkillCastState(const ELxSkillCastState InNewState)
{
	if (SkillCastState == InNewState)
	{
		return;
	}

	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterBehaviorControlComponent* BehaviorControlComponent = OwnerCharacter
		? OwnerCharacter->GetCharacterBehaviorControlComponent()
		: nullptr;
	const bool bWasCasting = SkillCastState != ELxSkillCastState::Idle;
	const bool bWillCast = InNewState != ELxSkillCastState::Idle;

	if (BehaviorControlComponent)
	{
		switch (SkillCastState)
		{
		case ELxSkillCastState::DirectReleasing:
			BehaviorControlComponent->RemoveBehaviorState(LxTag_CharacterState_Combat_Casting);
			break;
		case ELxSkillCastState::Charging:
			BehaviorControlComponent->RemoveBehaviorState(LxTag_CharacterState_Combat_Charging);
			break;
		case ELxSkillCastState::SustainedReleasing:
			BehaviorControlComponent->RemoveBehaviorState(LxTag_CharacterState_Combat_Sustaining);
			BehaviorControlComponent->RemoveBehaviorState(LxTag_CharacterState_Combat_Casting);
			break;
		default:
			break;
		}
	}

	SkillCastState = InNewState;
	if (!BehaviorControlComponent)
	{
		BroadcastModuleDataChanged();
		return;
	}

	switch (SkillCastState)
	{
	case ELxSkillCastState::DirectReleasing:
		BehaviorControlComponent->AddBehaviorState(LxTag_CharacterState_Combat_Casting);
		break;
	case ELxSkillCastState::Charging:
		BehaviorControlComponent->AddBehaviorState(LxTag_CharacterState_Combat_Charging);
		break;
	case ELxSkillCastState::SustainedReleasing:
		BehaviorControlComponent->AddBehaviorState(LxTag_CharacterState_Combat_Sustaining);
		BehaviorControlComponent->AddBehaviorState(LxTag_CharacterState_Combat_Casting);
		break;
	default:
		break;
	}

	if (!bWasCasting && bWillCast)
	{
		BehaviorControlComponent->SetDesiredFacingDirection(CurrentCastContext.AimDirection);
		BehaviorControlComponent->AddFacingControlRequest();
	}
	else if (bWasCasting && !bWillCast)
	{
		BehaviorControlComponent->RemoveFacingControlRequest(OwnerCharacter->IsPlayerControlled() ? 0.00f : -1.00f);
	}
	BroadcastModuleDataChanged();
}

void ULxSkillCastModule::BeginSustainedAimTracking(ULxSkill* AimSkill)
{
	ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	if (!PlayerCharacter || !PlayerCharacter->IsLocallyControlled()) return;
	if (!AimSkill) AimSkill = CurrentCastingSkill ? CurrentCastingSkill.Get() : SustainedSkill.Get();
	auto* Aim = PlayerCharacter->GetPlayerAimComponent();
	if (Aim && AimSkill) Aim->SetTrackedAimFlow(AimSkill->FlowAsset);
	if (SustainedAimComponent) return;
	SustainedAimComponent = Aim;
	if (!SustainedAimComponent)
	{
		return;
	}

	if (!SustainedAimComponent->OnAimResultChanged.IsBoundToObject(this))
	{
		SustainedAimComponent->OnAimResultChanged.AddUObject(this, &ULxSkillCastModule::HandleAimResultChanged);
	}
	SustainedAimComponent->AddAimResultUpdateRequest();
	if (bHoldingSkillCast && !PlayerCharacter->HasAuthority() && GetWorld())
	{
		FLxPlayerAimResult AimResult;
		if (SustainedAimComponent->CalculateTrackedAimResult(AimResult)) HandleAimResultChanged(AimResult);
		GetWorld()->GetTimerManager().SetTimer(HeldAimUpdateTimer, this,
			&ULxSkillCastModule::FlushHeldAimUpdate, HeldAimUpdateIntervalSeconds, true);
	}
}

void ULxSkillCastModule::EndSustainedAimTracking()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HeldAimUpdateTimer);
	bHasPendingHeldAim = false;
	PendingHeldAimContext = FLxSkillCastContext();
	LastReceivedHeldAimTime = -1.0;
	if (!SustainedAimComponent)
	{
		return;
	}

	SustainedAimComponent->OnAimResultChanged.RemoveAll(this);
	SustainedAimComponent->SetTrackedAimFlow(nullptr);
	SustainedAimComponent->RemoveAimResultUpdateRequest();
	SustainedAimComponent = nullptr;
}

void ULxSkillCastModule::HandleAimResultChanged(const FLxPlayerAimResult& AimResult)
{
	if ((!bHoldingSkillCast && !SustainedSkill) || AimResult.SkillDirection.ContainsNaN()
		|| AimResult.AimLocation.ContainsNaN() || AimResult.SkillDirection.IsNearlyZero())
	{
		return;
	}

	if (bHoldingSkillCast)
	{
		PendingHeldAimContext.TargetActor = AimResult.TargetActor;
		PendingHeldAimContext.AimLocation = AimResult.AimLocation;
		PendingHeldAimContext.AimDirection = AimResult.SkillDirection.GetSafeNormal();
		bHasPendingHeldAim = true;
		if (GetOwner() && GetOwner()->HasAuthority())
			ApplyHeldAimUpdate(AimResult.TargetActor, AimResult.AimLocation, AimResult.SkillDirection);
		if (ALxBaseCharacter* Character = GetCharacterOwner())
			if (ULxCharacterBehaviorControlComponent* Behavior = Character->GetCharacterBehaviorControlComponent())
				Behavior->SetDesiredFacingDirection(AimResult.CameraRayDirection);
		return;
	}

	CurrentCastContext.TargetActor = AimResult.TargetActor;
	CurrentCastContext.AimLocation = AimResult.AimLocation;
	CurrentCastContext.bHasAimLocation = true;
	CurrentCastContext.AimDirection = AimResult.SkillDirection;
	CurrentCastContext.bHasAimDirection = true;
	CurrentCastContext.SpawnTransform = FTransform(AimResult.SkillDirection.Rotation(), AimResult.ReleaseLocation);
	if (const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner()))
	{
		if (ULxCharacterBehaviorControlComponent* BehaviorControlComponent =
			OwnerCharacter->GetCharacterBehaviorControlComponent())
		{
			BehaviorControlComponent->SetDesiredFacingDirection(AimResult.CameraRayDirection);
		}
	}
	SustainedSkill->TryUpdateSustainedReleaseTransform(CurrentCastContext.SpawnTransform);
}

void ULxSkillCastModule::FlushHeldAimUpdate()
{
	const ALxPlayerCharacter* Character = Cast<ALxPlayerCharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled() || Character->HasAuthority()
		|| !bHoldingSkillCast || !OwnerComponent)
	{
		EndSustainedAimTracking();
		return;
	}
	if (!bHasPendingHeldAim) return;
	OwnerComponent->ServerUpdateHeldSkillAim(HeldSkillId, PendingHeldAimContext.TargetActor,
		PendingHeldAimContext.AimLocation, PendingHeldAimContext.AimDirection);
}

void ULxSkillCastModule::HandleHeldAimInputFromServer(const FGameplayTag InSkillItemIDTag,
	AActor* InTargetActor, const FVector InAimLocation, const FVector InAimDirection)
{
	const ALxBaseCharacter* Character = GetCharacterOwner();
	const ULxCharacterAttributeComponent* Attributes = Character ? Character->GetCharacterAttributeComponent() : nullptr;
	if (!Character || !Character->HasAuthority() || !Cast<APlayerController>(Character->GetController())
		|| !bHoldingSkillCast || !CurrentCastingSkill || HeldSkillId != InSkillItemIDTag
		|| !Attributes || !Attributes->IsCharacterAlive() || !GetWorld()
		|| InAimLocation.ContainsNaN() || InAimDirection.ContainsNaN()
		|| !FMath::IsNearlyEqual(InAimDirection.SizeSquared(), 1.0, 0.02)) return;
	const FVector ReleaseLocation = Character->GetSkillReleaseAnchorTransform().GetLocation();
	if (FVector::DistSquared(ReleaseLocation, InAimLocation) > FMath::Square(MaxHeldAimDistanceMeters * 100.0)) return;
	const double CurrentTime = GetWorld()->GetTimeSeconds();
	if (LastReceivedHeldAimTime >= 0.0 && CurrentTime - LastReceivedHeldAimTime < HeldAimUpdateIntervalSeconds * 0.80) return;
	LastReceivedHeldAimTime = CurrentTime;
	if (InTargetActor && (!IsValid(InTargetActor) || InTargetActor->GetWorld() != GetWorld())) InTargetActor = nullptr;
	ApplyHeldAimUpdate(InTargetActor, InAimLocation, InAimDirection);
}

void ULxSkillCastModule::ApplyHeldAimUpdate(AActor* InTargetActor, const FVector& InAimLocation,
	const FVector& InAimDirection)
{
	ALxBaseCharacter* Character = GetCharacterOwner();
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Character || !Character->HasAuthority() || !bHoldingSkillCast || !Skill) return;
	const FVector ReleaseLocation = Character->GetSkillReleaseAnchorTransform().GetLocation();
	FVector Direction = (InAimLocation - ReleaseLocation).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = InAimDirection.GetSafeNormal();
	if (Direction.IsNearlyZero()) return;
	CurrentCastContext.TargetActor = InTargetActor;
	CurrentCastContext.AimLocation = InAimLocation;
	CurrentCastContext.bHasAimLocation = true;
	CurrentCastContext.AimDirection = Direction;
	CurrentCastContext.bHasAimDirection = true;
	CurrentCastContext.bOverrideSpawnTransform = false;
	CurrentCastContext.SpawnTransform = FTransform(Direction.Rotation(), ReleaseLocation);
	Skill->PrepareSkillForCast(CurrentCastContext);
	if (bHoldingSkillCast && CurrentCastingSkill == Skill)
		Skill->TryUpdateSustainedReleaseTransform(CurrentCastContext.SpawnTransform);
	if (ULxCharacterBehaviorControlComponent* Behavior = Character->GetCharacterBehaviorControlComponent())
		Behavior->SetDesiredFacingDirection(Direction);
}

void ULxSkillCastModule::HandleSkillHitEntriesReady(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& SkillEntryPackages, const TArray<AActor*>& HitTargets)
{
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	ULxCharacterEffectProcessModule* EffectProcessComponent = OwnerCharacter->GetCharacterEffectProcessComponent();
	if (EffectProcessComponent == nullptr)
	{
		return;
	}

	EffectProcessComponent->ProcessSkillHitEffects(SourceSkill, SkillEntryPackages, HitTargets);
}

void ULxSkillCastModule::HandlePersistentSkillHitEntriesReady(ULxSkill* SourceSkill,
	ALxSkillUnitActor* SourceSkillUnit, const TArray<FLxSkillEntryPackage>& SkillEntryPackages,
	const TArray<AActor*>& HitTargets)
{
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetCharacterEffectProcessComponent())
	{
		return;
	}
	OwnerCharacter->GetCharacterEffectProcessComponent()->ProcessSkillHitEffects(SourceSkill,
		SkillEntryPackages, HitTargets, true, SourceSkillUnit);
}

void ULxSkillCastModule::HandleSkillEffectsRemoved(ULxSkill* SourceSkill,
	ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& EffectTargets)
{
	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetCharacterEffectProcessComponent())
	{
		return;
	}
	OwnerCharacter->GetCharacterEffectProcessComponent()->RemovePersistentSkillEffects(SourceSkillUnit, EffectTargets);
}
