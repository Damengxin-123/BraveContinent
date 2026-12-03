#include "UI/BCCharacterDataRowWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"

void UBCCharacterDataRowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (PrimaryButton) PrimaryButton->OnClicked.AddUniqueDynamic(this, &UBCCharacterDataRowWidget::ActivatePrimary);
	if (SecondaryButton) SecondaryButton->OnClicked.AddUniqueDynamic(this, &UBCCharacterDataRowWidget::ActivateSecondary);
	SetRowData(RowData);
}

void UBCCharacterDataRowWidget::SetRowData(const FBCCharacterPanelRow& InData)
{
	RowData = InData;
	if (TitleText && !TitleText->GetText().EqualTo(RowData.Title)) TitleText->SetText(RowData.Title);
	if (BodyText && !BodyText->GetText().EqualTo(RowData.Details)) BodyText->SetText(RowData.Details);
	if (PrimaryText) PrimaryText->SetText(RowData.PrimaryLabel);
	if (SecondaryText) SecondaryText->SetText(RowData.SecondaryLabel);
	if (PrimaryButton)
	{
		PrimaryButton->SetVisibility(RowData.PrimaryAction == EBCPanelAction::None ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		if (USizeBox* Container = Cast<USizeBox>(PrimaryButton->GetParent())) Container->SetVisibility(PrimaryButton->GetVisibility());
		PrimaryButton->SetIsEnabled(RowData.bPrimaryEnabled);
	}
	if (SecondaryButton)
	{
		SecondaryButton->SetVisibility(RowData.SecondaryAction == EBCPanelAction::None ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		if (USizeBox* Container = Cast<USizeBox>(SecondaryButton->GetParent())) Container->SetVisibility(SecondaryButton->GetVisibility());
		SecondaryButton->SetIsEnabled(RowData.bSecondaryEnabled);
	}
	if (ValueProgress)
	{
		ValueProgress->SetVisibility(RowData.Progress < 0.00f ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (USizeBox* Container = Cast<USizeBox>(ValueProgress->GetParent())) Container->SetVisibility(ValueProgress->GetVisibility());
		ValueProgress->SetPercent(FMath::Clamp(RowData.Progress, 0.00f, 1.00f));
	}
}

void UBCCharacterDataRowWidget::ActivatePrimary()
{
	if (RowData.bPrimaryEnabled && RowData.PrimaryAction != EBCPanelAction::None) OnAction.Broadcast(RowData, RowData.PrimaryAction);
}

void UBCCharacterDataRowWidget::ActivateSecondary()
{
	if (RowData.bSecondaryEnabled && RowData.SecondaryAction != EBCPanelAction::None) OnAction.Broadcast(RowData, RowData.SecondaryAction);
}

void UBCCharacterDataRowWidget::NativeDestruct()
{
	if (PrimaryButton) PrimaryButton->OnClicked.RemoveAll(this);
	if (SecondaryButton) SecondaryButton->OnClicked.RemoveAll(this);
	OnAction.Clear();
	Super::NativeDestruct();
}
