#include "LxQuestInteractionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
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
	const ULxCharacterDataTransactionComponent* Data = ResolveTransaction(PlayerInteractionComponent);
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

FText ULxQuestInteractionComponent::GetDeliveryConfirmation() const
{
    FLxQuestNodeDefinition Def;
    if (!GetQuestDefinition(Def) || Def.Goal != ELxQuestGoal::Deliver) return FText::GetEmpty();
    return FText::Format(INVTEXT("任务「{0}」需要{1}，共 {2} 件。确认从背包扣除并提交任务？"), Def.DisplayName, Def.GetGoalLabel(), Def.GoalCount);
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
			const auto* Data = ResolveTransaction(PlayerInteractionComponent);
			if (!Data || !GetQuestDefinition(Def) || (Def.Goal != ELxQuestGoal::Deliver && !Def.RewardItemList.IsEmpty()
				&& !Data->CanAddItemList(Def.RewardItemList))) return false;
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

	ULxCharacterDataTransactionComponent* Transaction =
		ResolveTransaction(PlayerInteractionComponent);
	if (!Transaction)
	{
		return false;
	}

	FLxQuestNodeDefinition Definition;
	if (!GetQuestDefinition(Definition)) return false;
	TArray<int32> ReputationBefore;
	for (int32 Index = 1; Index < int32(ELxReputationFaction::Count); ++Index)
		ReputationBefore.Add(Transaction->GetReputation(static_cast<ELxReputationFaction>(Index)));
	bool bAccepted = false;
	bool bSubmitted = false;
	bool bSucceeded = false;
	if (Transaction->CanAcceptQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId))
	{
		bSucceeded = Transaction->AcceptDialogueQuest(
			QuestConfig.QuestSeriesId, QuestConfig.QuestId);
		bAccepted = bSucceeded;
		if (bSucceeded && QuestConfig.bSubmitDialogueOnAccept)
		{
			if (Definition.Goal == ELxQuestGoal::Dialogue)
				bSubmitted = Transaction->SubmitQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId);
		}
	}
	else if (Transaction->CanSubmitQuest(QuestConfig.QuestSeriesId, QuestConfig.QuestId))
	{
		bSubmitted = bSucceeded = Transaction->SubmitQuest(
			QuestConfig.QuestSeriesId, QuestConfig.QuestId);
	}

	if (bSucceeded)
	{
		if (auto* Controller = PlayerCharacter ? Cast<ALxPlayerController>(PlayerCharacter->GetController()) : nullptr)
		{
			TArray<FText> Lines;
			Lines.Add(Definition.DisplayName);
			if (bSubmitted)
			{
				Lines.Add(INVTEXT("获得奖励"));
				for (const FLxItemQuote& Reward : Definition.RewardItemList)
				{
					const auto* Info = LxItemConfig::GetItemData(Reward.ItemIDTag);
					const FText Name = Info ? Info->ItemDisplayName : FText::FromName(Reward.ItemIDTag.GetTagLeafName());
					Lines.Add(FText::Format(INVTEXT("{0} × {1}"), Name, Reward.ItemCount));
				}
				if (Definition.CombatExperience > 0) Lines.Add(FText::Format(INVTEXT("战斗经验 +{0}"), Definition.CombatExperience));
				if (Definition.RewardProfession.IsValid()) Lines.Add(FText::Format(INVTEXT("职业　{0}"), FText::FromName(Definition.RewardProfession.GetTagLeafName())));
				for (int32 Index = 0; Index < ReputationBefore.Num(); ++Index)
				{
					const auto Faction = static_cast<ELxReputationFaction>(Index + 1);
					const int32 Gain = Transaction->GetReputation(Faction) - ReputationBefore[Index];
					if (Gain > 0) Lines.Add(FText::Format(INVTEXT("{0}声望 +{1}"), StaticEnum<ELxReputationFaction>()->GetDisplayNameTextByValue(Index+1), Gain));
				}
				if (Lines.Num() == 2) Lines.Last() = INVTEXT("本次任务无额外奖励");
			}
			else if (!Definition.QuestContent.IsEmpty()) Lines.Add(Definition.QuestContent);
			const FText Title = bSubmitted ? (bAccepted ? INVTEXT("任务已接取并完成") : INVTEXT("任务已完成")) : INVTEXT("已接取任务");
			Controller->ClientShowQuestNotice(Title, FText::Join(INVTEXT("\n"), Lines));
		}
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

ULxCharacterDataTransactionComponent* ULxQuestInteractionComponent::ResolveTransaction(
	const ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	ALxBaseCharacter* PlayerCharacter = PlayerInteractionComponent
		? Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner())
		: nullptr;
	return PlayerCharacter ? PlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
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
