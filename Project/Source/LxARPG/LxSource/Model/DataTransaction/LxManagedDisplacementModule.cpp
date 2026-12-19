#include "LxManagedControlModules.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

bool ULxManagedDisplacementModule::AllowsAnimationRoot() const
{
	const auto* Character = GetCharacterOwner();
	const auto* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Move || RootId || StandingCollision.IsSet() || !Manager()->IsAlive() || !Move->IsMovingOnGround()) return false;
	const auto* Restriction = Character->FindComponentByClass<ULxSkillMovementRestriction>();
	return !Restriction || Restriction->GetFactor() >= 1.00f;
}

bool ULxManagedDisplacementModule::Launch(FVector Velocity, bool bOverrideXY, bool bOverrideZ)
{
	ACharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || !Manager()->IsAlive() || Velocity.ContainsNaN()) return false;
	Character->LaunchCharacter((Velocity * 100.00).GridSnap(1.00), bOverrideXY, bOverrideZ);
	return true;
}

bool ULxManagedDisplacementModule::Move(FVector Direction, FVector Facing, float Seconds, float Meters, bool bSide)
{
	auto* Motion = CastChecked<ULxCharacterMovementControlComponent>(GetOuter());
	auto* Character = Cast<ACharacter>(Motion->GetOwner());
	if (!Character || !Character->GetCharacterMovement() || !Character->GetCharacterMovement()->IsMovingOnGround()) return false;
	auto* C = Motion->GetTransaction();
	if (!C || !Motion->IsAlive()) return false;
	const auto* Restriction = Character->FindComponentByClass<ULxSkillMovementRestriction>();
	const float Factor = Restriction ? FMath::Clamp(Restriction->GetFactor(), 0.00f, 1.00f) : 1.00f;
	if (Factor <= KINDA_SMALL_NUMBER) return false;
	ELxCharacterMotionType Type = ELxCharacterMotionType::Backstep;
	Direction = Direction.GetSafeNormal2D();
	if (bSide)
	{
		Facing = Facing.GetSafeNormal2D(UE_SMALL_NUMBER, Character->GetActorForwardVector());
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Facing);
		const bool bLeft = FVector::DotProduct(Right, Direction) < 0.00;
		Direction = bLeft ? -Right : Right;
		const auto Side = bLeft ? ELxCharacterMotionType::SideHopLeft : ELxCharacterMotionType::SideHopRight;
		if (C->HasMotionAnimation(Side, {})) Type = Side;
	}
	if (Direction.IsNearlyZero() || !C->BeginDodgeMotion(Type)) return false;
	Seconds = FMath::Max(0.01f, FMath::RoundToFloat(Seconds * 100.00f) / 100.00f);
	const float Distance = FMath::Max(1.00f, FMath::RoundToFloat(Meters * 100.00f)) * Factor;
	TSharedPtr<FRootMotionSource> Source;
	if (bSide)
	{
		Motion->Navigation->StopActiveMovement();
		Motion->Facing->SetDesiredFacingDirection(Facing);
		Motion->Facing->AddFacingControlRequest();
		bFacing = true;
		Character->SetActorRotation(Facing.Rotation());
		auto Jump = MakeShared<FRootMotionSource_JumpForce>();
		Jump->Rotation = Direction.Rotation();
		Jump->Distance = Distance;
		Jump->Height = 24.00f;
		Jump->Settings.SetFlag(ERootMotionSourceSettingsFlags::UseSensitiveLiftoffCheck);
		Seconds = FMath::Max(0.10f, Seconds);
		Source = Jump;
	}
	else
	{
		auto Dash = MakeShared<FRootMotionSource_ConstantForce>();
		Dash->Force = Direction * (Distance / Seconds);
		Source = Dash;
	}
	Source->InstanceName = bSide ? TEXT("事务侧跳") : TEXT("事务闪避");
	Source->Priority = 500;
	Source->Duration = Seconds;
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Source->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	RootId = Character->GetCharacterMovement()->ApplyRootMotionSource(Source);
	if (!RootId) { Stop(); C->AbortDodgeMotion(); }
	return RootId != 0;
}

void ULxManagedDisplacementModule::Stop()
{
	auto* Motion = Cast<ULxCharacterMovementControlComponent>(GetOuter());
	if (IsValid(Motion))
	{
		if (auto* Character = Cast<ACharacter>(Motion->GetOwner()); Character && RootId && Character->GetCharacterMovement())
			Character->GetCharacterMovement()->RemoveRootMotionSourceByID(RootId);
		if (bFacing) Motion->Facing->RemoveFacingControlRequest(0.00f);
	}
	bFacing = false;
	RootId = 0;
}
