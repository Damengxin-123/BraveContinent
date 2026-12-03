#include "LxQuestSummaryWidget.h"

#include "LxQuestSummaryViewData.h"

void ULxQuestSummaryWidget::RefreshQuestDisplay()
{
	SummaryItems.Reset();
	for (const FLxQuestDetailViewData& Detail : ReadQuestDetails())
	{
		if (Detail.Progress.State != ELxQuestRuntimeState::ReadyToSubmit && Detail.Progress.State != ELxQuestRuntimeState::InProgress)
		{
			continue;
		}
		ULxQuestSummaryViewData* Item = NewObject<ULxQuestSummaryViewData>(this);
		Item->QuestName = Detail.Definition.DisplayName;
		if (Detail.Progress.QuestId.GetTagName() == TEXT("任务.海岸巡行.巡行名册"))
			Item->QuestName = NSLOCTEXT("Coast", "IntroHint", "巡行名册 · 进城找村长");
		if (Detail.Definition.Goal != ELxQuestGoal::Dialogue)
		{
			Item->QuestName = FText::Format(NSLOCTEXT("LxQuestUI", "SummaryProgress", "{0}  {1}/{2}"),
				Item->QuestName, Detail.Progress.GoalProgress, Detail.Definition.GoalCount);
		}
		Item->State = Detail.Progress.State;
		SummaryItems.Add(Item);
	}
	const TArray<ULxQuestSummaryViewData*> Snapshot = SummaryItems;
	OnQuestSummaryUpdated(Snapshot);
}
