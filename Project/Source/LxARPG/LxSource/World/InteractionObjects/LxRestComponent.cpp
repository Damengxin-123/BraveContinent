#include "LxRestComponent.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/UI/Interaction/LxRestWidget.h"
#include "LxRestSeat.h"
#include "Net/UnrealNetwork.h"

ULxRestComponent::ULxRestComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void ULxRestComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxRestComponent, ActiveSeat);
	DOREPLIFETIME_CONDITION(ULxRestComponent, bTimeAccelerated, COND_OwnerOnly);
}

void ULxRestComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner()->HasAuthority())
	{
		if (auto* Clock = GetWorldClock()) Clock->SetRestTimeAcceleration(this, false);
		if (IsValid(ActiveSeat)) ActiveSeat->SetOccupant(nullptr);
	}
	if (RestWidget) RestWidget->RemoveFromParent();
	Super::EndPlay(Reason);
}

void ULxRestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (!IsValid(ActiveSeat) || !Player->GetController()
		|| !Player->GetCharacterSpecialAttributeComponent()->IsCharacterAlive())
		StopRest();
}

void ULxRestComponent::RequestRest(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision)
{
	ServerRequestRest(Seat, NodeIndex, TreeRevision);
}

FTransform ULxRestComponent::GetStandingTransformForSave() const
{
	// 共用已有的登出位置入口，驾驶时记录能站立的位置。
	if (const auto* Companion = GetOwner()->FindComponentByClass<ULxCompanionComponent>(); Companion && Companion->IsDriving())
		return Companion->GetStandingTransform();
	return IsResting() ? StandingTransform : GetOwner()->GetActorTransform();
}

void ULxRestComponent::ServerRequestRest_Implementation(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision)
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (!IsValid(Seat) || Seat->GetWorld() != GetWorld() || !Seat->CanSeat(Player)
		|| !Player->GetController() || !Player->GetCharacterMovement()->IsMovingOnGround()) return;
	const auto* Interaction = Seat->Interaction.Get();
	const auto* Node = Interaction->FindInteractionNodeByRuntimeIndex(NodeIndex);
	if (TreeRevision != Interaction->GetInteractionTreeRevision() || !Node
		|| Node->GetInteractionActionType() != ELxInteractionActionType::Rest
		|| !Interaction->IsActorInsidePassiveRange(Player)
		|| !Node->CanProcessActiveInteractionRequest(Player->GetPlayerInteractionComponent())) return;
	const FLxRestAnimation* Animation = Seat->FindAnimation(Player);
	if (!Animation) return;

	StandingTransform = Player->GetActorTransform();
	ActiveSeat = Seat;
	Seat->SetOccupant(Player);
	Player->StopJumping();
	auto* Movement = Player->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	OnRep_ActiveSeat();
	const FTransform SeatTransform = Seat->SeatMesh->GetComponentTransform();
	FVector Location = SeatTransform.TransformPosition(Seat->SeatPositionMeters * 100.00);
	Location.Z -= Player->GetMesh()->GetRelativeLocation().Z * Player->GetActorScale3D().Z
		+ Animation->SeatHeightMeters * 100.00 * Player->GetMesh()->GetComponentScale().Z;
	const double MeshForwardYaw = Player->GetMesh()->GetRelativeRotation().Yaw + Animation->ForwardYaw;
	const FRotator Facing(0.00, SeatTransform.Rotator().Yaw + Seat->SeatYaw - MeshForwardYaw, 0.00);
	Player->SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	Player->ForceNetUpdate();
	SetComponentTickEnabled(true);
}

void ULxRestComponent::StopRest()
{
	if (!IsResting()) return;
	if (!GetOwner()->HasAuthority())
	{
		ServerStopRest();
		return;
	}

	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (auto* Clock = GetWorldClock()) Clock->SetRestTimeAcceleration(this, false);
	bTimeAccelerated = false;
	ALxRestSeat* PreviousSeat = ActiveSeat;
	ActiveSeat = nullptr;
	OnRep_ActiveSeat();
	const bool bAlive = Player->GetCharacterSpecialAttributeComponent()->IsCharacterAlive();
	if (bAlive)
	{
		FVector ExitLocation = StandingTransform.GetLocation();
		const FRotator ExitRotation = StandingTransform.Rotator();
		GetWorld()->FindTeleportSpot(Player, ExitLocation, ExitRotation);
		Player->SetActorLocationAndRotation(ExitLocation, ExitRotation, false, nullptr, ETeleportType::TeleportPhysics);
		Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	if (IsValid(PreviousSeat)) PreviousSeat->SetOccupant(nullptr);
	Player->ForceNetUpdate();
	SetComponentTickEnabled(false);
}

void ULxRestComponent::ServerStopRest_Implementation()
{
	StopRest();
}

void ULxRestComponent::ToggleTimeAcceleration()
{
	if (IsResting()) ServerToggleTimeAcceleration();
}

void ULxRestComponent::ServerToggleTimeAcceleration_Implementation()
{
	if (!IsValid(ActiveSeat)) return;
	if (auto* Clock = GetWorldClock(); Clock && Clock->SetRestTimeAcceleration(this, !bTimeAccelerated))
	{
		bTimeAccelerated = !bTimeAccelerated;
		GetOwner()->ForceNetUpdate();
		OnRep_TimeAccelerated();
	}
}

void ULxRestComponent::OnRep_ActiveSeat()
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	auto* Mesh = Player->GetMesh();
	auto* Capsule = Player->GetCapsuleComponent();
	if (IsValid(ActiveSeat) && !bHasAppliedPose)
	{
		bHasAppliedPose = true;
		StandingAnimationMode = Mesh->GetAnimationMode();
		StandingCollision = Capsule->GetCollisionEnabled();
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (const FLxRestAnimation* Animation = ActiveSeat->FindAnimation(Player))
			Mesh->PlayAnimation(Animation->Sequence, false);
		const auto WidgetClass = ActiveSeat->RestWidgetClass;
		if (auto* Controller = Cast<APlayerController>(Player->GetController());
			Controller && Controller->GetLocalPlayer() && WidgetClass)
		{
			RestWidget = CreateWidget<ULxRestWidget>(Controller, WidgetClass);
			if (RestWidget)
			{
				RestWidget->SetRestComponent(this);
				RestWidget->AddToPlayerScreen(10);
			}
		}
	}
	else if (!ActiveSeat && bHasAppliedPose)
	{
		bHasAppliedPose = false;
		Mesh->SetAnimationMode(static_cast<EAnimationMode::Type>(StandingAnimationMode));
		Capsule->SetCollisionEnabled(StandingCollision);
		if (RestWidget) RestWidget->RemoveFromParent();
		RestWidget = nullptr;
	}
	if (Player->IsLocallyControlled())
		if (auto* Interaction = Player->GetPlayerInteractionComponent()) Interaction->RefreshEntranceOptions();
}

void ULxRestComponent::OnRep_TimeAccelerated()
{
	if (RestWidget) RestWidget->RefreshRestStatus();
}

ULxWorldInfoManager* ULxRestComponent::GetWorldClock() const
{
	const auto* Systems = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	return Systems ? Systems->GetWorldInfoManager() : nullptr;
}
