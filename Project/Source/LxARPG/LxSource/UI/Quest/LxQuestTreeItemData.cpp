#include "LxQuestTreeItemData.h"

#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"

namespace LxQuestTreeDataPrivate
{
	/** 缺少可视化名称时仍以标签末段保留可读身份，不伪造任务内容。 */
	FText LeafName(FGameplayTag Tag)
	{
		const FString Value = Tag.ToString();
		int32 Separator = INDEX_NONE;
		Value.FindLastChar(TEXT('.'), Separator);
		return FText::FromString(Value.Mid(Separator + 1));
	}
	/** 创建单个叶项，并关联已有记录；未接取的静态节点没有旧列表下标。 */
	ULxQuestTreeItemData* MakeLeaf(UObject* Owner, FGameplayTag SeriesId, const FLxQuestNodeDefinition& Definition,
		const TArray<FLxQuestDetailViewData>& Details)
	{
		auto* Item = NewObject<ULxQuestTreeItemData>(Owner);
		Item->QuestSeriesId = SeriesId;
		Item->QuestId = Definition.QuestId;
		Item->DetailIndex = Details.IndexOfByPredicate([SeriesId, &Definition](const FLxQuestDetailViewData& Detail)
		{ return Detail.Progress.QuestSeriesId == SeriesId && Detail.Progress.QuestId == Definition.QuestId; });
		if (Details.IsValidIndex(Item->DetailIndex)) Item->DetailSnapshot = Details[Item->DetailIndex];
		else
		{
			Item->DetailSnapshot.Progress.QuestSeriesId = SeriesId;
			Item->DetailSnapshot.Progress.QuestId = Definition.QuestId;
		}
		Item->QuestName = Definition.DisplayName.IsEmpty() ? LeafName(Definition.QuestId) : Definition.DisplayName;
		Item->State = Item->DetailSnapshot.Progress.State;
		Item->DetailSnapshot.Definition = Definition;
		if (Item->DetailSnapshot.Definition.DisplayName.IsEmpty()) Item->DetailSnapshot.Definition.DisplayName = Item->QuestName;
		Item->TotalCount = 1;
		Item->CompletedCount = Item->State == ELxQuestRuntimeState::Completed ? 1 : 0;
		return Item;
	}
}

void ULxQuestTreeItemData::TriggerItem()
{
	OnItemTriggered.ExecuteIfBound(this);
}

int32 LxQuestTreeData::StatePriority(ELxQuestRuntimeState State)
{
	switch (State)
	{
	case ELxQuestRuntimeState::ReadyToSubmit: return 0;
	case ELxQuestRuntimeState::InProgress: return 1;
	case ELxQuestRuntimeState::Completed: return 2;
	default: return 3;
	}
}

void LxQuestTreeData::Build(UObject* Owner, const TArray<FLxQuestDetailViewData>& Details,
	ULxQuestStaticDataModule* StaticData, TArray<ULxQuestTreeItemData*>& OutRoots)
{
	using namespace LxQuestTreeDataPrivate;
	OutRoots.Reset();
	TArray<FGameplayTag> SeriesIds;
	for (const auto& Detail : Details)
		if (Detail.Progress.State != ELxQuestRuntimeState::NotAccepted && Detail.Progress.QuestSeriesId.IsValid())
			SeriesIds.AddUnique(Detail.Progress.QuestSeriesId);
	for (FGameplayTag SeriesId : SeriesIds)
	{
		ULxQuestSeriesAsset* Series = StaticData ? StaticData->LoadQuestSeries(SeriesId) : nullptr;
		TArray<ULxQuestTreeItemData*> Leaves;
		TSet<FGameplayTag> Seen;
		if (Series) for (const FLxQuestNodeDefinition& Definition : Series->GetQuestNodes())
		{
			if (!Definition.QuestId.IsValid() || Seen.Contains(Definition.QuestId)) continue;
			Seen.Add(Definition.QuestId);
			auto* Leaf = MakeLeaf(Owner, SeriesId, Definition, Details);
			Leaf->DetailSnapshot.bHasDefinition = true;
			Leaves.Add(Leaf);
		}
		// 静态配置移除的历史任务仍须显示其角色记录，不因配置变更而悄悄丢失。
		for (const auto& Detail : Details)
		{
			if (Detail.Progress.QuestSeriesId != SeriesId || Detail.Progress.State == ELxQuestRuntimeState::NotAccepted || Seen.Contains(Detail.Progress.QuestId)) continue;
			Seen.Add(Detail.Progress.QuestId);
			FLxQuestNodeDefinition Definition = Detail.Definition;
			Definition.QuestId = Detail.Progress.QuestId;
			Leaves.Add(MakeLeaf(Owner, SeriesId, Definition, Details));
		}
		// 未接取的节点不属于当前角色任务上下文，排在已推进的完成记录之后；同状态保持资产顺序。
		Leaves.StableSort([](const ULxQuestTreeItemData& A, const ULxQuestTreeItemData& B)
		{ return StatePriority(A.State) < StatePriority(B.State); });
		if (Leaves.Num() == 1) { OutRoots.Add(Leaves[0]); continue; }
		if (Leaves.IsEmpty()) continue;
		auto* Root = NewObject<ULxQuestTreeItemData>(Owner);
		Root->QuestSeriesId = SeriesId;
		Root->QuestName = LeafName(SeriesId);
		Root->bIsSeries = true;
		// UTreeView 不会自动缩进自定义行；仅多节点系列的子任务需要向右缩进一级。
		for (auto* Leaf : Leaves) Leaf->Depth = 1;
		Leaves.Last()->bLastInSeries = true;
		Root->Children = Leaves;
		Root->TotalCount = Leaves.Num();
		Root->State = ELxQuestRuntimeState::Completed;
		for (const auto* Leaf : Leaves)
		{
			Root->CompletedCount += Leaf->CompletedCount;
			if (Leaf->State == ELxQuestRuntimeState::ReadyToSubmit) Root->State = ELxQuestRuntimeState::ReadyToSubmit;
			else if (Root->State != ELxQuestRuntimeState::ReadyToSubmit && Leaf->State != ELxQuestRuntimeState::Completed)
				Root->State = ELxQuestRuntimeState::InProgress;
		}
		OutRoots.Add(Root);
	}
	OutRoots.StableSort([](const ULxQuestTreeItemData& A, const ULxQuestTreeItemData& B)
	{ return StatePriority(A.State) < StatePriority(B.State); });
}

ULxQuestTreeItemData* LxQuestTreeData::FindQuest(const TArray<ULxQuestTreeItemData*>& Roots, FGameplayTag SeriesId, FGameplayTag QuestId)
{
	for (auto* Root : Roots)
	{
		if (!Root || Root->QuestSeriesId != SeriesId) continue;
		if (!Root->bIsSeries && Root->QuestId == QuestId) return Root;
		for (auto* Child : Root->Children) if (Child && Child->QuestId == QuestId) return Child;
	}
	return nullptr;
}
