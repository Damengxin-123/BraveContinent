#include "LxQuestSummaryWidget.h"

#include "LxQuestSummaryViewData.h"
#include "Components/SizeBox.h"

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
		Item->Objective = Detail.Definition.GetGoalLabel();
		Item->Counter = Detail.Definition.GetGoalCounter(Detail.Progress.GoalProgress);
		if (Detail.Definition.Goal == ELxQuestGoal::Dialogue)
			Item->Objective = Detail.Progress.QuestId.GetTagName() == TEXT("任务.海岸巡行.巡行名册")
				? INVTEXT("进城找村长") : INVTEXT("与任务人物对话");
		Item->State = Detail.Progress.State;
		SummaryItems.Add(Item);
	}
	const TArray<ULxQuestSummaryViewData*> Snapshot = SummaryItems;
	if (auto* Size = Cast<USizeBox>(GetWidgetFromName(TEXT("任务内容尺寸"))))
	{
		// 最多同时展示三行，更多任务沿用列表的滚动浏览。
		Size->SetHeightOverride(64.f * FMath::Min(Snapshot.Num(), 3));
	}
	OnQuestSummaryUpdated(Snapshot);
}
