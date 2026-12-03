#include "LxAICharacterInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"

TSharedRef<SWidget> ULxAICharacterInfoWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		DefaultHealthBar = WidgetTree->ConstructWidget<UProgressBar>();
		DefaultHealthBar->SetFillColorAndOpacity(FLinearColor(FColor(213, 57, 63)));
		DefaultHealthBar->SetPercent(CurrentHealthPercent);
		WidgetTree->RootWidget = DefaultHealthBar;
	}
	return Super::RebuildWidget();
}

void ULxAICharacterInfoWidget::SetHealthOnly()
{
	bHealthOnly = true;
	if (WidgetTree)
	{
		if (USizeBox* Frame = Cast<USizeBox>(WidgetTree->RootWidget)) Frame->ClearHeightOverride();
		WidgetTree->ForEachWidget([](UWidget* Widget)
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Widget)) Text->SetVisibility(ESlateVisibility::Collapsed);
			if (UBorder* Border = Cast<UBorder>(Widget)) Border->SetBrushColor(FLinearColor::Transparent);
		});
	}
}

void ULxAICharacterInfoWidget::UpdateAIBehaviorText(const FString& InBehaviorText)
{
	if (!bHealthOnly) OnAIBehaviorTextUpdated(InBehaviorText);
}

void ULxAICharacterInfoWidget::UpdateAIHealthPercent(const float InHealthPercent)
{
	CurrentHealthPercent = FMath::Clamp(InHealthPercent, 0.00f, 1.00f);
	if (DefaultHealthBar) DefaultHealthBar->SetPercent(CurrentHealthPercent);
	OnAIHealthPercentUpdated(CurrentHealthPercent);
}

void ULxAICharacterInfoWidget::ShowAIReceivedDamageText(const FString& InDamageText)
{
	if (!bHealthOnly) OnAIReceivedDamageText(InDamageText);
}
