#include "LxPlayerControlModuleBase.h"

#include "LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

void ULxPlayerControlModuleBase::InitializeModule(ULxPlayerControlComponent* InOwnerComponent)
{
	OwnerComponent = InOwnerComponent;
}

void ULxPlayerControlModuleBase::ShutdownModule()
{
	UnregisterAllInputActionReceives();
	OwnerComponent = nullptr;
}

ALxPlayerCharacter* ULxPlayerControlModuleBase::GetPlayerCharacter() const
{
	return OwnerComponent ? Cast<ALxPlayerCharacter>(OwnerComponent->GetOwner()) : nullptr;
}

AActor* ULxPlayerControlModuleBase::GetOwner() const
{
	return OwnerComponent ? OwnerComponent->GetOwner() : nullptr;
}

UWorld* ULxPlayerControlModuleBase::GetWorld() const
{
	return OwnerComponent ? OwnerComponent->GetWorld() : nullptr;
}

void ULxPlayerControlModuleBase::RegisterInputActionReceive(const ELxInputActionID InInputActionID)
{
	if (InInputActionID == ELxInputActionID::None || RegisteredInputActionIDs.Contains(InInputActionID))
	{
		return;
	}

	if (!OwnerComponent) return;
	if (RegisteredInputActionIDs.IsEmpty())
		OwnerComponent->OnInput.AddUObject(this, &ThisClass::ReceiveControlInput);
	OwnerComponent->Listen(InInputActionID);
	RegisteredInputActionIDs.Add(InInputActionID);
}

void ULxPlayerControlModuleBase::ReceiveControlInput(ELxInputActionID Action, FLxInputValue Value)
{
	if (RegisteredInputActionIDs.Contains(Action)) HandleInputValue(Action, Value);
}

void ULxPlayerControlModuleBase::UnregisterAllInputActionReceives()
{
	if (OwnerComponent) OwnerComponent->OnInput.RemoveAll(this);
	RegisteredInputActionIDs.Reset();
}

void ULxPlayerControlModuleBase::BroadcastModuleDataChanged() const
{
	if (OwnerComponent)
	{
		OwnerComponent->OnDataChange.Broadcast();
	}
}
