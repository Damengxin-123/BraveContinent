#include "LxProfessionLearningInteractionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTableConfig.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTreeAsset.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"

ULxProfessionLearningInteractionComponent::ULxProfessionLearningInteractionComponent()
{
	InteractionActionType = ELxInteractionActionType::LearnProfession;
	bOpenFunctionUI = false;
}

FText ULxProfessionLearningInteractionComponent::GetPromptText() const
{
	const FText Prompt = Super::GetPromptText();
	if (!Prompt.IsEmpty()) return Prompt;
	const ULxProfessionTreeAsset* Tree = LxProfessionConfig::GetProfessionTree();
	if (Tree)
		for (const ULxProfessionTreeDefinition* Definition : Tree->Professions)
			if (Definition && Definition->ProfessionID == Profession)
				return FText::Format(NSLOCTEXT("LxProfessionLearning", "Teach", "学习 {0}"), Definition->DisplayName);
	return FText::GetEmpty();
}

bool ULxProfessionLearningInteractionComponent::CheckInteractionRequirement_Implementation(ULxPlayerInteractionModule* Player) const
{
	const ALxPlayerCharacter* Character = Player ? Player->GetPlayerCharacter() : nullptr;
	ULxCharacterDataTransactionComponent* Data = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	FLxProfessionLearnCheckResult Check;
	return Data && Data->CanLearnProfession(Profession, Check);
}

bool ULxProfessionLearningInteractionComponent::ExecuteInteraction_Implementation(ULxPlayerInteractionModule* Player)
{
	if (!Super::ExecuteInteraction_Implementation(Player) || !GetOwner()) return false;
	const ALxPlayerCharacter* Character = Player ? Player->GetPlayerCharacter() : nullptr;
	if (!Character) return false;
	if (GetOwner()->HasAuthority())
	{
		ULxCharacterDataTransactionComponent* Data = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		return Data && Data->LearnProfession(Profession, 1, true, true);
	}
	if (ALxPlayerController* Controller = Cast<ALxPlayerController>(Character->GetController()))
	{
		Controller->ServerLearnProfessionFromNPC(GetOwner(), GetRuntimeNodeIndex(), GetInteractionTreeRevision());
		return true;
	}
	return false;
}
