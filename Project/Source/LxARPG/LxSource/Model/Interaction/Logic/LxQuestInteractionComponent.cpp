#include "LxQuestInteractionComponent.h"

#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/StaticDataSystem/LxGlobalStaticDataManager.h"
#include "Net/UnrealNetwork.h"

ULxQuestInteractionComponent::ULxQuestInteractionComponent()
{
	InteractionActionType = ELxInteractionActionType::Quest;
	bOpenFunctionUI = false;
}

void ULxQuestInteractionComponent::ApplyConfig(const FLxQuestInteractionConfig& InConfig)
{
	QuestConfig = InConfig;
}

FText ULxQuestInteractionComponent::GetPromptText() const
{
	if (!QuestConfig.bUseQuestDisplayText)
	{
		return Super::GetPromptText();
	}

	FLxQuestNodeDefinition QuestNode;
	if (GetQuestDefinition(QuestNode))
	{
		return QuestNode.DisplayName;
	}
	return FText();
}

bool ULxQuestInteractionComponent::CheckInteractionRequirement_Implementation(
	ULxPlayerInteractionModule* PlayerInteractionComponent) const
{
	return Super::CheckInteractionRequirement_Implementation(PlayerInteractionComponent)
		&& GetQuestHint(PlayerInteractionComponent) != ELxQuestHint::None;
}

ELxQuestHint ULxQuestInteractionComponent::GetQuestHint(const ULxPlayerInteractionModule* PlayerInteractionComponent) const
{
	const ULxCharacterDataTransferComponent* Data = ResolveDataTransferComponent(PlayerInteractionComponent);
	FLxQuestNodeDefinition QuestNode;
	if (!Data || !GetQuestDefinition(QuestNode))
	{
		return ELxQuestHint::None;
	}

	const ELxQuestRuntimeState State = Data->GetQuestState(QuestConfig.QuestSeriesId, QuestConfig.QuestId);
	return LxQuestHint::FromState(State, State == ELxQuestRuntimeState::NotAccepted
		&& Data->CanAcceptQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId));
}

FText ULxQuestInteractionComponent::GetInProgressDialogue() const
{
	if (!QuestConfig.InProgressDialogue.IsEmpty()) return QuestConfig.InProgressDialogue;

	FLxQuestNodeDefinition QuestNode;
	if (GetQuestDefinition(QuestNode))
	{
		if (!QuestNode.QuestContent.IsEmpty()) return QuestNode.QuestContent;
		if (!QuestNode.DisplayDescription.IsEmpty()) return QuestNode.DisplayDescription;
	}
	return NSLOCTEXT("LxQuestInteraction", "DefaultQuestHelp", "请查看任务日志，完成目标后再来找我。");
}

bool ULxQuestInteractionComponent::ExecuteInteraction_Implementation(
	ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	const ELxQuestHint Hint = GetQuestHint(PlayerInteractionComponent);
	if ((Hint != ELxQuestHint::Available && Hint != ELxQuestHint::ReadyToSubmit)
		|| !Super::ExecuteInteraction_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	AActor* InteractionOwner = GetOwner();
	const ALxBaseCharacter* PlayerCharacter = PlayerInteractionComponent
		? Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner())
		: nullptr;
	if (InteractionOwner && !InteractionOwner->HasAuthority())
	{
		// 本地先提示容量不足，最终奖励由主机再次整批检查。
		if (Hint == ELxQuestHint::ReadyToSubmit)
		{
			FLxQuestNodeDefinition Def;
			const auto* Data = ResolveDataTransferComponent(PlayerInteractionComponent);
			if (!Data || !GetQuestDefinition(Def) || (!Def.RewardItemList.IsEmpty()
				&& !Data->CanAddItemListToBackpack(Def.RewardItemList))) return false;
		}
		ALxPlayerController* PlayerController = PlayerCharacter
			? Cast<ALxPlayerController>(PlayerCharacter->GetController())
			: nullptr;
		if (!PlayerController)
		{
			return false;
		}

		PlayerController->ServerExecuteQuestInteraction(InteractionOwner, GetRuntimeNodeIndex(), GetInteractionTreeRevision(), Hint);
		return true;
	}

	ULxCharacterDataTransferComponent* DataTransferComponent =
		ResolveDataTransferComponent(PlayerInteractionComponent);
	if (!DataTransferComponent)
	{
		return false;
	}

	bool bSucceeded = false;
	if (DataTransferComponent->CanAcceptQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId))
	{
		bSucceeded = DataTransferComponent->AcceptDialogueQuest(
			QuestConfig.QuestSeriesId, QuestConfig.QuestId);
	}
	else if (DataTransferComponent->CanSubmitQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId))
	{
		bSucceeded = DataTransferComponent->SubmitQuest(
			QuestConfig.QuestSeriesId, QuestConfig.QuestId);
	}

	if (bSucceeded)
	{
		NotifyFeatureDataChanged();
	}
	return bSucceeded;
}

void ULxQuestInteractionComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxQuestInteractionComponent, QuestConfig);
}

ULxCharacterDataTransferComponent* ULxQuestInteractionComponent::ResolveDataTransferComponent(
	const ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	ALxBaseCharacter* PlayerCharacter = PlayerInteractionComponent
		? Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner())
		: nullptr;
	return PlayerCharacter ? PlayerCharacter->GetCharacterDataTransferComponent() : nullptr;
}

bool ULxQuestInteractionComponent::GetQuestDefinition(FLxQuestNodeDefinition& OutQuestNode) const
{
	if (!QuestConfig.IsValid())
	{
		return false;
	}

	ULxGameInstanceSubsystem* GameInstanceSubsystem = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	if (!GameInstanceSubsystem)
	{
		return false;
	}

	ULxGlobalStaticDataManager* GlobalStaticDataManager =
		GameInstanceSubsystem->GetGlobalStaticDataManager();
	ULxQuestStaticDataModule* QuestStaticDataModule = GlobalStaticDataManager
		? GlobalStaticDataManager->GetQuestStaticDataModule()
		: nullptr;
	if (!QuestStaticDataModule || !QuestStaticDataModule->IsInitialized())
	{
		return false;
	}

	return QuestStaticDataModule->GetQuestNode(
		QuestConfig.QuestSeriesId, QuestConfig.QuestId, OutQuestNode);
}
