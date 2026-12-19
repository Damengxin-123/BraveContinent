#include "LxQuestSummaryListItemWidget.h"

#include "LxQuestSummaryViewData.h"
#include "Components/TextBlock.h"

namespace
{
	/** 同步目标、计数及状态，回收时清空所有动态文字。 */
	void RefreshSummaryRow(UUserWidget& Widget, const ULxQuestSummaryViewData* Item)
	{
		if (auto* State = Cast<UTextBlock>(Widget.GetWidgetFromName(TEXT("任务状态"))))
		{
			const bool bReady = Item && Item->State == ELxQuestRuntimeState::ReadyToSubmit;
			State->SetText(!Item ? FText() : bReady ? INVTEXT("可提交") : INVTEXT("进行中"));
			State->SetColorAndOpacity(FLinearColor::FromSRGBColor(bReady ? FColor(96, 148, 93) : FColor(67, 134, 181)));
		}
		if (auto* Label = Cast<UTextBlock>(Widget.GetWidgetFromName(TEXT("摘要目标"))))
			Label->SetText(Item ? Item->Objective : FText());
		if (auto* Count = Cast<UTextBlock>(Widget.GetWidgetFromName(TEXT("摘要进度"))))
			Count->SetText(Item ? Item->Counter : FText());
	}
}

void ULxQuestSummaryListItemWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
	const ULxQuestSummaryViewData* Item = Cast<ULxQuestSummaryViewData>(ListItemObject);
	OnQuestSummaryItemUpdated(Item ? Item->QuestName : FText(), Item ? Item->State : ELxQuestRuntimeState::NotAccepted);
	RefreshSummaryRow(*this, Item);
}

void ULxQuestSummaryListItemWidget::NativeOnEntryReleased()
{
	IUserObjectListEntry::NativeOnEntryReleased();
	OnQuestSummaryItemUpdated(FText(), ELxQuestRuntimeState::NotAccepted);
	RefreshSummaryRow(*this, nullptr);
}
