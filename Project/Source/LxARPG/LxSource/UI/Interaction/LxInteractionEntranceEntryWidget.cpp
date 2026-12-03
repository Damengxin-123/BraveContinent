#include "LxInteractionEntranceEntryWidget.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "InputCoreTypes.h"
#include "LxARPG/LxSource/UI/Option/LxOptionViewData.h"

void ULxInteractionEntranceEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (OptionLabelText && !DefaultLabelColor.IsSet()) DefaultLabelColor = OptionLabelText->GetColorAndOpacity();
	RefreshOptionDisplay();
}

FReply ULxInteractionEntranceEntryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetOptionData())
	{
		TriggerOption();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void ULxInteractionEntranceEntryWidget::RefreshOptionPresentation()
{
	const ULxOptionViewData* Data = GetOptionData();
	const bool bSelected = Data && Data->bSelected;
	const bool bShowKey = Data && Data->bShowTriggerKey && bSelected && !Data->TriggerKeyText.IsEmpty();
	if (OptionLabelText)
	{
		OptionLabelText->SetText(Data ? Data->OptionText : FText::GetEmpty());
		if (!DefaultLabelColor.IsSet()) DefaultLabelColor = OptionLabelText->GetColorAndOpacity();
		FSlateColor Color = DefaultLabelColor.GetValue();
		// 深色正文对应浅色版式，强调色也使用深色，避免金色文字在浅底上失去对比度。
		const bool bLightLayout = Color.IsColorSpecified() && Color.GetSpecifiedColor().GetLuminance() < 0.25f;
		switch (Data ? Data->Emphasis : ELxInteractionEmphasis::None)
		{
		case ELxInteractionEmphasis::Item:
			Color = FSlateColor(FLinearColor::FromSRGBColor(bLightLayout ? FColor(130, 72, 17) : FColor(255, 201, 114)));
			break;
		case ELxInteractionEmphasis::Event:
			Color = FSlateColor(FLinearColor::FromSRGBColor(bLightLayout ? FColor(18, 90, 99) : FColor(113, 216, 222)));
			break;
		case ELxInteractionEmphasis::Profession:
			Color = FSlateColor(FLinearColor::FromSRGBColor(bLightLayout ? FColor(98, 56, 133) : FColor(208, 177, 255)));
			break;
		default: break;
		}
		OptionLabelText->SetColorAndOpacity(Color);
	}
	if (OptionSelectionBorder) OptionSelectionBorder->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (OptionKeyText)
	{
		OptionKeyText->SetText(Data ? Data->TriggerKeyText : FText::GetEmpty());
		OptionKeyText->SetVisibility(bShowKey ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (OptionKeyBorder) OptionKeyBorder->SetVisibility(bShowKey ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (OptionIconImage)
	{
		UTexture2D* IconTexture = Data ? Data->OptionIcon.LoadSynchronous() : nullptr;
		OptionIconImage->SetBrushFromTexture(IconTexture);
		// 缺失图标或回收条目时保留图标栏位置，避免名称横向跳动。
		OptionIconImage->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}
