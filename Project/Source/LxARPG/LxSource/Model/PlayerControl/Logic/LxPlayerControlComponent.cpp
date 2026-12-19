#include "LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "GameFramework/PlayerController.h"

void ULxPlayerControlComponent::Listen(ELxInputActionID Action)
{
	if (Actions.Contains(Action)) return;
	TScriptInterface<ILxInputReceiveInterface> Receiver;
	Receiver.SetObject(this);
	Receiver.SetInterface(this);
	LxInputActionConfig::RegisterInputReceive(Action, Receiver);
	Actions.Add(Action);
}

void ULxPlayerControlComponent::HandleInputValue(ELxInputActionID Action, FLxInputValue Value)
{
	const auto* Pawn = Cast<APawn>(GetOwner());
	const auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (PC && PC->GetLocalPlayer() && Actions.Contains(Action)) OnInput.Broadcast(Action, Value);
}

void ULxPlayerControlComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	for (auto Id : Actions) LxInputActionConfig::UnregisterInputReceive(Id, this);
	Actions.Reset();
	OnInput.Clear();
	Super::EndPlay(Reason);
}
