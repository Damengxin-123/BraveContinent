#include "LxManagedControlModules.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

bool ULxManagedFlightModule::StartFlight(const FLxCharacterFlightConfig& Config, UObject* Source)
{
	ACharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || !IsValid(Source) || !Config.IsValid()) return false;

	auto* Movement = Character->GetCharacterMovement();
	if (!Manager()->IsAlive() || !Movement || Movement->MovementMode == MOVE_None) return false;
	if (IsFlying()) return IsOwnedBy(Source);
	FlightSource = Source;
	FlightState.Config = Config.Normalized();
	FlightState.bActive = true;
	OnRep_FlightState();
	Character->ForceNetUpdate();
	return true;
}

void ULxManagedFlightModule::StopFlight(UObject* Source)
{
	ACharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || !IsFlying()
		|| (Source && FlightSource.Get() != Source)) return;
	FlightSource.Reset();
	FlightState.bActive = false;
	OnRep_FlightState();
	Character->ForceNetUpdate();
}

bool ULxManagedFlightModule::IsOwnedBy(const UObject* Source) const
{
	return IsFlying() && FlightSource.Get() == Source;
}

void ULxManagedFlightModule::TickModule()
{
	const ACharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || !IsFlying()) return;

	if (!FlightSource.IsValid() || !Manager()->IsAlive()
		|| !Character->GetCharacterMovement() || !Character->GetCharacterMovement()->IsFlying()) StopFlight();
}

void ULxManagedFlightModule::ApplyState(const FLxCharacterFlightState& State)
{
	ACharacter* Character = GetCharacterOwner();
	auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement) return;
	if (State.bActive)
	{
		if (!bApplied)
		{
			SavedFlySpeed = Movement->MaxFlySpeed;
			SavedAcceleration = Movement->MaxAcceleration;
			SavedBraking = Movement->BrakingDecelerationFlying;
			Character->StopJumping();
			Movement->StopMovementImmediately();
		}
		bApplied = true;
		Movement->MaxFlySpeed = State.Config.Speed * 100.00f;
		Movement->MaxAcceleration = State.Config.Acceleration * 100.00f;
		Movement->BrakingDecelerationFlying = State.Config.Braking * 100.00f;
		Movement->SetMovementMode(MOVE_Flying);
	}
	else if (bApplied)
	{
		bApplied = false;
		Movement->MaxFlySpeed = SavedFlySpeed;
		Movement->MaxAcceleration = SavedAcceleration;
		Movement->BrakingDecelerationFlying = SavedBraking;
		// 空中关闭后由引擎下落检测恢复行走；不覆盖死亡或游泳等外部模式。
		if (Movement->IsFlying()) Movement->SetMovementMode(MOVE_Falling);
	}
}

void ULxManagedFlightModule::ShutdownModule()
{
	StopFlight();
	ApplyState(FLxCharacterFlightState());
	FlightSource.Reset();
	FlightState = {};
}

void ULxManagedFlightModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedFlightModule, FlightState);
}

void ULxManagedFlightModule::OnRep_FlightState()
{
	if (!Manager() || !Manager()->bInitialized) return;
	ApplyState(FlightState);
	if (auto* T = Transaction()) T->RefreshBaseBehaviorState();
	if (auto* T = Transaction()) T->OnFlightStateChanged.Broadcast(IsFlying());
}
