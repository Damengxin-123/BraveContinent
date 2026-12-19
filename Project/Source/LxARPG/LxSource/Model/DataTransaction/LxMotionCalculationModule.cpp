#include "LxMotionCalculationModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimMontage.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxMotionStateModule.h"
#include "LxMotionConfigModule.h"
#include "LxManagedMovementModules.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxRetargetedCharacterMesh.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/BlendSpace.h"

namespace
{
	/** 保证缺失、无效或负倍率不会冻结或反播动作。 */
	float ValidMotionRate(float Value)
	{
		return FMath::IsFinite(Value) && Value > 0.00f ? Value : 1.00f;
	}
}

float ULxMotionCalculationModule::StrideRate(float Speed, float Reference, float Min, float Max)
{
	if (!FMath::IsFinite(Speed) || !FMath::IsFinite(Reference) || Reference <= 0.00f) return 1.00f;
	return FMath::Clamp(Speed / Reference, Min, Max);
}

float ULxMotionCalculationModule::ReadRate(const ULxCharacterDataTransactionComponent* Data, FGameplayTag Attribute) const
{
	float Value = 1.00f;
	if (!Data || !Data->HasFeature(ELxCharacterFeature::DataManagement) || !Attribute.IsValid()
		|| !Data->QueryCharacterAttributeValue(Attribute, Value)) return 1.00f;
	return ValidMotionRate(Value);
}

FLxMotionPlayback ULxMotionCalculationModule::Build(const FLxCharacterMotionSignal& Signal, bool bAction, const FLxMotionState* ExplicitState) const
{
	using M = ELxCharacterMotionType;
	using R = ELxMotionRateMode;
	auto* Owner = CastChecked<ULxCharacterMovementManagementComponent>(GetOuter());
	auto* Data = Owner->GetTransaction();
	const auto* Character = Cast<ACharacter>(Owner->GetOwner());
	const auto* AI = Cast<ALxAICharacter>(Character);
	const auto* Set = Owner->Config->Active();
	FLxMotionPlayback Plan;
	auto& Output = Plan.Signal;
	Output.AnimationType = Signal.MotionType;
	Output.SkillId = Signal.SkillId;
	Output.CastId = Signal.CastId;
	Output.bLoop = Signal.bLoop;
	if (Signal.MotionType == M::None) return Plan;
	const auto* Instance = ExplicitState ? ExplicitState : Owner->States->Current(bAction);
	if (Instance && (Instance->Signal.MotionType != Signal.MotionType || Signal.CastId != Instance->Signal.CastId)) Instance = nullptr;
	Plan.StateId = Instance ? Instance->Id : Signal.CastId;
	Output.bHoldPose = Instance && Instance->Phase == ELxMotionPhase::Held;
	const FVector Velocity = Character ? Character->GetVelocity() : FVector::ZeroVector;
	const double Speed = Signal.MotionType == M::Flying ? Velocity.Size() : Velocity.Size2D();
	const float Meters = FMath::IsFinite(Speed) ? float(Speed * 0.01) : 0.00f;
	const bool bGait = !bAction && (Signal.MotionType == M::Move || Signal.MotionType == M::MediumMove || Signal.MotionType == M::Run);
	const bool bRequested = Instance && Owner->States->IsRequested(Instance->Id);
	if (bGait && Set && !bRequested)
	{
		Output.AnimationType = M::Move;
		if (Meters >= (Set->JogMetersPerSecond + Set->SprintMetersPerSecond) * 0.50f) Output.AnimationType = M::Run;
		else if (Meters >= (Set->WalkMetersPerSecond + Set->JogMetersPerSecond) * 0.50f) Output.AnimationType = M::MediumMove;
	}
	auto Choice = Owner->Config->Resolve(Output.AnimationType, Signal.SkillId);
	if (bGait && !Choice.Asset && !Choice.bBlocked && Set)
	{
		// 只填一档步态也能走和跑。选择已有原速最接近当前速度的步态，再按该档原速换算。
		float Distance = TNumericLimits<float>::Max();
		const auto Wanted = Output.AnimationType;
		for (M Gait : { M::Move, M::MediumMove, M::Run })
		{
			if (Gait == Wanted) continue;
			const auto Other = Owner->Config->Resolve(Gait, Signal.SkillId);
			if (!Other.Asset || Other.bBlocked) continue;
			const auto* Source = Other.Source ? Other.Source : Set;
			const float Reference = Other.Style.ReferenceSpeed > 0.00f ? Other.Style.ReferenceSpeed :
				Other.bDirectional || Gait == M::Move ? Source->WalkMetersPerSecond :
				Gait == M::MediumMove ? Source->JogMetersPerSecond : Source->SprintMetersPerSecond;
			const float Difference = FMath::Abs(Reference - Meters);
			if (Difference >= Distance) continue;
			Choice = Other;
			Output.AnimationType = Gait;
			Distance = Difference;
		}
	}
	if (!Choice.Asset && !Choice.bBlocked && Signal.MotionType == M::Flying && Owner->Animation->bUseAirborneAnimationForFlight)
	{
		Output.AnimationType = M::Airborne;
		Choice = Owner->Config->Resolve(M::Airborne, Signal.SkillId);
	}
	if (Signal.Montage && Character && Character->GetMesh() && Character->GetMesh()->GetSkeletalMeshAsset() &&
		Signal.Montage->GetSkeleton() == Character->GetMesh()->GetSkeletalMeshAsset()->GetSkeleton() &&
		!Signal.Montage->SlotAnimTracks.IsEmpty() && !Choice.bBlocked)
	{
		Choice.Asset = Signal.Montage;
		Choice.bExplicit = true;
		Choice.bFromGraph = false;
	}
	Plan.Style = Choice.Style;
	Plan.MaxDepth = FMath::Clamp(Choice.MaxDepth, 1, 8);
	Plan.Asset = Choice.Asset;
	Plan.bExplicit = Choice.bExplicit;
	Plan.bFromGraph = Choice.bFromGraph;
	Plan.bBlocked = Choice.bBlocked;
	auto& Settings = Plan.Style;
	Settings.BlendIn = FMath::IsFinite(Settings.BlendIn) ? FMath::Clamp(Settings.BlendIn, 0.00f, 10.00f) : 0.10f;
	Settings.BlendOut = FMath::IsFinite(Settings.BlendOut) ? FMath::Clamp(Settings.BlendOut, 0.00f, 10.00f) : 0.15f;
	if (Settings.bOverrideLoop) Output.bLoop = Settings.bLoop;
	if (Plan.Asset)
	{
		Plan.Length = FMath::Max(0.00f, Plan.Asset->GetPlayLength());
		Plan.bAdditive = Plan.Asset->IsValidAdditive();
	}
	const auto* Sequence = Cast<UAnimSequenceBase>(Choice.Asset);
	const float AssetRate = Sequence ? ValidMotionRate(Sequence->RateScale) : 1.00f;
	R Mode = Settings.RateMode;
	if (Mode == R::Automatic)
	{
		if (bGait || (Signal.MotionType == M::Flying && Choice.Asset && Output.AnimationType == M::Flying)) Mode = R::Movement;
		else if (Output.AnimationType == M::Skill) Mode = R::Casting;
		else if (LxCharacterMotion::IsAttack(Output.AnimationType))
			Mode = Signal.SkillId.IsValid() && Data && !Data->IsBasicAttackSkill(Signal.SkillId) ? R::Casting : R::Attack;
		else Mode = R::Fixed;
	}
	const bool bMovement = Mode == R::Movement;
	const float Min = Settings.MinRate > 0.00f && FMath::IsFinite(Settings.MinRate) ? FMath::Clamp(Settings.MinRate, 0.01f, 10.00f) : (bMovement ? 0.05f : 0.25f);
	const float Max = FMath::Clamp(ValidMotionRate(Settings.MaxRate), Min, 10.00f);
	float Rate = ValidMotionRate(Settings.Rate);
	if ((!bMovement && bAction) || (bRequested && !bAction)) Rate *= ValidMotionRate(Signal.MotionSpeed);
	switch (Mode)
	{
	case R::Movement:
	{
		const auto* Source = Choice.Source ? Choice.Source : Set;
		float Ref = Settings.ReferenceSpeed;
		if (Ref <= 0.00f && Source && bGait)
		{
			if (Choice.bDirectional || Output.AnimationType == M::Move)
			{
				const auto* Body = Owner->Animation->RetargetedMesh.Get();
				Ref = Body && !Choice.bDirectional && Body->WalkReferenceMetersPerSecond > 0.00f
					? Body->WalkReferenceMetersPerSecond : Source->WalkMetersPerSecond;
			}
			else Ref = Output.AnimationType == M::Run ? Source->SprintMetersPerSecond : Source->JogMetersPerSecond;
		}
		// 未指定动作集的怪物沿用按胶囊直径及片段长度估算步幅的规则。
		if (Ref <= 0.00f && bGait && AI && AI->UsesMonsterDeath() && AI->GetCapsuleComponent() && Plan.Length > 0.00f)
			Ref = AI->GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.02f * (Output.AnimationType == M::Run ? 2.50f : 1.60f) / Plan.Length;
		if (Ref <= 0.00f) Ref = 6.00f;
		const float Actual = bRequested && Meters <= 0.00f ? Ref : (!Character || (!Set && Meters <= 0.00f) ? Signal.MotionSpeed : Meters);
		Rate *= StrideRate(Actual, Ref, 0.00f, 100.00f);
		if (Character && !Velocity.IsNearlyZero() && !Velocity.ContainsNaN())
		{
			const FVector Local = Character->GetActorQuat().UnrotateVector(Velocity);
			Plan.BlendInput = FVector(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)), Meters, 0.00);
		}
		break;
	}
	case R::Attack:
		if (!Signal.bResolvedRate) Rate *= ReadRate(Data, LxTag_Attribute_Combat_AttackSpeed);
		break;
	case R::Casting:
		if (!Signal.bResolvedRate) Rate *= ReadRate(Data, Settings.RateAttribute.IsValid() ? Settings.RateAttribute : LxTag_Attribute_Combat_CastSpeed.GetTag());
		break;
	case R::Attribute: if (!Signal.bResolvedRate) Rate *= ReadRate(Data, Settings.RateAttribute); break;
	case R::Duration:
		if (Plan.Length > 0.00f && Settings.Duration > 0.00f && FMath::IsFinite(Settings.Duration))
			Rate = Plan.Length / (Settings.Duration * AssetRate);
		break;
	case R::Progress:
		Plan.Position = Instance && Instance->Position >= 0.00f ? Instance->Position : Data ? Data->GetCastCharge() : 0.00f;
		break;
	default: break;
	}
	if (!Signal.bResolvedRate && AI && (Mode == R::Attack || Mode == R::Casting))
		if (const auto* Tree = AI->GetInstantCombatTree()) Rate *= ValidMotionRate(Tree->AttackAnimationRate);
	if (Instance) Rate *= ValidMotionRate(Instance->RateScale);
	// 已结算的战斗动作在各端使用同一速率，不再重复叠加本地属性。
	Output.PlayRate = Signal.bResolvedRate ? ValidMotionRate(Signal.MotionSpeed) : FMath::Clamp(ValidMotionRate(Rate), Min, Max);
	Plan.EffectiveRate = Output.PlayRate * AssetRate;
	if (Plan.Length > 0.00f) Plan.Duration = FMath::RoundToFloat(Plan.Length / Plan.EffectiveRate * 100.00f) * 0.01f;
	// 联机预测只放行引擎能同步的蒙太奇。闪避等自定义位移不再次应用根运动。
	Plan.bApplyRootMotion = bAction && Settings.bUseRootMotion && Settings.Layer == ELxMotionLayer::FullBody
		&& Sequence && Sequence->HasRootMotion() && Data && Data->AllowsAnimationRootMotion()
		&& (Sequence->IsA<UAnimMontage>() || Character->GetNetMode() == NM_Standalone)
		&& !LxCharacterMotion::IsDodge(Signal.MotionType);
	if (Instance && bAction && Plan.Length > 0.00f)
	{
		const float Time = Owner->States->Elapsed(Instance->Id) * Plan.EffectiveRate;
		Plan.StartPosition = Output.bLoop ? FMath::Fmod(Time, Plan.Length) : FMath::Min(Time, Plan.Length);
	}
	if (Plan.Position >= 0.00f) Plan.Position = FMath::Clamp(Plan.Position, 0.00f, 1.00f);
	return Plan;
}
