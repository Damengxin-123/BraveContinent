#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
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
#include "LxARPG/LxSource/World/InteractionObjects/LxRestSeat.h"
#include "Net/UnrealNetwork.h"

void ULxPlayerInteractionProbeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxPlayerInteractionProbeComponent, ActiveSeat);
	DOREPLIFETIME_CONDITION(ULxPlayerInteractionProbeComponent, bTimeAccelerated, COND_OwnerOnly);
}

void ULxPlayerInteractionProbeComponent::ShutdownSeat()
{
	if (GetOwner()->HasAuthority() && (ActiveSeat || bTimeAccelerated))
	{
		if (auto* Clock = GetWorldClock()) Clock->SetRestTimeAcceleration(this, false);
		if (IsValid(ActiveSeat)) ActiveSeat->SetOccupant(nullptr);
	}
	if (RestWidget) RestWidget->RemoveFromParent();
}

void ULxPlayerInteractionProbeComponent::CheckSeat()
{
	const auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (!IsValid(ActiveSeat) || !Player->GetController()
		|| !Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive())
		StopRest();
}

void ULxPlayerInteractionProbeComponent::RequestRest(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision)
{
	ServerRequestRest(Seat, NodeIndex, TreeRevision);
}

FTransform ULxPlayerInteractionProbeComponent::GetStandingTransformForSave() const
{
	// 共用已有的登出位置入口，驾驶时记录能站立的位置。
	if (const auto* Companion = GetOwner()->FindComponentByClass<ULxCompanionComponent>(); Companion && Companion->IsDriving())
		return Companion->GetStandingTransform();
	return IsResting() ? StandingTransform : GetOwner()->GetActorTransform();
}

void ULxPlayerInteractionProbeComponent::ServerRequestRest_Implementation(ALxRestSeat* Seat, int32 NodeIndex, int32 TreeRevision)
{
	auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	if (!Player || !IsValid(Seat) || Seat->GetWorld() != GetWorld() || !Seat->CanSeat(Player)
		|| !Player->GetController() || !Player->GetCharacterMovement()->IsMovingOnGround()) return;
	const auto* Interaction = Seat->Interaction.Get();
	if (!Interaction) return;
	const auto* Node = Interaction->FindInteractionNodeByRuntimeIndex(NodeIndex);
	const auto* Transaction = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Transaction || TreeRevision != Interaction->GetInteractionTreeRevision() || !Node
		|| Node->GetInteractionActionType() != ELxInteractionActionType::Rest
		|| !Interaction->IsActorInsidePassiveRange(Player)
		|| !Transaction->CanRequestInteraction(Node)) return;
	const FLxRestAnimation* Animation = Seat->FindAnimation(Player);
	if (!Animation || !Transaction->CanRest()) return;

	StandingTransform = Player->GetActorTransform();
	ActiveSeat = Seat;
	Seat->SetOccupant(Player);
	OnRep_ActiveSeat();
	Player->ForceNetUpdate();
}

void ULxPlayerInteractionProbeComponent::StopRest()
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
	if (IsValid(PreviousSeat)) PreviousSeat->SetOccupant(nullptr);
	Player->ForceNetUpdate();
}

void ULxPlayerInteractionProbeComponent::ServerStopRest_Implementation()
{
	StopRest();
}

void ULxPlayerInteractionProbeComponent::ToggleTimeAcceleration()
{
	if (IsResting()) ServerToggleTimeAcceleration();
}

void ULxPlayerInteractionProbeComponent::ServerToggleTimeAcceleration_Implementation()
{
	if (!IsValid(ActiveSeat)) return;
	if (auto* Clock = GetWorldClock(); Clock && Clock->SetRestTimeAcceleration(this, !bTimeAccelerated))
	{
		bTimeAccelerated = !bTimeAccelerated;
		GetOwner()->ForceNetUpdate();
		OnRep_TimeAccelerated();
	}
}

void ULxPlayerInteractionProbeComponent::OnRep_ActiveSeat()
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (auto* Data = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Data->ApplyRestState(ActiveSeat, StandingTransform);
	if (IsValid(ActiveSeat) && !bHasAppliedPose)
	{
		bHasAppliedPose = true;
		const auto WidgetClass = ActiveSeat->RestWidgetClass;
		if (auto* Controller = Cast<APlayerController>(Player->GetController());
			Controller && Controller->GetLocalPlayer() && WidgetClass)
		{
			RestWidget = CreateWidget<ULxRestWidget>(Controller, WidgetClass);
			if (RestWidget)
			{
				RestWidget->SetRestData(Player->FindComponentByClass<ULxCharacterDataTransactionComponent>());
				RestWidget->AddToPlayerScreen(10);
			}
		}
	}
	else if (!ActiveSeat && bHasAppliedPose)
	{
		bHasAppliedPose = false;
		if (RestWidget) RestWidget->RemoveFromParent();
		RestWidget = nullptr;
	}
	if (Player->IsLocallyControlled())
		if (auto* Interaction = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Interaction->RefreshInteractionOptions();
}

void ULxPlayerInteractionProbeComponent::OnRep_TimeAccelerated()
{
	if (RestWidget) RestWidget->RefreshRestStatus();
}

ULxWorldInfoManager* ULxPlayerInteractionProbeComponent::GetWorldClock() const
{
	const auto* Systems = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	return Systems ? Systems->GetWorldInfoManager() : nullptr;
}
