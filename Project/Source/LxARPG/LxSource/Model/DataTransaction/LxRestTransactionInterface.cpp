#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxMotionStateModule.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxManagedControlModules.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/UI/Interaction/LxRestWidget.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestSeat.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedSkillCastModule.h"

bool ULxCharacterCombatManagementComponent::CanRest() const
{
	return CanAct() && !GetWorld()->GetTimerManager().IsTimerActive(TownRecallTimer);
}

bool ULxCharacterDataTransactionComponent::CanRest() const
{
	auto* C = ResolveCombat();
	return C && ResolveMovement() && ResolveMovementControl() && C->CanRest();
}

bool ULxCharacterDataTransactionComponent::IsResting() const
{
	auto* C = ResolveCombat();
	return C && C->bResting;
}

void ULxCharacterDataTransactionComponent::ApplyRestState(ALxRestSeat* Seat, const FTransform& StandingTransform)
{
	auto* C = ResolveCombat();
	auto* M = ResolveMovement();
	auto* Control = ResolveMovementControl();
	if (!C || !M || !Control || !GetOwner()->IsA<ALxPlayerCharacter>()) return;
	C->bResting = IsValid(Seat);
	if (C->bResting)
	{
		C->AimModule->SetAiming(false);
		SetSprintRequested(false);
	}
	Control->Displacement->SetSeated(C->bResting);
	M->States->SetExclusive(ELxCharacterMotionType::Rest, C->bResting);
	M->ApplyRestPose(Seat);
	if (!GetOwner()->HasAuthority()) return;
	if (C->bResting) Control->Displacement->AlignRestSeat(Seat);
	else if (IsCharacterAlive()) Control->Displacement->RestoreStanding(StandingTransform);
}

void ULxManagedDisplacementModule::AlignRestSeat(ALxRestSeat* Seat)
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	const auto* RestAnimation = Seat->FindAnimation(Player);
	if (!RestAnimation) return;
	Player->StopJumping();
	auto* Movement = Player->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	const FTransform SeatTransform = Seat->SeatMesh->GetComponentTransform();
	FVector Location = SeatTransform.TransformPosition(Seat->SeatPositionMeters * 100.00);
	Location.Z -= Player->GetMesh()->GetRelativeLocation().Z * Player->GetActorScale3D().Z
		+ RestAnimation->SeatHeightMeters * 100.00 * Player->GetMesh()->GetComponentScale().Z;
	const double MeshForwardYaw = Player->GetMesh()->GetRelativeRotation().Yaw + RestAnimation->ForwardYaw;
	const FRotator Facing(0.00, SeatTransform.Rotator().Yaw + Seat->SeatYaw - MeshForwardYaw, 0.00);
	Player->SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
}

void ULxManagedDisplacementModule::RestoreStanding(const FTransform& StandingTransform)
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
		FVector ExitLocation = StandingTransform.GetLocation();
		const FRotator ExitRotation = StandingTransform.Rotator();
		GetWorld()->FindTeleportSpot(Player, ExitLocation, ExitRotation);
		Player->SetActorLocationAndRotation(ExitLocation, ExitRotation, false, nullptr, ETeleportType::TeleportPhysics);
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}

void ULxCharacterMovementManagementComponent::ApplyRestPose(ALxRestSeat* Seat)
{
	if (bInRestPose == IsValid(Seat)) return;
	bInRestPose = IsValid(Seat);
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	auto* Mesh = Player->GetMesh();
	if (bInRestPose)
	{
		StandingAnimationMode = Mesh->GetAnimationMode();
		if (const FLxRestAnimation* RestAnimation = Seat->FindAnimation(Player))
			Mesh->PlayAnimation(RestAnimation->Sequence, false);
	}
	else
	{
		Mesh->SetAnimationMode(static_cast<EAnimationMode::Type>(StandingAnimationMode));
	}
}

void ULxCharacterDataTransactionComponent::RequestRest(ALxRestSeat* Seat, int32 Index, int32 Revision)
{
	if (auto* Session = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>())
		Session->RequestRest(Seat, Index, Revision);
}

void ULxCharacterDataTransactionComponent::StopRest()
{
	if (auto* Session = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>())
		Session->StopRest();
}

void ULxCharacterDataTransactionComponent::ToggleTimeAcceleration()
{
	if (auto* Session = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>())
		Session->ToggleTimeAcceleration();
}

bool ULxCharacterDataTransactionComponent::IsTimeAccelerated() const
{
	const auto* Session = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>();
	return Session && Session->IsTimeAccelerated();
}

FTransform ULxCharacterDataTransactionComponent::GetStandingTransformForSave() const
{
	const auto* Session = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>();
	return Session ? Session->GetStandingTransformForSave() : GetOwner()->GetActorTransform();
}

void ULxManagedDisplacementModule::SetSeated(bool bActive)
{
	auto* Character = GetCharacterOwner();
	if (!Character || bActive == StandingCollision.IsSet()) return;
	auto* Capsule = Character->GetCapsuleComponent();
	if (bActive)
	{
		StandingCollision = Capsule->GetCollisionEnabled();
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	else
	{
		Capsule->SetCollisionEnabled(StandingCollision.GetValue());
		StandingCollision.Reset();
	}
}
