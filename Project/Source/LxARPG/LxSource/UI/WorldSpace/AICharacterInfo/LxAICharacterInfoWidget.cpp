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

void ULxAICharacterInfoWidget::SetFriendlyHealthBar(bool bFriendly)
{
	if (bFriendly == OriginalFillTint.IsSet()) return;
	UProgressBar* Bar = DefaultHealthBar.Get();
	if (!Bar) Bar = Cast<UProgressBar>(GetWidgetFromName(TEXT("生命值进度条")));
	if (!Bar) return;

	FProgressBarStyle Style = Bar->GetWidgetStyle();
	if (bFriendly)
	{
		OriginalFillTint = Style.FillImage.TintColor;
		OriginalFillColor = Bar->GetFillColorAndOpacity();
		// 蓝图血条的画刷自带红色，先去掉染色，再应用友方绿。
		Style.FillImage.TintColor = FLinearColor::White;
		Bar->SetFillColorAndOpacity(FLinearColor(FColor(54, 201, 93)));
	}
	else
	{
		Style.FillImage.TintColor = OriginalFillTint.GetValue();
		OriginalFillTint.Reset();
		Bar->SetFillColorAndOpacity(OriginalFillColor);
	}
	Bar->SetWidgetStyle(Style);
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
