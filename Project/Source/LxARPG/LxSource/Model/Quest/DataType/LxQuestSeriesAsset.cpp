#include "LxQuestSeriesAsset.h"

#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#endif

bool FLxQuestNodeDefinition::MatchesItem(FGameplayTag Item) const
{
	const auto* Info = LxItemConfig::GetItemData(Item);
	return GoalItems.ContainsByPredicate([Item, Info](FGameplayTag Target)
	{
		return Item.MatchesTag(Target) || (Info && Info->QuestCategories.HasTag(Target));
	});
}

bool FLxQuestNodeDefinition::MatchesMonster(FGameplayTag Kind) const
{
	return GoalMonsters.ContainsByPredicate([Kind](FGameplayTag Target) { return Kind.MatchesTag(Target); });
}

FText FLxQuestNodeDefinition::GetGoalLabel() const
{
	FText Action;
	switch (Goal)
	{
	case ELxQuestGoal::Deliver: Action = INVTEXT("交付"); break;
	case ELxQuestGoal::MonsterKill: Action = INVTEXT("击杀"); break;
	case ELxQuestGoal::Collect: Action = INVTEXT("持有"); break;
	case ELxQuestGoal::Use: Action = INVTEXT("使用"); break;
	case ELxQuestGoal::Craft: Action = INVTEXT("制作"); break;
	case ELxQuestGoal::Equip: Action = INVTEXT("穿戴"); break;
	case ELxQuestGoal::FieldKill: Action = FText::Format(INVTEXT("击败 {0} 档区域怪物"), FieldTier); break;
	case ELxQuestGoal::EliteKill: Action = FText::Format(INVTEXT("击败 {0} 档区域头目"), FieldTier); break;
	default: return FText::GetEmpty();
	}
	TArray<FText> Names;
	if (Goal != ELxQuestGoal::FieldKill && Goal != ELxQuestGoal::EliteKill)
	{
		for (const FGameplayTag Tag : Goal == ELxQuestGoal::MonsterKill ? GoalMonsters : GoalItems)
		{
			if (!Tag.IsValid()) continue;
			const auto* Info = Goal == ELxQuestGoal::MonsterKill ? nullptr : LxItemConfig::GetItemData(Tag);
			Names.Add(Info && !Info->ItemDisplayName.IsEmpty() ? Info->ItemDisplayName : FText::FromName(Tag.GetTagLeafName()));
		}
	}
	return FText::Format(INVTEXT("{0}{1}"), Action, FText::Join(INVTEXT("或"), Names));
}

FText FLxQuestNodeDefinition::GetGoalCounter(int32 Progress) const
{
	return Goal == ELxQuestGoal::Dialogue ? FText::GetEmpty() : FText::Format(INVTEXT("{0}/{1}"), Progress, GoalCount);
}

FText FLxQuestNodeDefinition::FormatGoalProgress(int32 Progress) const
{
	const FText Label = GetGoalLabel();
	return Label.IsEmpty() ? FText::GetEmpty() : FText::Format(INVTEXT("{0} {1}"), Label, GetGoalCounter(Progress));
}

FPrimaryAssetId ULxQuestSeriesAsset::GetPrimaryAssetId() const
{
	return QuestSeriesId.IsValid()
		? FPrimaryAssetId(FPrimaryAssetType(TEXT("LxQuestSeries")), QuestSeriesId.GetTagName())
		: Super::GetPrimaryAssetId();
}

bool ULxQuestSeriesAsset::GetQuestNode(const FGameplayTag& QuestId, FLxQuestNodeDefinition& OutQuestNode) const
{
	OutQuestNode = FLxQuestNodeDefinition();
	if (const FLxQuestNodeDefinition* QuestNode = FindQuestNode(QuestId))
	{
		OutQuestNode = *QuestNode;
		return true;
	}

	return false;
}

bool ULxQuestSeriesAsset::ContainsQuestNode(const FGameplayTag& QuestId) const
{
	return FindQuestNode(QuestId) != nullptr;
}

bool ULxQuestSeriesAsset::IsQuestIdInSeries(const FGameplayTag& QuestId) const
{
	return QuestSeriesId.IsValid()
		&& QuestId.IsValid()
		&& QuestId != QuestSeriesId
		&& QuestId.MatchesTag(QuestSeriesId);
}

TArray<FGameplayTag> ULxQuestSeriesAsset::GetDirectSuccessorQuestIds(const FGameplayTag& QuestId) const
{
	TArray<FGameplayTag> Result;
	for (const FLxQuestNodeLink& QuestLink : QuestLinks)
	{
		if (QuestLink.FromQuestId == QuestId)
		{
			Result.AddUnique(QuestLink.ToQuestId);
		}
	}
	return Result;
}

TArray<FGameplayTag> ULxQuestSeriesAsset::GetDirectPredecessorQuestIds(const FGameplayTag& QuestId) const
{
	TArray<FGameplayTag> Result;
	for (const FLxQuestNodeLink& QuestLink : QuestLinks)
	{
		if (QuestLink.ToQuestId == QuestId)
		{
			Result.AddUnique(QuestLink.FromQuestId);
		}
	}
	return Result;
}

const FLxQuestNodeDefinition* ULxQuestSeriesAsset::FindQuestNode(const FGameplayTag& QuestId) const
{
	if (!QuestId.IsValid())
	{
		return nullptr;
	}

	return QuestNodes.FindByPredicate([&QuestId](const FLxQuestNodeDefinition& QuestNode)
	{
		return QuestNode.QuestId == QuestId;
	});
}

#if WITH_EDITOR
const FLxQuestNodeDefinition* ULxQuestSeriesAsset::FindQuestNodeByEditorId(const FGuid& EditorNodeId) const
{
	if (!EditorNodeId.IsValid())
	{
		return nullptr;
	}

	return QuestNodes.FindByPredicate([&EditorNodeId](const FLxQuestNodeDefinition& QuestNode)
	{
		return QuestNode.EditorNodeId == EditorNodeId;
	});
}

bool ULxQuestSeriesAsset::ContainsEditorNode(const FGuid& EditorNodeId) const
{
	return FindQuestNodeByEditorId(EditorNodeId) != nullptr;
}

bool ULxQuestSeriesAsset::RepairEditorData()
{
	bool bChanged = false;
	TSet<FGuid> UsedEditorNodeIds;
	TSet<FGameplayTag> UsedQuestIds;
	for (FLxQuestNodeDefinition& QuestNode : QuestNodes)
	{
		if (!QuestNode.EditorNodeId.IsValid()
			&& QuestNode.NodeId_DEPRECATED.IsValid()
			&& !UsedEditorNodeIds.Contains(QuestNode.NodeId_DEPRECATED))
		{
			QuestNode.EditorNodeId = QuestNode.NodeId_DEPRECATED;
			bChanged = true;
		}

		if (!QuestNode.EditorNodeId.IsValid() || UsedEditorNodeIds.Contains(QuestNode.EditorNodeId))
		{
			QuestNode.EditorNodeId = FGuid::NewGuid();
			bChanged = true;
		}
		UsedEditorNodeIds.Add(QuestNode.EditorNodeId);

		if (QuestNode.QuestId.IsValid())
		{
			if (!IsQuestIdInSeries(QuestNode.QuestId) || UsedQuestIds.Contains(QuestNode.QuestId))
			{
				QuestNode.QuestId = FGameplayTag();
				bChanged = true;
			}
			else
			{
				UsedQuestIds.Add(QuestNode.QuestId);
			}
		}
	}
	return bChanged;
}

void ULxQuestSeriesAsset::SetQuestSeriesId(const FGameplayTag& InQuestSeriesId)
{
	QuestSeriesId = InQuestSeriesId;
	for (FLxQuestNodeDefinition& QuestNode : QuestNodes)
	{
		if (QuestNode.QuestId.IsValid() && !IsQuestIdInSeries(QuestNode.QuestId))
		{
			QuestNode.QuestId = FGameplayTag();
		}
	}

	QuestLinks.RemoveAll([this](const FLxQuestNodeLink& QuestLink)
	{
		return !IsQuestIdInSeries(QuestLink.FromQuestId)
			|| !IsQuestIdInSeries(QuestLink.ToQuestId);
	});
}

UEdGraph* ULxQuestSeriesAsset::GetEditorGraph() const
{
#if WITH_EDITORONLY_DATA
	return EditorGraph;
#else
	return nullptr;
#endif
}

void ULxQuestSeriesAsset::SetEditorGraph(UEdGraph* InEditorGraph)
{
#if WITH_EDITORONLY_DATA
	Modify();
	EditorGraph = InEditorGraph;
#endif
}

void ULxQuestSeriesAsset::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	RepairEditorData();

	TSet<FGameplayTag> UsedQuestIds;
	for (FLxQuestNodeDefinition& QuestNode : QuestNodes)
	{
		if (QuestNode.QuestId.IsValid())
		{
			if (!IsQuestIdInSeries(QuestNode.QuestId) || UsedQuestIds.Contains(QuestNode.QuestId))
			{
				QuestNode.QuestId = FGameplayTag();
			}
			else
			{
				UsedQuestIds.Add(QuestNode.QuestId);
			}
		}
	}

	QuestLinks.RemoveAll([this](const FLxQuestNodeLink& QuestLink)
	{
		return !QuestLink.FromQuestId.IsValid()
			|| !QuestLink.ToQuestId.IsValid()
			|| QuestLink.FromQuestId == QuestLink.ToQuestId
			|| !ContainsQuestNode(QuestLink.FromQuestId)
			|| !ContainsQuestNode(QuestLink.ToQuestId);
	});
}
#endif
