#include "LxQuestTreeEntryWidget.h"

#include "LxQuestTreeItemData.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"

void ULxQuestTreeEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("任务条目按钮"))))
		Button->OnClicked.AddUniqueDynamic(this, &ULxQuestTreeEntryWidget::TriggerQuestTreeItem);
	RefreshQuestTreeItem();
}

void ULxQuestTreeEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);
	ItemData = Cast<ULxQuestTreeItemData>(ListItemObject);
	RefreshQuestTreeItem();
}

void ULxQuestTreeEntryWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
	IUserObjectListEntry::NativeOnItemSelectionChanged(bIsSelected);
	RefreshQuestTreeItem();
}

void ULxQuestTreeEntryWidget::NativeOnItemExpansionChanged(bool bIsExpanded)
{
	IUserObjectListEntry::NativeOnItemExpansionChanged(bIsExpanded);
	if (ItemData) ItemData->bExpanded = bIsExpanded;
	RefreshQuestTreeItem();
}

void ULxQuestTreeEntryWidget::NativeOnEntryReleased()
{
	IUserObjectListEntry::NativeOnEntryReleased();
	ItemData = nullptr;
	RefreshQuestTreeItem();
}

void ULxQuestTreeEntryWidget::TriggerQuestTreeItem()
{
	if (ItemData) ItemData->TriggerItem();
}

void ULxQuestTreeEntryWidget::RefreshQuestTreeItem()
{
	OnQuestTreeItemUpdated(ItemData);
	if (auto* Indentation = Cast<USizeBox>(GetWidgetFromName(TEXT("任务树缩进"))))
	{
		// 行会在根项与子任务之间复用，空数据必须归零，避免继承上一条目的缩进。
		Indentation->SetWidthOverride(ItemData ? FMath::Max(0, ItemData->Depth) * FMath::Max(0.f, DepthIndentation) : 0.f);
	}
	const auto SetText = [this](const TCHAR* Name, const FText& Value)
	{ if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(Value); };
	SetText(TEXT("任务名称"), ItemData ? ItemData->QuestName : FText::GetEmpty());
	FText State;
	FLinearColor Color = NotAcceptedStateColor;
	if (ItemData)
	{
		switch (ItemData->State)
		{
		case ELxQuestRuntimeState::ReadyToSubmit: State = NSLOCTEXT("LxQuestTree", "Ready", "可提交"); Color = ReadyStateColor; break;
		case ELxQuestRuntimeState::InProgress: State = NSLOCTEXT("LxQuestTree", "InProgress", "进行中"); Color = ProgressStateColor; break;
		case ELxQuestRuntimeState::Completed: State = NSLOCTEXT("LxQuestTree", "Completed", "已完成"); Color = CompletedStateColor; break;
		default: State = NSLOCTEXT("LxQuestTree", "NotAccepted", "未接取"); break;
		}
	}
	SetText(TEXT("任务状态"), ItemData && !ItemData->bIsSeries ? State : FText());
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("任务状态")))) Text->SetColorAndOpacity(Color);
	SetText(TEXT("系列进度"), ItemData && ItemData->bIsSeries
		? FText::Format(NSLOCTEXT("LxQuestTree", "SeriesCounter", "{0} / {1}"), FText::AsNumber(ItemData->CompletedCount), FText::AsNumber(ItemData->TotalCount)) : FText::GetEmpty());
	SetText(TEXT("展开标记"), ItemData && ItemData->bIsSeries ? FText::FromString(ItemData->bExpanded ? TEXT("▼") : TEXT("▶")) : FText::GetEmpty());
	if (auto* Background = GetWidgetFromName(TEXT("树项背景")))
		Background->SetVisibility(ItemData && ItemData->bIsSeries ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Lower = GetWidgetFromName(TEXT("树线下段")))
		Lower->SetRenderOpacity(ItemData && !ItemData->bLastInSeries ? 1.f : 0.f);
	if (auto* Branch = GetWidgetFromName(TEXT("子任务连线")))
		Branch->SetVisibility(ItemData && ItemData->Depth > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Selection = GetWidgetFromName(TEXT("任务选中底色")))
		Selection->SetVisibility(ItemData && ItemData->bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (auto* Dot = Cast<UBorder>(GetWidgetFromName(TEXT("任务状态色点"))))
	{
		Dot->SetBrushColor(Color);
		Dot->SetVisibility(ItemData ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (auto* Icon = Cast<UImage>(GetWidgetFromName(TEXT("任务图标"))))
	{
		// 图标资产及图集区域由蓝图保存，运行时仅在回收空行时隐藏，不覆盖真实画刷。
		Icon->SetVisibility(ItemData ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}
