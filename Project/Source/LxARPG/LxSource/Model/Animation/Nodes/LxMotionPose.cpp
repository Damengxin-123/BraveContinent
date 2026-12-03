#include "LxActionNotifyScope.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

namespace
{
	/** 优先使用本机准星，施法使用本次释放上下文，远端瞄准使用角色视角。 */
	float ResolveAimPitch(const ALxBaseCharacter& Character)
	{
		if (const auto* Player = Cast<ALxPlayerCharacter>(&Character))
		{
			const auto* Aim = Player->GetPlayerAimComponent();
			if (Player->IsLocallyControlled() && Aim && Aim->IsAiming())
				return Aim->GetCurrentAimResult().SkillDirection.Rotation().Pitch;
		}
		const auto* CastModule = Character.GetSkillCastComponent();
		if (CastModule && CastModule->GetCurrentCastingSkill())
		{
			const auto Context = CastModule->GetCurrentCastContext();
			if (Context.bHasAimDirection) return Context.AimDirection.Rotation().Pitch;
		}
		const auto* Process = Character.GetCharacterAnimationProcessComponent();
		const auto Motion = Process ? Process->GetCurrentActionAnimationSignal().AnimationType : ELxCharacterMotionType::None;
		const auto* Behavior = Character.GetCharacterBehaviorControlComponent();
		const bool bAimPose = Motion == ELxCharacterMotionType::Attack || Motion == ELxCharacterMotionType::RangedAttack
			|| (Behavior && Behavior->HasBehaviorState(LxTag_CharacterState_Combat_Aiming));
		return bAimPose ? FRotator::NormalizeAxis(Character.GetBaseAimRotation().Pitch) : 0.0f;
	}

	/** 在网格空间旋转指定骨骼，子骨骼自动继承，保持双手和武器相对位置。 */
	void RotateBone(FCompactPose& Pose, FCompactPoseBoneIndex Index, const FVector& Axis, float Degrees)
	{
		if (!Index.IsValid() || FMath::IsNearlyZero(Degrees)) return;
		FQuat ParentRotation = FQuat::Identity;
		for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
			ParentRotation = Pose[Parent].GetRotation() * ParentRotation;
		const FQuat Delta(ParentRotation.UnrotateVector(Axis), FMath::DegreesToRadians(Degrees));
		Pose[Index].SetRotation((Delta * Pose[Index].GetRotation()).GetNormalized());
	}
}

void FLxActionAnimInstanceProxy::UpdateMotionPose(UAnimInstance* Instance, float DeltaSeconds)
{
	auto* Owner = Cast<ALxBaseCharacter>(Instance->GetOwningActor());
	const auto* Process = Owner ? Owner->GetCharacterAnimationProcessComponent() : nullptr;
	const auto* Set = Process && Instance == Owner->GetMesh()->GetAnimInstance() ? Process->GetActiveMotionSet() : nullptr;
	const float Yaw = Owner ? Owner->GetActorRotation().Yaw : 0.0f;
	const bool bReset = Set != MotionSet || DeltaSeconds > 0.50f;
	const float DeltaYaw = bReset ? 0.0f : FMath::FindDeltaAngleDegrees(PreviousYaw, Yaw);
	PreviousYaw = Yaw;
	MotionSet = Set;
	if (bReset || !Set || Owner->GetCurrentState() == ELxCharacterState::Dead
		|| Set->BodyActions.FindRef(Process->GetCurrentActionAnimationSignal().AnimationType))
	{
		PendingYaw = AimPitch = TurnTime = 0.0f;
		Turn = nullptr;
		return;
	}
	MeshRight = Owner->GetMesh()->GetComponentQuat().UnrotateVector(Owner->GetActorRightVector());
	AimPitch = FMath::FInterpTo(AimPitch, FMath::Clamp(ResolveAimPitch(*Owner), -55.0f, 65.0f), DeltaSeconds, 14.0f);
	if (!Owner->GetCharacterMovement()->IsMovingOnGround() || Owner->GetVelocity().SizeSquared2D() > FMath::Square(12.0f))
	{
		Turn = nullptr;
		PendingYaw = 0.0f;
		return;
	}

	PendingYaw = FMath::Clamp(PendingYaw + DeltaYaw, -180.0f, 180.0f);
	if (Turn)
	{
		TurnTime += DeltaSeconds;
		const float Advance = FMath::Min3(FMath::Max(PendingYaw * StepSign, 0.0f), StepDegreesLeft, DeltaSeconds * 240.0f);
		PendingYaw -= Advance * StepSign;
		StepDegreesLeft -= Advance;
		if (TurnTime >= Turn->GetPlayLength()) Turn = nullptr;
	}
	if (!Turn && FMath::Abs(PendingYaw) >= 28.0f)
	{
		StepDegreesLeft = 90.0f;
		StepSign = FMath::Sign(PendingYaw);
		Turn = PendingYaw < 0.0f ? Set->LeftTurn.Get() : Set->RightTurn.Get();
		if (Turn && Turn->GetSkeleton() != Set->Skeleton) Turn = nullptr;
		TurnTime = 0.0f;
	}
	if (!Turn && FMath::Abs(DeltaYaw) < 0.1f)
		PendingYaw = FMath::FInterpTo(PendingYaw, 0.0f, DeltaSeconds, 5.0f);
}

bool FLxActionAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	if (!MotionSet || InRootNode != GetRootNode() || !InRootNode ||
		(!Turn && FMath::IsNearlyZero(AimPitch, 0.05f) && FMath::IsNearlyZero(PendingYaw, 0.1f))) return false;

	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	const auto& Bones = Output.Pose.GetBoneContainer();
	/** 按当前 LOD 将骨骼名转换为紧凑姿势索引。 */
	auto IndexOf = [&Bones](FName Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	const auto Pelvis = IndexOf(MotionSet->PelvisBone);
	const auto Spine = MotionSet->SpineBones.IsEmpty() ? FCompactPoseBoneIndex(INDEX_NONE) : IndexOf(MotionSet->SpineBones[0]);
	if (Turn && Pelvis.IsValid() && Spine.IsValid())
	{
		FPoseContext Step(Output);
		Step.ResetToRefPose();
		FAnimationPoseData PoseData(Step);
		Turn->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(TurnTime), false));
		const float Weight = FMath::Clamp(FMath::Min(TurnTime / 0.08f, (Turn->GetPlayLength() - TurnTime) / 0.16f), 0.0f, 1.0f);
		for (const auto Index : Output.Pose.ForEachBoneIndex())
		{
			if (Index == Pelvis || (Bones.BoneIsChildOf(Index, Pelvis) && Index != Spine && !Bones.BoneIsChildOf(Index, Spine)))
				Output.Pose[Index].BlendWith(Step.Pose[Index], Weight);
		}
	}
	RotateBone(Output.Pose, Pelvis, FVector::UpVector, FMath::Clamp(-PendingYaw, -70.0f, 70.0f));
	if (!MotionSet->SpineBones.IsEmpty())
		for (FName Bone : MotionSet->SpineBones)
			RotateBone(Output.Pose, IndexOf(Bone), -MeshRight, AimPitch / MotionSet->SpineBones.Num());
	return true;
}
