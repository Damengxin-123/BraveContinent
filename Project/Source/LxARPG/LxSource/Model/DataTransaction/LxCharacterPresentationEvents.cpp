#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"

void ULxCharacterDataTransactionComponent::BindPresentationEvents()
{
	OnCharacterDamageReceived.AddUniqueDynamic(this, &ThisClass::HandleCharacterDamageReceived);
	if (ALxBaseCharacter* OwnerCharacter = GetCharacterOwner())
	{
		OwnerCharacter->ReceiveControllerChangedDelegate.RemoveDynamic(this,
			&ULxCharacterDataTransactionComponent::HandleOwnerControllerChanged);
		OwnerCharacter->ReceiveControllerChangedDelegate.AddDynamic(this,
			&ULxCharacterDataTransactionComponent::HandleOwnerControllerChanged);
		BindAIControllerActionEvent(Cast<ALxAIController>(OwnerCharacter->GetController()));
	}
}

void ULxCharacterDataTransactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ALxBaseCharacter* OwnerCharacter = GetCharacterOwner())
	{
		OwnerCharacter->ReceiveControllerChangedDelegate.RemoveDynamic(this,
			&ULxCharacterDataTransactionComponent::HandleOwnerControllerChanged);
	}
	OnCharacterDamageReceived.RemoveAll(this);
	BindAIControllerActionEvent(nullptr);
	Super::EndPlay(EndPlayReason);
}

FString ULxCharacterDataTransactionComponent::GetCurrentAIBehaviorText() const
{
	const ALxAIController* AIController = BoundAIController.Get();
	return AIController && AIController->GetCurrentBehaviorActionNodeId().IsValid()
		? ConvertAIActionToString(AIController->GetCurrentBehaviorAction()) : TEXT("无");
}

FString ULxCharacterDataTransactionComponent::ConvertAIActionToString(const ELxAIBehaviorAction InActionType)
{
	return ULxAIBehaviorTreeAsset::GetActionLabel(InActionType).ToString();
}

void ULxCharacterDataTransactionComponent::BindAIControllerActionEvent(ALxAIController* InAIController)
{
	if (BoundAIController)
	{
		BoundAIController->OnAIBehaviorActionChanged.RemoveAll(this);
	}
	BoundAIController = InAIController;
	if (BoundAIController)
	{
		BoundAIController->OnAIBehaviorActionChanged.AddUObject(this, &ULxCharacterDataTransactionComponent::HandleAIActionChanged);
		OnTestAIBehaviorTextOutput.Broadcast(GetCurrentAIBehaviorText());
	}
}

void ULxCharacterDataTransactionComponent::HandleCharacterDamageReceived(const FLxDamageReceiveResult& InDamageReceiveResult, AActor* InAttackerActor)
{
	const float FinalDamageValue = InDamageReceiveResult.GetTotalDamageValue();
	OnTestReceivedDamageValueOutput.Broadcast(FinalDamageValue);
}

void ULxCharacterDataTransactionComponent::HandleOwnerControllerChanged(APawn*, AController*, AController* InNewController)
{
	BindAIControllerActionEvent(Cast<ALxAIController>(InNewController));
}

void ULxCharacterDataTransactionComponent::HandleAIActionChanged(const ELxAIBehaviorAction)
{
	OnTestAIBehaviorTextOutput.Broadcast(GetCurrentAIBehaviorText());
}
