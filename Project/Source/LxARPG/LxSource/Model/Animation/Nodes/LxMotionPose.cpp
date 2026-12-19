#include "LxActionNotifyScope.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "AnimationRuntime.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedAppearanceModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxAnimNode_ActionPlayer.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

namespace
{
	/** 优先使用本机准星，施法使用本次释放上下文，远端瞄准使用角色视角。 */
	FRotator ResolvePoseAim(const ALxBaseCharacter& Character, const ULxCharacterDataTransactionComponent& Transaction)
	{
		if (Character.IsA<ALxPlayerCharacter>() && Character.IsLocallyControlled() && Transaction.IsAiming())
			return Transaction.GetCurrentAimResult().SkillDirection.Rotation();
		if (!Transaction.IsSkillCastIdle())
		{
			const auto Context = Transaction.GetCurrentCastContext();
			if (Context.bHasAimDirection) return Context.AimDirection.Rotation();
		}
		const auto Motion = Transaction.GetCurrentActionAnimationSignal().AnimationType;
		const bool bAimPose = Motion == ELxCharacterMotionType::Attack || Motion == ELxCharacterMotionType::RangedAttack
			|| Transaction.HasBehaviorState(LxTag_CharacterState_Combat_Aiming);
		return bAimPose ? Character.GetBaseAimRotation().GetNormalized() : FRotator(0, Character.GetActorRotation().Yaw, 0);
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
	const auto* Transaction = Owner ? Owner->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	const auto* Set = Transaction && Instance == Owner->GetMesh()->GetAnimInstance() ? Transaction->GetActiveMotionSet() : nullptr;
	const float Yaw = Owner ? Owner->GetActorRotation().Yaw : 0.0f;
	const bool bReset = Set != MotionSet || DeltaSeconds > 0.50f;
	const float DeltaYaw = bReset ? 0.0f : FMath::FindDeltaAngleDegrees(PreviousYaw, Yaw);
	PreviousYaw = Yaw;
	MotionSet = Set;
	if (Set && bReset)
	{
		SpineBones = Set->SpineBones;
		PelvisName = Set->PelvisBone;
	}
	const auto* Anim = Cast<ULxAnimInstanceBase>(Instance);
	const bool bSkip = Anim && (Anim->ActionPlayback.Style.bDisablePoseCorrections || Anim->BasePlayback.Style.bDisablePoseCorrections);
	// 主姿态和混合空间共用本帧瞄准结果，只在游戏线程采样一次。
	FRotator Aim = FRotator::ZeroRotator;
	if (!bSkip && (Set || (Anim && Anim->PosturePlayback.Asset)))
	{
		if (Owner && Transaction) Aim = ResolvePoseAim(*Owner, *Transaction);
		else if (const auto* Pawn = Cast<ACharacter>(Instance->GetOwningActor())) Aim = Pawn->GetBaseAimRotation();
	}
	UpdateOverlay(Instance, DeltaSeconds, Aim);
	bHuman = false;
	if (bReset || bSkip || !Set || Owner->GetCurrentState() == ELxCharacterState::Dead
		|| Set->BodyActions.FindRef(Transaction->GetCurrentActionAnimationSignal().AnimationType))
	{
		LastGrip[0].Reset();
		LastGrip[1].Reset();
		Carry = Point = Block = AimYaw = PendingYaw = AimPitch = TurnTime = 0.0f;
		Turn = nullptr;
		return;
	}
	MeshRight = Owner->GetMesh()->GetComponentQuat().UnrotateVector(Owner->GetActorRightVector());
	AimPitch = FMath::FInterpTo(AimPitch, Overlay ? 0.0 : FMath::Clamp(Aim.Pitch, -55.0, 65.0), DeltaSeconds, 14.0f);
	bHuman = Owner->ActorHasTag(TEXT("人类冒险者动作"));
	if (bHuman)
	{
		bFemale = Owner->GetCharacterGender() == ELxCharacterGender::Female;
		BasePose = Transaction->GetCurrentBaseAnimationSignal().AnimationType;
		ActionPose = Transaction->GetCurrentActionAnimationSignal().AnimationType;
			const auto* Def = Transaction->GetGripDefinition();
			const bool Combat = Transaction->IsCombatStanceActive();
		const bool Armed = Combat && Def && (Def->Use == ELxEquipmentUse::Staff || Def->Use == ELxEquipmentUse::Melee)
			&& !Transaction->HasBow() && !Transaction->HasRepeatingCrossbow();
		Carry = FMath::FInterpConstantTo(Carry, Armed ? 1.f : 0.f, DeltaSeconds, 7.f);
		bShieldMounted = Combat && Transaction->HasShield();
		PoseDelta = DeltaSeconds;
		const bool Raised = (Transaction->IsHoldingShield() || (ActionPose == ELxCharacterMotionType::Defend
			&& Transaction->GetCurrentActionAnimationSignal().SkillId.GetTagName() != TEXT("物品.技能.收盾")));
		Block = FMath::FInterpConstantTo(Block, Raised ? 1.f : 0.f, DeltaSeconds, 4.f);
		if (!Armed) LastGrip[0].Reset();
		if (Armed)
		{
			bStaff = Def->Use == ELxEquipmentUse::Staff;
			const auto* Weapon = Transaction->GetMainWeapon();
			bLongGrip = Weapon && Weapon->IsTwoHandedWeapon();
			const FTransform Mount = Transaction->HumanGrip(*Def);
			GripAxis = Mount.GetRotation().GetAxisZ();
			// 将掌心投影到握柄中心线，兼容以底端或几何中心为原点的模型。
			const FVector Offset = Mount.GetTranslation() * 0.01;
			Palm = Offset + GripAxis * FVector::DotProduct(FVector(-0.07, 0.02, 0.00) - Offset, GripAxis);
		}
		const bool Aiming = Armed && bStaff && Transaction->HasBehaviorState(LxTag_CharacterState_Combat_Aiming);
		Point = FMath::FInterpConstantTo(Point, Aiming ? 1.f : 0.f, DeltaSeconds, 8.f);
		AimYaw = FMath::FindDeltaAngleDegrees(static_cast<double>(Yaw), Aim.Yaw);
	}
	if (!Owner->GetCharacterMovement()->IsMovingOnGround() || Owner->GetVelocity().SizeSquared2D() > FMath::Square(12.0f))
	{
		Turn = nullptr;
		PendingYaw = 0.0f;
		return;
	}

	PendingYaw = FMath::Clamp(PendingYaw + DeltaYaw, -180.0f, 180.0f);
	if (Turn)
	{
		TurnTime += DeltaSeconds * (bHuman ? (bFemale ? 1.24f : 1.10f) : 1.f);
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
	if (InRootNode != GetRootNode() || !InRootNode ||
		(!Overlay && !bHuman && !Turn && FMath::IsNearlyZero(AimPitch, 0.05f) && FMath::IsNearlyZero(PendingYaw, 0.1f))) return false;

	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	const auto& Bones = Output.Pose.GetBoneContainer();
	/** 按当前 LOD 将骨骼名转换为紧凑姿势索引。 */
	auto IndexOf = [&Bones](FName Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	};
	const auto Pelvis = IndexOf(PelvisName);
	const auto Spine = SpineBones.IsEmpty() ? FCompactPoseBoneIndex(INDEX_NONE) : IndexOf(SpineBones[0]);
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
	if (!SpineBones.IsEmpty())
		for (FName Bone : SpineBones)
			RotateBone(Output.Pose, IndexOf(Bone), -MeshRight, AimPitch / SpineBones.Num());
	if (bHuman) ApplyHumanPose(Output);
	if (Overlay) ApplyOverlay(Output);
	return true;
}

// 以原序列的足底接触和事件为基准，所有修正发生在最终网格空间。
void FLxActionAnimInstanceProxy::ApplyHumanPose(FPoseContext& Output)
{
	using EMotion = ELxCharacterMotionType;
	auto& Pose = Output.Pose;
	const auto& Bones = Pose.GetBoneContainer();
	/** 低细节层裁掉的骨骼直接跳过。 */
	auto Bone = [&Bones](FName Name)
	{
		const int32 I = Bones.GetPoseBoneIndexForBoneName(Name);
		return I == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
	};
	const FVector Up = FVector::UpVector;
	const FVector Right = MeshRight;
	const FVector Forward = Right ^ Up;
	float Phase = 0.f;
	float ActionTime = 0.f;
	bool bReturn = false;
	for (const auto* Player : UpdatedPlayers)
	{
		if (!Player || !Player->IsMatched()) continue;
		if (!Player->bAttackChannel && Player->MotionType == BasePose) Phase = Player->PosePhase();
		if (Player->bAttackChannel && Player->MotionType == ActionPose)
		{
			ActionTime = Player->PosePhase();
			bReturn = Player->IsReturnCut();
		}
	}
	const auto Chest = Bone(TEXT("spine_03"));
	const auto Hip = Bone(TEXT("pelvis"));
	if (!Chest.IsValid() || !Hip.IsValid()) return;
	const bool Running = BasePose == EMotion::MediumMove || BasePose == EMotion::Run;
	const bool Moving = BasePose == EMotion::Move || Running;
	const bool Jumping = BasePose == EMotion::JumpStart || BasePose == EMotion::Airborne || BasePose == EMotion::JumpEnd;
	const float Side = bFemale ? 1.f : -1.f;
	const auto ArmR = Bone(TEXT("upperarm_r"));
	const auto ArmL = Bone(TEXT("upperarm_l"));
	if (!ArmR.IsValid() || !ArmL.IsValid()) return;
	if (Moving)
	{
		// 直接从两脚前后差取相位，侧移和倒退不反转手脚配合。
		const auto FootL = Bone(TEXT("foot_l"));
		const auto FootR = Bone(TEXT("foot_r"));
		if (FootL.IsValid() && FootR.IsValid())
		{
			FCSPose<FCompactPose> Feet;
			Feet.InitPose(Pose);
			const FVector Step = Feet.GetComponentSpaceTransform(FootL).GetLocation() - Feet.GetComponentSpaceTransform(FootR).GetLocation();
			const float Swing = FMath::Clamp((Step | Forward) / (Running ? 85.0 : 60.0), -1.0, 1.0);
			RotateBone(Pose, Chest, Up, Swing * (bFemale ? -3.f : -6.f));
			RotateBone(Pose, Chest, Forward, Swing * (bFemale ? 2.5f : 1.5f));
			RotateBone(Pose, Chest, Right, Running ? (bFemale ? 5.f : 8.f) : (bFemale ? 1.f : 3.f));
			RotateBone(Pose, ArmR, Right, Swing * (Running ? 9.f : 5.f));
			RotateBone(Pose, ArmL, Right, -Swing * (Running ? 9.f : 5.f));
			RotateBone(Pose, ArmR, Forward, Side * 3.f);
			RotateBone(Pose, ArmL, Forward, -Side * 3.f);
		}
	}
	else if (Jumping)
	{
		const float Lift = BasePose == EMotion::Airborne ? 1.f :
			FMath::SmoothStep(0.f, 1.f, BasePose == EMotion::JumpStart ? Phase : 1.f - Phase);
		const float Compress = BasePose == EMotion::Airborne ? 0.f : FMath::Sin(PI * Phase);
		RotateBone(Pose, Chest, Right, Compress * (bFemale ? 9.f : 13.f) - 3.f * Lift);
		RotateBone(Pose, Bone(TEXT("thigh_r")), Right, Lift * (bFemale ? -19.f : -13.f));
		RotateBone(Pose, Bone(TEXT("calf_r")), Right, Lift * 16.f);
		RotateBone(Pose, Bone(TEXT("calf_l")), Right, Lift * (bFemale ? 22.f : 14.f));
		RotateBone(Pose, ArmR, Right, Lift * 16.f);
		RotateBone(Pose, ArmL, Right, -Lift * 19.f);
	}
	else if (Turn)
	{
		const float Beat = FMath::Sin(PI * TurnTime / FMath::Max(Turn->GetPlayLength(), 0.01f));
		RotateBone(Pose, Chest, Up, StepSign * Beat * (bFemale ? 14.f : 10.f));
		RotateBone(Pose, Chest, Forward, StepSign * Beat * (bFemale ? 3.f : 5.f));
	}
	if (!bLongGrip || Carry <= 0.f) LastGrip[1].Reset();
	if (bShieldMounted)
	{
		const auto ShieldHand = Bone(TEXT("hand_l"));
		if (ShieldHand.IsValid())
			Pose[ShieldHand].SetRotation((Pose[ShieldHand].GetRotation() * ULxManagedAppearanceModule::ShieldWristCorrection()).GetNormalized());
	}
	if (Carry <= 0.f && Block <= 0.f) return;

	const bool Slash = !bStaff && ActionPose == EMotion::Attack;
	const bool Casting = bStaff && (ActionPose == EMotion::Skill || ActionPose == EMotion::RangedAttack || ActionPose == EMotion::Attack);
	const float Wind = Slash ? FMath::SmoothStep(0.f, 0.27f, ActionTime) : 0.f;
	const float Cut = Slash ? FMath::SmoothStep(0.27f, 0.63f, ActionTime) : 0.f;
	const float Recover = FMath::SmoothStep(0.65f, 1.f, ActionTime);
	const float Arc = (Wind - 2.f * Cut) * (1.f - Recover) * (bReturn ? -1.f : 1.f);
	const float Cast = Casting ? FMath::SmoothStep(0.08f, 0.43f, ActionTime) * (1.f - FMath::SmoothStep(0.75f, 1.f, ActionTime)) : 0.f;
	const float Reach = FMath::Max(Cast, Point);
	// 原挥击有大幅转体，按实际肩线回正胸椎，避免手臂反折到背后。
	if (Slash && bLongGrip)
		RotateBone(Pose, Chest, Up, Arc * (bFemale ? 12.f : 16.f));
	else if (Slash || Block > 0.f)
	{
		FCSPose<FCompactPose> Before;
		Before.InitPose(Pose);
		const FVector Line = Before.GetComponentSpaceTransform(ArmR).GetLocation() - Before.GetComponentSpaceTransform(ArmL).GetLocation();
		const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(-(Line | Forward), Line | Right));
		const float Strength = Slash ? FMath::SmoothStep(0.f, 0.15f, ActionTime) * (1.f - Recover) : Block;
		const float Correction = FMath::FindDeltaAngleDegrees(Yaw, Arc * (bFemale ? 22.f : 26.f) - 14.f * Block);
		for (const FName Spine : SpineBones)
			RotateBone(Pose, Bone(Spine), Up, Correction * Strength * 0.85f / SpineBones.Num());
	}
	RotateBone(Pose, Chest, Right, Block * (bFemale ? 6.f : 9.f));
	FCSPose<FCompactPose> CS;
	CS.InitPose(Pose);
	const FVector ShoulderR = CS.GetComponentSpaceTransform(ArmR).GetLocation();
	const FVector ShoulderL = CS.GetComponentSpaceTransform(ArmL).GetLocation();
	const FVector Center = (ShoulderR + ShoulderL) * 0.5;
	const FVector Aim = FQuat(Up, FMath::DegreesToRadians(AimYaw)).RotateVector(
		FQuat(-Right, FMath::DegreesToRadians(AimPitch)).RotateVector(Forward));
	const double Width = bLongGrip ? 0.04 : (bFemale ? 0.17 : 0.21);
	FVector Axis = (Up * 0.85 + Forward * 0.53 + Right * 0.08).GetSafeNormal();
	FVector Grip = Forward * 0.32 + Right * Width - Up * (bFemale ? 0.12 : 0.15);
	if (Block > 0.f && !bLongGrip)
	{
		// 收剑护右侧，留出盾沿和剑格之间的空间。
		Grip = FMath::Lerp(Grip, Forward * 0.21 + Right * 0.27 - Up * 0.09, Block);
		Axis = FMath::Lerp(Axis, Up + Right * 0.34 - Forward * 0.18, Block).GetSafeNormal();
	}
	if (Slash)
	{
		const double Loaded = Wind * (1.f - Recover);
		const double Through = FMath::Sin(PI * Cut);
		Grip += Right * (Arc * (bLongGrip ? 0.10 : 0.18)) + Up * (0.22 * Loaded - 0.27 * Cut * (1.f - Recover))
			+ Forward * (0.02 * Through - 0.08 * FMath::Abs(Arc));
		Axis = (Axis * (1.0 - Loaded) + Right * (0.82 * Arc) + Forward * (Loaded * 0.26 + Through)
			+ Up * (Loaded * (0.92 - 1.48 * Cut))).GetSafeNormal();
	}
	else if (bStaff)
	{
		Grip = FMath::Lerp(Grip, Forward * 0.18 + Right * (bLongGrip ? 0.08 : 0.13)
			- Up * (bFemale ? 0.04 : 0.06) + Aim * (bLongGrip ? 0.20 : 0.12), Reach);
		Axis = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Axis, Aim), Reach).RotateVector(Axis);
	}

	/** 两段臂解算。掌心沿杆轴对齐，前臂承担旋前旋后，手腕只补足屈伸。 */
	auto Solve = [&](bool Left, FVector Contact, float Weight, bool Shield)
	{
		const auto Upper = Left ? ArmL : ArmR;
		const auto Lower = Bone(Left ? TEXT("lowerarm_l") : TEXT("lowerarm_r"));
		const auto Hand = Bone(Left ? TEXT("hand_l") : TEXT("hand_r"));
		if (!Lower.IsValid() || !Hand.IsValid() || Weight <= 0.f) return;
		const FVector Shoulder = Left ? ShoulderL : ShoulderR;
		const double A = Pose[Lower].GetTranslation().Size();
		const double B = Pose[Hand].GetTranslation().Size();
		if (FMath::Min(A, B) < 1.0) return;
		const double Sign = Left ? 1.0 : -1.0;
		const FVector Pole = -Up - Right * (Sign * (bFemale ? 0.52 : 0.78)) - Forward * 0.30;
		const FVector LocalAxis = Left ? -GripAxis : GripAxis;
		const FVector LocalPalm = Left ? -Palm : Palm;
		const FQuat Basis = FRotationMatrix::MakeFromZX(LocalAxis, FVector::ForwardVector * Sign).ToQuat();
		const FQuat Rest = Bones.GetRefPoseTransform(Hand).GetRotation();
		FVector Elbow = Shoulder, Forearm = Forward;
		FQuat HandQ = FQuat::Identity;
		double Best = TNumericLimits<double>::Max();
		auto& Previous = LastGrip[Left ? 1 : 0];
		// 先定腕心再求肘点。将上一帧掌面平行传输到新轴，仅允许绕杆小幅旋转。
		const FVector Preferred = FVector::VectorPlaneProject(Forward - Right * Sign + Up * 0.45, Axis);
		FQuat Start = FRotationMatrix::MakeFromZX(Axis, Preferred).ToQuat() * Basis.Inverse();
		if (Previous.IsSet())
		{
			const FQuat Last = Previous.GetValue();
			Start = FQuat::FindBetweenNormals(Last.RotateVector(LocalAxis), Axis) * Last;
		}
		const int Steps = Shield ? 0 : (Previous.IsSet() ? 4 : 16);
		const double Span = Previous.IsSet() ? FMath::Min(0.50, 9.0 * PoseDelta) : PI;
		for (int I = -Steps; I <= Steps; ++I)
		{
			const FQuat Candidate = Shield ? ULxManagedAppearanceModule::GuardHand() : FQuat(Axis, Span * I / Steps) * Start;
			const FVector Wrist = Shield ? Contact : Contact - Candidate.RotateVector(LocalPalm * 100.0);
			const FVector Delta = Wrist - Shoulder;
			const FVector Dir = Delta.GetSafeNormal();
			const double Distance = FMath::Clamp(Delta.Size(), FMath::Abs(A-B)+0.5, A+B-0.5);
			if (Dir.IsNearlyZero()) continue;
			const double Along = (A*A - B*B + Distance*Distance) / (2.0*Distance);
			const double Height = FMath::Sqrt(FMath::Max(0.0, A*A - Along*Along));
			const FVector Straight = (Candidate * Rest.Inverse()).GetAxisX() * Sign;
			const FVector Bend = FVector::VectorPlaneProject(Pole * 0.24 - Straight, Dir).GetSafeNormal();
			if (Bend.IsNearlyZero()) continue;
			const FVector Joint = Shoulder + Dir * Along + Bend * Height;
			const FVector LowerDir = (Shoulder + Dir * Distance - Joint).GetSafeNormal();
			const double Score = 1.0 - (LowerDir | Straight) - 0.10 * (Bend | Pole)
				+ FMath::Square((Delta.Size() - Distance) * 0.3) + 0.0002 * I * I;
			if (Score >= Best) continue;
			Best = Score;
			HandQ = Candidate;
			Elbow = Joint;
			Forearm = LowerDir;
		}
		if (Best == TNumericLimits<double>::Max()) return;
		if (!Shield) Previous = HandQ;
		const FVector Humerus = (Elbow - Shoulder).GetSafeNormal();
		const FQuat UpperQ = FRotationMatrix::MakeFromXZ(Humerus * Sign, Humerus ^ Forearm).ToQuat();
		const FQuat Neutral = HandQ * Rest.Inverse();
		const FQuat LowerQ = FQuat::FindBetweenNormals(Neutral.GetAxisX(), Forearm * Sign) * Neutral;
		const FQuat Parent = CS.GetComponentSpaceTransform(Bones.GetParentBoneIndex(Upper)).GetRotation();
		/** 只混合旋转，保留骨长与缩放。 */
		auto Blend = [&](FCompactPoseBoneIndex Index, FQuat Rotation)
		{
			Pose[Index].SetRotation(FQuat::Slerp(Pose[Index].GetRotation(), Rotation, Weight).GetNormalized());
		};
		Blend(Upper, Parent.Inverse() * UpperQ);
		Blend(Lower, UpperQ.Inverse() * LowerQ);
		Blend(Hand, LowerQ.Inverse() * HandQ);
	};
	Solve(false, Center + Grip * 100.0, Carry, false);
	if (bLongGrip && Carry > 0.f)
		Solve(true, Center + (Grip - Axis * (bStaff ? 0.21 : 0.13)) * 100.0, Carry, false);
	else if (Block > 0.f)
		Solve(true, ShoulderL + (Forward * 0.32 + Right * 0.12 + Up * 0.02) * 100.0, Block, true);
}

void FLxActionAnimInstanceProxy::AddReferencedObjects(UAnimInstance* Instance, FReferenceCollector& Collector)
{
	FAnimInstanceProxy::AddReferencedObjects(Instance, Collector);
	Collector.AddReferencedObject(Overlay, Instance);
}

void FLxActionAnimInstanceProxy::UpdateOverlay(UAnimInstance* Instance, float DeltaSeconds, const FRotator& Aim)
{
	const auto* Anim = Cast<ULxAnimInstanceBase>(Instance);
	const auto* Plan = Anim ? &Anim->PosturePlayback : nullptr;
	const bool bDisabled = !Anim || Anim->ActionPlayback.Style.bDisablePoseCorrections || Anim->BasePlayback.Style.bDisablePoseCorrections;
	if (bDisabled || !Plan->Asset || Plan->Asset->GetSkeleton() != Instance->CurrentSkeleton)
	{
		OverlayAlpha = bDisabled || OverlayOut <= 0.00f ? 0.00f : FMath::Max(0.00f, OverlayAlpha - DeltaSeconds / OverlayOut);
		if (OverlayAlpha <= ZERO_ANIMWEIGHT_THRESH)
		{
			Overlay = nullptr;
			OverlaySamples.Reset();
		}
		return;
	}
	if (Overlay != Plan->Asset)
	{
		Overlay = Plan->Asset;
		OverlaySamples.Reset();
		OverlayTriangle = INDEX_NONE;
		OverlayTime = OverlayAlpha = 0.00f;
	}
	OverlayBranch = Plan->Style.BranchBone;
	if (OverlayBranch.IsNone()) OverlayBranch = SpineBones.IsEmpty() ? FName(TEXT("spine_01")) : SpineBones[0];
	OverlayOut = Plan->Style.BlendOut;
	const float Weight = FMath::Clamp(Plan->Style.OverlayWeight, 0.00f, 1.00f);
	OverlayAlpha = Plan->Style.BlendIn <= 0.00f ? Weight :
		FMath::FInterpConstantTo(OverlayAlpha, Weight, DeltaSeconds, 1.00f / Plan->Style.BlendIn);
	if (Plan->Position >= 0.00f) OverlayTime = Plan->Length * Plan->Position;
	else if (!Plan->Signal.bHoldPose) OverlayTime += FMath::Max(0.00f, DeltaSeconds) * Plan->EffectiveRate;
	if (Plan->Length > 0.00f && OverlayTime >= Plan->Length)
		OverlayTime = Plan->Signal.bLoop ? FMath::Fmod(OverlayTime, Plan->Length) : Plan->Length;
	if (auto* Blend = Cast<UBlendSpace>(Overlay))
	{
		const auto* Owner = Cast<ACharacter>(Instance->GetOwningActor());
		const FVector Input(Owner ? FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, Aim.Yaw) : 0.00,
			FRotator::NormalizeAxis(Aim.Pitch), 0.00);
		OverlaySamples.Reset();
		Blend->GetSamplesFromBlendInput(Input, OverlaySamples, OverlayTriangle, true);
		for (auto& Sample : OverlaySamples)
			if (Sample.Animation)
				Sample.Time = Plan->Length > 0.00f ? Sample.Animation->GetPlayLength() * OverlayTime / Plan->Length : 0.00f;
		OverlayType = !Plan->bAdditive ? AAT_None : Blend->IsValidAdditiveType(AAT_RotationOffsetMeshSpace) ? AAT_RotationOffsetMeshSpace : AAT_LocalSpaceBase;
	}
	else if (const auto* Sequence = Cast<UAnimSequenceBase>(Overlay))
		OverlayType = Sequence->GetAdditiveAnimType();
}

void FLxActionAnimInstanceProxy::ApplyOverlay(FPoseContext& Output)
{
	if (OverlayAlpha <= ZERO_ANIMWEIGHT_THRESH) return;
	FPoseContext Pose(Output, OverlayType != AAT_None);
	FAnimationPoseData Offset(Pose);
	const FAnimExtractContext Context(static_cast<double>(OverlayTime), false);
	if (auto* Blend = Cast<UBlendSpace>(Overlay))
	{
		if (OverlaySamples.IsEmpty()) return;
		Blend->GetAnimationPose(OverlaySamples, Context, Offset);
	}
	else if (auto* Sequence = Cast<UAnimSequenceBase>(Overlay)) Sequence->GetAnimationPose(Offset, Context);
	else return;
	if (OverlayType != AAT_None)
	{
		FAnimationPoseData Final(Output);
		FAnimationRuntime::AccumulateAdditivePose(Final, Offset, OverlayAlpha, OverlayType);
	}
	else
	{
		const auto& Bones = Output.Pose.GetBoneContainer();
		const int32 NameIndex = Bones.GetPoseBoneIndexForBoneName(OverlayBranch);
		if (NameIndex == INDEX_NONE) return;
		const auto Start = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(NameIndex));
		if (!Start.IsValid()) return;
		for (const auto Index : Output.Pose.ForEachBoneIndex())
			if (Index == Start || Bones.BoneIsChildOf(Index, Start))
				Output.Pose[Index].BlendWith(Pose.Pose[Index], OverlayAlpha);
	}
	Output.Pose.NormalizeRotations();
}
