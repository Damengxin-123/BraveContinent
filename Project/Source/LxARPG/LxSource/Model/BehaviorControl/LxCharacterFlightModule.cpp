#include "LxCharacterFlightModule.h"
#include "LxCharacterLocomotionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"

bool FLxCharacterFlightConfig::IsValid() const
{
	return FMath::IsFinite(Speed) && Speed >= 0.01f && Speed <= 10000.00f
		&& FMath::IsFinite(Acceleration) && Acceleration >= 0.01f && Acceleration <= 10000.00f
		&& FMath::IsFinite(Braking) && Braking >= 0.01f && Braking <= 10000.00f;
}

FLxCharacterFlightConfig FLxCharacterFlightConfig::Normalized() const
{
	FLxCharacterFlightConfig Result = *this;
	Result.Speed = FMath::RoundToFloat(Speed * 100.00f) / 100.00f;
	Result.Acceleration = FMath::RoundToFloat(Acceleration * 100.00f) / 100.00f;
	Result.Braking = FMath::RoundToFloat(Braking * 100.00f) / 100.00f;
	return Result;
}

void ULxCharacterFlightModule::InitializeModule(ULxCharacterLocomotionComponent* InOwner)
{
	OwnerComponent = InOwner;
}

ALxBaseCharacter* ULxCharacterFlightModule::GetCharacter() const
{
	return OwnerComponent ? Cast<ALxBaseCharacter>(OwnerComponent->GetOwner()) : nullptr;
}

bool ULxCharacterFlightModule::StartFlight(const FLxCharacterFlightConfig& Config, UObject* Source)
{
	ALxBaseCharacter* Character = GetCharacter();
	if (!Character || !Character->HasAuthority() || !IsValid(Source) || !Config.IsValid()) return false;
	const auto* Attributes = Character->GetCharacterAttributeComponent();
	auto* Movement = Character->GetCharacterMovement();
	if (!Attributes || !Attributes->IsCharacterAlive() || !Movement || Movement->MovementMode == MOVE_None) return false;
	if (OwnerComponent->IsFlying()) return IsOwnedBy(Source);
	FlightSource = Source;
	OwnerComponent->FlightState.Config = Config.Normalized();
	OwnerComponent->FlightState.bActive = true;
	OwnerComponent->OnRep_FlightState();
	Character->ForceNetUpdate();
	return true;
}

void ULxCharacterFlightModule::StopFlight(UObject* Source)
{
	ALxBaseCharacter* Character = GetCharacter();
	if (!Character || !Character->HasAuthority() || !OwnerComponent->IsFlying()
		|| (Source && FlightSource.Get() != Source)) return;
	FlightSource.Reset();
	OwnerComponent->FlightState.bActive = false;
	OwnerComponent->OnRep_FlightState();
	Character->ForceNetUpdate();
}

bool ULxCharacterFlightModule::IsOwnedBy(const UObject* Source) const
{
	return OwnerComponent && OwnerComponent->IsFlying() && FlightSource.Get() == Source;
}

void ULxCharacterFlightModule::TickModule()
{
	const ALxBaseCharacter* Character = GetCharacter();
	if (!Character || !Character->HasAuthority() || !OwnerComponent->IsFlying()) return;
	const auto* Attributes = Character->GetCharacterAttributeComponent();
	if (!FlightSource.IsValid() || !Attributes || !Attributes->IsCharacterAlive()
		|| !Character->GetCharacterMovement()->IsFlying()) StopFlight();
}

void ULxCharacterFlightModule::ApplyState(const FLxCharacterFlightState& State)
{
	ALxBaseCharacter* Character = GetCharacter();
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

void ULxCharacterFlightModule::ShutdownModule()
{
	StopFlight();
	ApplyState(FLxCharacterFlightState());
	FlightSource.Reset();
	OwnerComponent = nullptr;
}
