#include "LxManagedMovementModules.h"
#include "Animation/AnimMontage.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxNativeMotionInstance.h"
#include "LxMotionCalculationModule.h"
#include "LxMotionStateModule.h"
#include "LxMotionConfigModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxRetargetedCharacterMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"

void ULxManagedAnimationModule::Initialize()
{
	if (bAnimationProcessInitialized || bAnimationProcessInitializing)
	{
		return;
	}

	TGuardValue<bool> InitializationGuard(bAnimationProcessInitializing, true);
	auto* Character = GetCharacterOwner();
	RetargetedMesh = Character ? Character->FindComponentByClass<ULxRetargetedCharacterMesh>() : nullptr;
	RefreshGraph();
	CurrentBehaviorStateTags = Manager()->Behavior->GetActiveBehaviorStateTags();
	bAnimationProcessInitialized = true;
	EnsureAnimationInstanceCached();
}

ULxMotionSet* ULxManagedAnimationModule::GetActiveMotionSet() const
{
	return Manager()->Config->Active();
}

void ULxManagedAnimationModule::RefreshGraph()
{
	const auto* Character = GetCharacterOwner();
	auto* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh) return;
	const auto* Set = GetActiveMotionSet();
	UClass* Desired = Set ? Set->SharedGraph.Get() : nullptr;
	// 仅指定资源表的角色也能完整执行固定流程；撤销时还原角色原动画类。
	if (Set && !Desired) Desired = ULxNativeMotionInstance::StaticClass();
	if (Desired)
	{
		if (Mesh->GetAnimClass() != Desired || !Mesh->GetAnimInstance())
		{
			if (!InstalledClass)
			{
				OriginalClass = Mesh->GetAnimClass();
				OriginalMode = Mesh->GetAnimationMode();
			}
			InstalledClass = Desired;
			Mesh->SetAnimInstanceClass(Desired);
		}
	}
	else RestoreGraph();
	if (bAnimationProcessInitialized) EnsureAnimationInstanceCached();
}

void ULxManagedAnimationModule::RestoreGraph()
{
	if (!InstalledClass) return;
	const auto* Character = GetCharacterOwner();
	auto* Mesh = Character ? Character->GetMesh() : nullptr;
	if (IsValid(Mesh) && Mesh->GetAnimClass() == InstalledClass && Mesh->IsRegistered() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		Mesh->SetAnimInstanceClass(OriginalClass);
		Mesh->SetAnimationMode(static_cast<EAnimationMode::Type>(OriginalMode));
	}
	InstalledClass = nullptr;
	OriginalClass = nullptr;
}

void ULxManagedAnimationModule::Shutdown()
{
	if (AnimInstance) AnimInstance->OnAnimationEvent.RemoveAll(this);
	SetSkillAnimationTickRequired(false);
	if (AnimInstance && ActionPlan.StateId.IsValid()) AnimInstance->ApplyPlayback({}, true, false);
	AnimInstance = nullptr;
	RetargetedMesh = nullptr;
	CurrentBehaviorStateTags.Reset();
	BasePlan = {};
	PosturePlan = {};
	ActionPlan = {};
	CurrentBaseAnimationSignal = {};
	CurrentActionAnimationSignal = {};
	bAnimationProcessInitialized = false;
	RestoreGraph();
}

void ULxManagedAnimationModule::ReceiveBaseMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	if (!bAnimationProcessInitialized)
	{
		Initialize();
	}

	BasePlan = BuildPlan(InMotionSignal, false);
	CurrentBaseAnimationSignal = BasePlan.Signal;
	if (!EnsureAnimationInstanceCached() && AnimInstance)
	{
		AnimInstance->ApplyPlayback(BasePlan, false, false);
	}
}

void ULxManagedAnimationModule::ReceiveActionMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	if (!bAnimationProcessInitialized)
	{
		Initialize();
	}

	ActionPlan = BuildPlan(InMotionSignal, true);
	CurrentActionAnimationSignal = ActionPlan.Signal;
	CurrentActionAnimationSignal.SkillId = InMotionSignal.SkillId;
	// 蓝图只负责转换表现参数，不能丢失权威端的释放身份。
	CurrentActionAnimationSignal.CastId = InMotionSignal.CastId;
	SetSkillAnimationTickRequired(InMotionSignal.CastId.IsValid());
	if (!EnsureAnimationInstanceCached() && AnimInstance)
	{
		AnimInstance->ApplyPlayback(ActionPlan, true, true);
	}
}

void ULxManagedAnimationModule::SetSkillActionPoseHeld(const bool bHeld)
{
	// 仅有效施法动作可以保持；不经 Apply 入口，避免请求编号递增导致抬手重播。
	CurrentActionAnimationSignal.bHoldPose = bHeld && CurrentActionAnimationSignal.CastId.IsValid();
	ActionPlan.Signal.bHoldPose = CurrentActionAnimationSignal.bHoldPose;
	const auto* State = Manager()->States->Current(true);
	if (State && ActionPlan.Style.RateMode != ELxMotionRateMode::Progress)
		ActionPlan.Position = bHeld ? State->Position : -1.00f;
	if (!EnsureAnimationInstanceCached() && AnimInstance)
	{
		AnimInstance->ApplyPlayback(ActionPlan, true, false);
	}
}

void ULxManagedAnimationModule::ReceiveBehaviorStateChanged(const FGameplayTag InBehaviorStateTag,
	const bool bInActive)
{
	if (!InBehaviorStateTag.IsValid())
	{
		return;
	}
	if (bInActive)
	{
		CurrentBehaviorStateTags.AddTag(InBehaviorStateTag);
	}
	else
	{
		CurrentBehaviorStateTags.RemoveTag(InBehaviorStateTag);
	}
	Manager()->OnDataChange.Broadcast();
}

FLxCharacterAnimationSignal ULxManagedAnimationModule::ConvertMotionSignalToAnimationSignal_Implementation(const FLxCharacterMotionSignal& InMotionSignal) const
{
	const auto Channel = LxMotionRules::Channel(InMotionSignal.MotionType);
	return Manager()->Calculation->Build(InMotionSignal, Channel != ELxMotionChannel::Base).Signal;
}

FLxMotionPlayback ULxManagedAnimationModule::BuildPlan(const FLxCharacterMotionSignal& Signal, bool bAction) const
{
	auto Plan = Manager()->Calculation->Build(Signal, bAction);
	// 已有项目蓝图可继续覆写转换。施法的编号、技能和权威倍率始终由业务层提供。
	if (GetClass() != StaticClass())
	{
		const auto Custom = ConvertMotionSignalToAnimationSignal(Signal);
		Plan.Signal.bLoop = Custom.bLoop;
		if (!Signal.bResolvedRate && FMath::IsFinite(Custom.PlayRate) && Custom.PlayRate > 0.00f)
		{
			Plan.EffectiveRate *= Custom.PlayRate / Plan.Signal.PlayRate;
			Plan.Signal.PlayRate = Custom.PlayRate;
			Plan.Duration = Plan.Length / Plan.EffectiveRate;
		}
		if (Custom.AnimationType != Plan.Signal.AnimationType)
		{
			Plan.Signal.AnimationType = Custom.AnimationType;
			const auto Choice = Manager()->Config->Resolve(Custom.AnimationType, Signal.SkillId);
			Plan.Asset = Choice.Asset;
			Plan.bBlocked = Choice.bBlocked;
			Plan.bExplicit = Choice.bExplicit;
			Plan.bFromGraph = Choice.bFromGraph;
		}
	}
	return Plan;
}

void ULxManagedAnimationModule::RefreshPlan(bool bAction)
{
	if (!bAnimationProcessInitialized) return;
	const auto* State = Manager()->States->Current(bAction);
	if (!State) return;
	auto& Plan = bAction ? ActionPlan : BasePlan;
	if (bAction && Manager()->ManagedMotionId.IsValid() && Manager()->ManagedMotionId == Plan.StateId)
	{
		// 受击中开始移动只切换骨骼覆盖范围，不改变技能片段、倍率或进度。
		const auto Layer = Manager()->Config->Resolve(State->Signal.MotionType, State->Signal.SkillId).Style;
		Plan.Style.Layer = Layer.Layer;
		Plan.Style.BranchBone = Layer.BranchBone;
	}
	else Plan = BuildPlan(State->Signal, bAction);
	(bAction ? CurrentActionAnimationSignal : CurrentBaseAnimationSignal) = Plan.Signal;
	if (bAction) Manager()->Events->Observe(Plan);
	if (!EnsureAnimationInstanceCached() && AnimInstance) AnimInstance->ApplyPlayback(Plan, bAction, false);
}

float ULxManagedAnimationModule::OutfitRate(float SpeedMeters) const
{
	return ULxMotionCalculationModule::StrideRate(SpeedMeters, 1.30f, 0.65f, 2.20f);
}

bool ULxManagedAnimationModule::EnsureAnimationInstanceCached()
{
	const ACharacter* OwnerCharacter = GetCharacterOwner();
	ULxAnimInstanceBase* NewInstance = OwnerCharacter && OwnerCharacter->GetMesh()
		? Cast<ULxAnimInstanceBase>(OwnerCharacter->GetMesh()->GetAnimInstance()) : nullptr;
	if (AnimInstance != NewInstance)
	{
		if (AnimInstance) AnimInstance->OnAnimationEvent.RemoveAll(this);
		AnimInstance = NewInstance;
		if (AnimInstance)
		{
			AnimInstance->OnAnimationEvent.AddUObject(this, &ULxManagedAnimationModule::HandleAnimationEvent);
			AnimInstance->PosturePlayback = PosturePlan;
			AnimInstance->ApplyPlayback(BasePlan, false, false);
			AnimInstance->ApplyPlayback(ActionPlan, true, true);
			return true;
		}
	}
	return false;
}

void ULxManagedAnimationModule::HandleAnimationEvent(const FLxCharacterAnimationEvent& Event)
{
	Manager()->ForwardNotify(Event);
}

void ULxManagedAnimationModule::SetSkillAnimationTickRequired(bool bRequired)
{
	const ACharacter* Character = GetCharacterOwner();
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !Character->HasAuthority() || bRequired == bSkillAnimationTickRequired) return;
	if (bRequired)
	{
		SavedVisibilityTickOption = static_cast<uint8>(Mesh->VisibilityBasedAnimTickOption);
		bSavedUpdateRateOptimizations = Mesh->bEnableUpdateRateOptimizations;
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Mesh->bEnableUpdateRateOptimizations = false;
	}
	else
	{
		Mesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(SavedVisibilityTickOption);
		Mesh->bEnableUpdateRateOptimizations = bSavedUpdateRateOptimizations;
	}
	bSkillAnimationTickRequired = bRequired;
}

void ULxManagedAnimationModule::RefreshPosturePlan()
{
	if (!bAnimationProcessInitialized) return;
	PosturePlan = {};
	if (!ActionPlan.Style.bDisablePoseCorrections && !BasePlan.Style.bDisablePoseCorrections)
	{
		TArray<FLxMotionState> Active;
		Manager()->States->Snapshot(Active, false);
		int32 Priority = MIN_int32;
		for (const auto& State : Active)
		{
			if (State.Channel != ELxMotionChannel::Posture || Priority >= State.Priority) continue;
			auto Plan = Manager()->Calculation->Build(State.Signal, true, &State);
			if (!Plan.Asset || Plan.Asset->IsA<UAnimMontage>() || Plan.bBlocked) continue;
			Plan.Signal.CastId = {};
			Plan.StateId = State.Id;
			Plan.Style.bReceiveNotifies = false;
			Plan.bApplyRootMotion = false;
			PosturePlan = MoveTemp(Plan);
			Priority = State.Priority;
		}
	}
	if (AnimInstance) AnimInstance->PosturePlayback = PosturePlan;
}
