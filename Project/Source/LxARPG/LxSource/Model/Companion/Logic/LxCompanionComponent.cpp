#include "LxCompanionComponent.h"
#include "LxDriverSeatComponent.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/BehaviorControl/LxCharacterLocomotionComponent.h"
#include "LxSource/Model/Chat/Logic/LxPlayerChatComponent.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Net/UnrealNetwork.h"

ULxCompanionComponent::ULxCompanionComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void ULxCompanionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCompanionComponent, State);
	DOREPLIFETIME_CONDITION(ULxCompanionComponent, Members, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ULxCompanionComponent, SelectedSummon, COND_OwnerOnly);
}

ULxDriverSeatComponent* ULxCompanionComponent::GetDriverSeat() const
{
	return State.Seat;
}

bool ULxCompanionComponent::RequestDrive(ULxDriverSeatComponent* Seat)
{
	auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	if (IsDriving() || !IsValid(Seat) || !Seat->CanDrive(Player)) return false;
	if (!Player->HasAuthority())
	{
		if (!Player->IsLocallyControlled()) return false;
		ServerChangeSeat(Seat, false, State.Serial);
		return true;
	}

	const FVector Start = Player->GetActorLocation();
	if (!Player->AttachToComponent(Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale)) return false;
	State.Location = Start;
	State.Seat = Seat;
	++State.Serial;
	Seat->Acquire(Player);
	OnRep_State();
	Player->ForceNetUpdate();
	return true;
}

bool ULxCompanionComponent::RequestDismount()
{
	if (!IsDriving()) return false;
	if (!GetOwner()->HasAuthority())
	{
		if (!CastChecked<ALxPlayerCharacter>(GetOwner())->IsLocallyControlled()) return false;
		ServerChangeSeat(State.Seat, true, State.Serial);
		return true;
	}
	return Dismount(false);
}

void ULxCompanionComponent::ServerChangeSeat_Implementation(ULxDriverSeatComponent* Seat, bool bExit, uint32 Serial)
{
	if (Serial != State.Serial) return;
	if (!bExit) RequestDrive(Seat);
	else if (State.Seat == Seat) RequestDismount();
}

void ULxCompanionComponent::ForceDismount()
{
	if (GetOwner()->HasAuthority() && IsDriving()) Dismount(true);
}

FTransform ULxCompanionComponent::GetStandingTransform() const
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (!IsDriving()) return Player->GetActorTransform();
	FVector Location = State.Location;
	if (IsValid(State.Seat)) State.Seat->FindExit(Player, Location);
	return FTransform(FRotator(0.00, Player->GetActorRotation().Yaw, 0.00), Location, Player->GetActorScale3D());
}

bool ULxCompanionComponent::Dismount(bool bForced)
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	ULxDriverSeatComponent* Previous = State.Seat;
	FVector Exit = State.Location;
	if (!Previous->FindExit(Player, Exit) && !bForced)
	{
		ClientExitBlocked();
		return false;
	}

	State.Location = Exit;
	State.Yaw = Player->GetActorRotation().Yaw;
	State.Seat = nullptr;
	++State.Serial;
	Previous->Release();
	OnRep_State();
	Player->ForceNetUpdate();
	return true;
}

void ULxCompanionComponent::ClientExitBlocked_Implementation()
{
	auto* Controller = Cast<APlayerController>(CastChecked<ALxPlayerCharacter>(GetOwner())->GetController());
	if (!Controller) return;
	const FText Message = NSLOCTEXT("LxDriving", "NoExit", "附近没有安全的落脚点，请移到空旷处。");
	if (auto* Chat = Controller->FindComponentByClass<ULxPlayerChatComponent>()) Chat->AddLocalSystemMessage(Message);
	else Controller->ClientMessage(Message.ToString());
}

void ULxCompanionComponent::OnRep_State()
{
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	auto* Move = Player->GetCharacterMovement();
	PendingInput = DriveInput = FVector2D::ZeroVector;
	LastInputTime = -1.00;
	if (IsValid(State.Seat))
	{
		if (!bLocked)
		{
			bHadCollision = Player->GetActorEnableCollision();
			bMovementTick = Move->IsComponentTickEnabled();
			bControllerPitch = Player->bUseControllerRotationPitch;
			bControllerYaw = Player->bUseControllerRotationYaw;
			bControllerRoll = Player->bUseControllerRotationRoll;
			GroundMode = Move->MovementMode == MOVE_NavWalking ? MOVE_NavWalking : MOVE_Walking;
			bLocked = true;
		}
		Player->StopJumping();
		Player->bUseControllerRotationPitch = Player->bUseControllerRotationYaw = Player->bUseControllerRotationRoll = false;
		Player->ConsumeMovementInputVector();
		if (auto* Locomotion = Player->GetCharacterLocomotionComponent(); Locomotion && Player->HasAuthority())
			Locomotion->SetSprintRequested(false);
		Move->StopMovementImmediately();
		Move->DisableMovement();
		Move->SetComponentTickEnabled(false);
		Player->SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
		Player->SetActorEnableCollision(false);
		Player->AttachToComponent(State.Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		if (auto* Controller = Player->GetController()) AddTickPrerequisiteActor(Controller);
		SetComponentTickEnabled(Player->HasAuthority() || Player->IsLocallyControlled());
	}
	else if (bLocked)
	{
		bLocked = false;
		SetComponentTickEnabled(false);
		if (auto* Controller = Player->GetController()) RemoveTickPrerequisiteActor(Controller);
		Player->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Player->bUseControllerRotationPitch = bControllerPitch;
		Player->bUseControllerRotationYaw = bControllerYaw;
		Player->bUseControllerRotationRoll = bControllerRoll;
		Player->SetActorLocationAndRotation(State.Location, FRotator(0.00, State.Yaw, 0.00),
			false, nullptr, ETeleportType::TeleportPhysics);
		Player->SetActorEnableCollision(bHadCollision);
		Player->ConsumeMovementInputVector();
		Move->ClearAccumulatedForces();
		Move->SetComponentTickEnabled(bMovementTick);
		if (Player->GetCharacterAttributeComponent()->IsCharacterAlive())
			Move->SetMovementMode(static_cast<EMovementMode>(GroundMode));
	}
	else return;

	if (auto* Interaction = Player->GetPlayerInteractionComponent())
	{
		if (IsDriving() && !Interaction->CanSelectEntranceOption()) Interaction->CancelInteraction();
		Interaction->RefreshEntranceOptions();
	}
	OnDrivingChanged.Broadcast(State.Seat);
}

void ULxCompanionComponent::AddDriveInput(FVector2D Input)
{
	if (IsDriving() && !Input.ContainsNaN()) PendingInput += Input;
}

void ULxCompanionComponent::ServerDriveInput_Implementation(FVector2D Input, float ViewYaw, uint32 Serial)
{
	if (!IsDriving() || Serial != State.Serial || Input.ContainsNaN() || !FMath::IsFinite(ViewYaw)) return;
	DriveInput = FVector2D(FMath::Clamp(Input.X, -1.00, 1.00), FMath::Clamp(Input.Y, -1.00, 1.00));
	DriveYaw = FRotator::NormalizeAxis(ViewYaw);
	LastInputTime = GetWorld()->GetTimeSeconds();
}

void ULxCompanionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	auto* Player = CastChecked<ALxPlayerCharacter>(GetOwner());
	if (!IsDriving()) return;
	if (Player->HasAuthority() && (!Cast<APlayerController>(Player->GetController()) || !State.Seat->IsUsable()
		|| !Player->GetCharacterAttributeComponent()->IsCharacterAlive()))
	{
		ForceDismount();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Player->IsLocallyControlled())
	{
		const FVector2D Input = Player->IsMoveInputIgnored() ? FVector2D::ZeroVector : PendingInput;
		const float Yaw = Player->GetControlRotation().Yaw;
		PendingInput = FVector2D::ZeroVector;
		if (Player->HasAuthority()) ServerDriveInput_Implementation(Input, Yaw, State.Serial);
		else if (Input.IsNearlyZero() != DriveInput.IsNearlyZero()
			|| (!Input.IsNearlyZero() && Now - LastInputTime >= 0.04))
		{
			// 起步、松键立即发送，持续输入按间隔更新。
			ServerDriveInput(Input, Yaw, State.Serial);
			DriveInput = Input;
			LastInputTime = Now;
		}
	}
	if (Player->HasAuthority())
	{
		if (Now - LastInputTime > 0.25 || Player->IsMoveInputIgnored()) DriveInput = FVector2D::ZeroVector;
		State.Seat->Drive(DriveInput, DriveYaw, DeltaTime);
	}
}

void ULxCompanionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ForceDismount();
	ClearParty();
	Super::EndPlay(Reason);
}
