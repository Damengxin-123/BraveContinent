#include "LxRegionTravelWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> ULxRegionTravelWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		auto* Backdrop = WidgetTree->ConstructWidget<UBorder>();
		Backdrop->SetBrush(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		Backdrop->SetBrushColor(FLinearColor(0.019f, 0.035f, 0.053f, 1.0f));
		Backdrop->SetHorizontalAlignment(HAlign_Center);
		Backdrop->SetVerticalAlignment(VAlign_Center);
		WidgetTree->RootWidget = Backdrop;

		auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		Backdrop->SetContent(Content);
		LoadingStatus = WidgetTree->ConstructWidget<UTextBlock>();
		LoadingStatus->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 18));
		LoadingStatus->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.95f, 1.0f)));
		LoadingStatus->SetJustification(ETextJustify::Center);
		Content->AddChildToVerticalBox(LoadingStatus)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));

		auto* BarSize = WidgetTree->ConstructWidget<USizeBox>();
		BarSize->SetWidthOverride(276.0f);
		BarSize->SetHeightOverride(6.0f);
		LoadingBar = WidgetTree->ConstructWidget<UProgressBar>();
		LoadingBar->SetFillColorAndOpacity(FLinearColor(0.48f, 0.72f, 0.86f));
		BarSize->SetContent(LoadingBar);
		Content->AddChildToVerticalBox(BarSize);
	}
	return Super::RebuildWidget();
}

void ULxRegionTravelWidget::UpdateLoading(float Progress, const FText& Status)
{
	ProgressSnapshot = Progress;
	StatusSnapshot = Status;
	RequestUIRefresh();
}

void ULxRegionTravelWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (LoadingBar) LoadingBar->SetPercent(ProgressSnapshot);
	if (LoadingStatus) LoadingStatus->SetText(StatusSnapshot);
	OnLoadingUpdated(ProgressSnapshot, StatusSnapshot);
}
