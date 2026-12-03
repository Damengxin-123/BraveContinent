#include "LxAnimNode_EquipmentGrip.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "Animation/AnimInstanceProxy.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "BonePose.h"

void FLxAnimNode_EquipmentGrip::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
    FAnimNode_Base::Initialize_AnyThread(Context);
    Source.Initialize(Context);
    ActionSource = ResolveSource(Source, Context);
    TwoHandWeight = 0.0f;
    bTwoHanded = false;
    bUnarmedGuard = false;
    UnarmedGuardWeight = 0.00f;
    CachedUnarmedGuard.Reset();
    UnarmedGuardRotations.Reset();
    for (int32 Index = 0; Index < 4; ++Index) Weights[Index] = Targets[Index] = 0.0f;
}

FLxActionPoseState FLxAnimNode_EquipmentGrip::GetActionState() const
{
    return ActionSource ? ActionSource->GetActionState() : FLxActionPoseState();
}

void FLxAnimNode_EquipmentGrip::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
    Source.CacheBones(Context);
    for (auto& Pose : Bones)
    {
        Pose.CachedBone.BoneName = Pose.Bone;
        Pose.CachedBone.Initialize(Context.AnimInstanceProxy->GetRequiredBones());
    }
    SupportUpper.BoneName = TEXT("upperarm_l");
    SupportLower.BoneName = TEXT("lowerarm_l");
    SupportHand.BoneName = TEXT("hand_l");
    WeaponHand.BoneName = TEXT("hand_r");
    for (auto* Bone : {&SupportUpper, &SupportLower, &SupportHand, &WeaponHand}) Bone->Initialize(Context.AnimInstanceProxy->GetRequiredBones());
}

void FLxAnimNode_EquipmentGrip::CacheUnarmedGuard(const UAnimSequence* Sequence)
{
    if (CachedUnarmedGuard.Get() == Sequence && (!Sequence || UnarmedGuardRotations.Num() == Bones.Num())) return;
    CachedUnarmedGuard = Sequence;
    UnarmedGuardRotations.Reset();
    if (!Sequence || !Sequence->GetSkeleton()) return;

    const auto& Reference = Sequence->GetSkeleton()->GetReferenceSkeleton();
    UnarmedGuardRotations.SetNum(Bones.Num());
    const FAnimExtractContext StartFrame(0.00);
    for (int32 Index = 0; Index < Bones.Num(); ++Index)
    {
        const int32 BoneIndex = Reference.FindBoneIndex(Bones[Index].Bone);
        if (BoneIndex == INDEX_NONE) continue;
        FTransform Transform = Reference.GetRefBonePose()[BoneIndex];
        Sequence->GetBoneTransform(Transform, FSkeletonPoseBoneIndex(BoneIndex), StartFrame, false);
        UnarmedGuardRotations[Index].Emplace(Transform.GetRotation());
    }
}

void FLxAnimNode_EquipmentGrip::PreUpdate(const UAnimInstance* Instance)
{
    const AActor* Owner = Instance ? Instance->GetOwningActor() : nullptr;
    const auto* Process = Owner ? Owner->FindComponentByClass<ULxCharacterAnimationProcessComponent>() : nullptr;
    const auto Motion = Process ? Process->GetCurrentActionAnimationSignal().AnimationType : ELxCharacterMotionType::None;
    // 全身受击或倒地时交回原动作，不让持械待势把手臂重新抬起。
    const auto BaseMotion = Process ? Process->GetCurrentBaseAnimationSignal().AnimationType : ELxCharacterMotionType::None;
    bTwoHanded = false;
    bUnarmedGuard = false;
    const auto* Character = Cast<ALxBaseCharacter>(Owner);
    BowNock.Reset();
    const auto* Equipment = Character ? Character->FindComponentByClass<ULxEquipmentVisualComponent>() : nullptr;
    FVector WorldNock;
    if (Equipment && Equipment->GetBowNock(WorldNock))
        BowNock = Instance->GetSkelMeshComponent()->GetComponentTransform().InverseTransformPosition(WorldNock);
    const auto* Behavior = Character ? Character->GetCharacterBehaviorControlComponent() : nullptr;
    if (!Behavior || (!Behavior->IsCombatStanceActive() && !BowNock.IsSet()) || Motion == ELxCharacterMotionType::Dead || Motion == ELxCharacterMotionType::Hurt
        || Motion == ELxCharacterMotionType::LeftPunch || Motion == ELxCharacterMotionType::RightPunch
        || Motion == ELxCharacterMotionType::Backstep || Motion == ELxCharacterMotionType::UseConsumable
        || BaseMotion == ELxCharacterMotionType::Dead)
    {
        for (float& Target : Targets) Target = 0.0f;
        return;
    }
    auto* Module = Character ? Character->GetCharacterEquipmentComponent() : nullptr;
    const auto* Main = Module && Module->GetEquipmentSlots().IsValidIndex(0) ? Module->GetEquipmentSlots()[0]->GetItem() : nullptr;
    const auto* Off = Module && Module->GetEquipmentSlots().IsValidIndex(1) ? Module->GetEquipmentSlots()[1]->GetItem() : nullptr;
    const auto* Weapon = Cast<ULxEquipment>(Main);
    if (bBaseCarry && !Main && !Off && Process)
    {
        const auto* Set = Process->GetActiveMotionSet();
        const auto* Sequence = Set ? (Set->UnarmedGuard ? Set->UnarmedGuard.Get()
            : Set->BodyActions.FindRef(ELxCharacterMotionType::LeftPunch).Get()) : nullptr;
        if (Sequence && Sequence->GetSkeleton() == Set->Skeleton)
        {
            CacheUnarmedGuard(Sequence);
            bUnarmedGuard = true;
        }
    }
    bTwoHanded = Weapon && Weapon->IsTwoHandedWeapon() && !TwoHandBones.IsEmpty();
    const bool bRight = Main != nullptr;
    const bool bLeft = Off != nullptr || bTwoHanded;
    Targets[0] = bRight && (bBaseCarry || (Motion != ELxCharacterMotionType::Attack && Motion != ELxCharacterMotionType::RangedAttack)) ? 1.0f : 0.0f;
    Targets[1] = bLeft && (bBaseCarry || Motion != ELxCharacterMotionType::Defend) ? 1.0f : 0.0f;
    Targets[2] = bRight ? 1.0f : 0.0f;
    Targets[3] = bLeft ? 1.0f : 0.0f;
}

void FLxAnimNode_EquipmentGrip::Update_AnyThread(const FAnimationUpdateContext& Context)
{
    Source.Update(Context);
    const float Step = FMath::Max(0.0f, Context.GetDeltaTime()) / FMath::Max(0.01f, BlendSeconds);
    for (int32 Index = 0; Index < 4; ++Index) Weights[Index] = FMath::FInterpConstantTo(Weights[Index], Targets[Index], 1.0f, Step);
    TwoHandWeight = FMath::FInterpConstantTo(TwoHandWeight, bTwoHanded ? 1.0f : 0.0f, 1.0f, Step);
    UnarmedGuardWeight = FMath::FInterpConstantTo(UnarmedGuardWeight, bUnarmedGuard ? 1.0f : 0.0f, 1.0f, Step);
}

void FLxAnimNode_EquipmentGrip::Evaluate_AnyThread(FPoseContext& Output)
{
    Source.Evaluate(Output);
    const auto& Required = Output.Pose.GetBoneContainer();
    const float GuardAlpha = FMath::SmoothStep(0.0f, 1.0f, UnarmedGuardWeight);
    for (int32 Index = 0; Index < Bones.Num(); ++Index)
    {
        const auto& Pose = Bones[Index];
        if (!Pose.CachedBone.IsValidToEvaluate(Required)) continue;
        const int32 Group = static_cast<int32>(Pose.Region);
        if (Group < 0 || Group >= 4) continue;
        const float Linear = Weights[Group];
        const float Alpha = Linear * Linear * (3.0f - 2.0f * Linear);
        FTransform& Bone = Output.Pose[Pose.CachedBone.GetCompactPoseIndex(Required)];
        const FQuat Target = TwoHandBones.IsValidIndex(Index) && TwoHandBones[Index].Bone == Pose.Bone
            ? FQuat::Slerp(Pose.Rotation, TwoHandBones[Index].Rotation, TwoHandWeight).GetNormalized() : Pose.Rotation;
        if (Alpha > 0.0f) Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Target, Alpha).GetNormalized());
        if (GuardAlpha > 0.0f && UnarmedGuardRotations.IsValidIndex(Index) && UnarmedGuardRotations[Index].IsSet())
            Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), UnarmedGuardRotations[Index].GetValue(), GuardAlpha).GetNormalized());
    }
    if (!bBaseCarry && TwoHandWeight > KINDA_SMALL_NUMBER) SolveSupportHand(Output);
}

void FLxAnimNode_EquipmentGrip::SolveSupportHand(FPoseContext& Output)
{
    const auto& Required = Output.Pose.GetBoneContainer();
    for (const auto* Bone : {&SupportUpper, &SupportLower, &SupportHand, &WeaponHand})
        if (!Bone->IsValidToEvaluate(Required)) return;
    const auto UpperIndex = SupportUpper.GetCompactPoseIndex(Required);
    const auto LowerIndex = SupportLower.GetCompactPoseIndex(Required);
    const auto HandIndex = SupportHand.GetCompactPoseIndex(Required);
    FCSPose<FCompactPose> ComponentPose;
    ComponentPose.InitPose(Output.Pose);
    const FTransform Upper = ComponentPose.GetComponentSpaceTransform(UpperIndex);
    const FTransform Lower = ComponentPose.GetComponentSpaceTransform(LowerIndex);
    const FTransform Hand = ComponentPose.GetComponentSpaceTransform(HandIndex);
    const FTransform Right = ComponentPose.GetComponentSpaceTransform(WeaponHand.GetCompactPoseIndex(Required));
    const FVector Shoulder = Upper.GetLocation();
    const float A = FVector::Distance(Shoulder, Lower.GetLocation());
    const float B = FVector::Distance(Lower.GetLocation(), Hand.GetLocation());
    FVector Target = BowNock.IsSet() ? BowNock.GetValue() : Right.TransformPosition(SupportOffsetMeters * 100.0);
    FVector Direction = (Target - Shoulder).GetSafeNormal();
    const float Distance = FMath::Clamp(static_cast<float>((Target - Shoulder).Size()), FMath::Abs(A-B)+0.1f, A+B-0.1f);
    if (Direction.IsNearlyZero() || A <= 0.0f || B <= 0.0f) return;
    Target = Shoulder + Direction * Distance;
    FVector Bend = Lower.GetLocation() - Shoulder;
    Bend = (Bend - Direction * FVector::DotProduct(Bend, Direction)).GetSafeNormal();
    if (Bend.IsNearlyZero()) Bend = FVector::CrossProduct(Direction, FVector::UpVector).GetSafeNormal();
    const float Along = (A*A - B*B + Distance*Distance)/(2.0f*Distance);
    const FVector Elbow = Shoulder + Direction*Along + Bend*FMath::Sqrt(FMath::Max(0.0f,A*A-Along*Along));
    const FQuat UpperRotation = FQuat::FindBetweenNormals((Lower.GetLocation()-Shoulder).GetSafeNormal(),(Elbow-Shoulder).GetSafeNormal()) * Upper.GetRotation();
    const FQuat LowerRotation = FQuat::FindBetweenNormals((Hand.GetLocation()-Lower.GetLocation()).GetSafeNormal(),(Target-Elbow).GetSafeNormal()) * Lower.GetRotation();
    const FQuat Parent = ComponentPose.GetComponentSpaceTransform(Required.GetParentBoneIndex(UpperIndex)).GetRotation();
    const FQuat HandRotation = Right.GetRotation() * SupportRotation.Quaternion();
    const FQuat Rotations[] = {Parent.Inverse()*UpperRotation, UpperRotation.Inverse()*LowerRotation, LowerRotation.Inverse()*HandRotation};
    const FCompactPoseBoneIndex Indices[] = {UpperIndex, LowerIndex, HandIndex};
    for (int32 Index = 0; Index < 3; ++Index)
        Output.Pose[Indices[Index]].SetRotation(FQuat::Slerp(Output.Pose[Indices[Index]].GetRotation(), Rotations[Index], TwoHandWeight).GetNormalized());
}
