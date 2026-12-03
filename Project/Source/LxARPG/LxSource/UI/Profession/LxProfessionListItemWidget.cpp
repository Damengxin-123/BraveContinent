#include "LxProfessionListItemWidget.h"

#include "Input/Reply.h"
#include "InputCoreTypes.h"
#include "LxProfessionUIData.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/RichTextBlock.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxProfessionDefinition.h"

void ULxProfessionListItemWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshProfessionListItemPresentation();
}

void ULxProfessionListItemWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	ProfessionListItemData = Cast<ULxProfessionListItemUIData>(ListItemObject);
	OnProfessionListItemUpdated(ProfessionListItemData);
	RefreshProfessionListItemPresentation();
}

void ULxProfessionListItemWidget::RefreshProfessionListItemPresentation()
{
	const ULxProfessionListItemUIData* Data = ProfessionListItemData.Get();
	if (auto* Name = Cast<URichTextBlock>(GetWidgetFromName(TEXT("职业名称"))))
	{
		Name->SetText(Data ? (Data->ProfessionDefinition
			? Data->ProfessionDefinition->GetProfessionBaseInfo().ProfessionName.Text : Data->ProfessionName) : FText::GetEmpty());
	}
	if (auto* Icon = Cast<UImage>(GetWidgetFromName(TEXT("职业图标"))))
	{
		Icon->SetBrushFromTexture(Data ? Data->ProfessionIconTexture.Get() : nullptr);
		Icon->SetVisibility(Data && Data->ProfessionIconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (auto* Level = Cast<UTextBlock>(GetWidgetFromName(TEXT("职业等级"))))
	{
		Level->SetText(FText::Format(NSLOCTEXT("LxProfessionUI", "ProfessionListLevel", "等级 {0} / {1}"),
			FText::AsNumber(Data ? Data->CurrentLevel : 0), FText::AsNumber(Data ? Data->MaxLevel : 0)));
	}
	if (auto* State = Cast<UTextBlock>(GetWidgetFromName(TEXT("职业学习状态"))))
	{
		State->SetColorAndOpacity(Data && Data->bLearned ? LearnedStateColor : UnlearnedStateColor);
		State->SetText(!Data ? FText::GetEmpty() : Data->bLearned
			? NSLOCTEXT("LxProfessionUI", "ProfessionListLearned", "已学习")
			: NSLOCTEXT("LxProfessionUI", "ProfessionListUnlearned", "尚未学习"));
	}
	RefreshSelectedEffect(Data && Data->bSelected);
}

void ULxProfessionListItemWidget::RefreshSelectedEffect(bool bIsSelected)
{
	if (auto* Effect = Cast<UBorder>(GetWidgetFromName(TEXT("选中效果"))))
		Effect->SetVisibility(bIsSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void ULxProfessionListItemWidget::NativeOnItemSelectionChanged(bool bIsSelected)
{
	IUserObjectListEntry::NativeOnItemSelectionChanged(bIsSelected);
	OnProfessionListItemSelectedStateUpdated(ProfessionListItemData, bIsSelected);
	RefreshSelectedEffect(bIsSelected);
}

void ULxProfessionListItemWidget::RequestSelectCurrentProfession()
{
	if (!ProfessionListItemData) return;
	// 数据对象继续负责把选择请求交给职业窗口；重复请求同样刷新当前条目的真实状态。
	ProfessionListItemData->RequestSelectProfession();
	RefreshProfessionListItemPresentation();
}

FReply ULxProfessionListItemWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && ProfessionListItemData != nullptr)
	{
		RequestSelectCurrentProfession();
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}
