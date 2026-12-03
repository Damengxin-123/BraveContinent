#include "LxCharacterEntryWidget.h"
#include "LxCharacterPanelWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void ULxCharacterEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("SelectButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectEntry);
}

void ULxCharacterEntryWidget::SetEntry(ULxCharacterPanelWidget* Owner, const FLxSaveProfile& Profile, FText Race, bool bSelected, bool bCurrent)
{
	Panel = Owner; CharacterID = Profile.ID;
	const auto SetText = [this](const TCHAR* Name, const FText& Value)
	{ if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(Value); };
	const auto Date = [](const FDateTime& Time, const TCHAR* Empty)
	{ return FText::FromString(Time.GetTicks() > 0 ? (Time + (FDateTime::Now() - FDateTime::UtcNow())).ToString(TEXT("%Y/%m/%d %H:%M")) : FString(Empty)); };
	SetText(TEXT("NameText"), FText::FromString(Profile.Name)); SetText(TEXT("RaceText"), Race); SetText(TEXT("AvatarRaceText"), Race);
	SetText(TEXT("CreatedText"), Date(Profile.CreatedAt, TEXT("未记录"))); SetText(TEXT("LastPlayedText"), Date(Profile.LastPlayedAt, TEXT("尚未游玩")));
	if (auto* Current = GetWidgetFromName(TEXT("CurrentBadge"))) Current->SetVisibility(bCurrent ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (auto* Selected = GetWidgetFromName(TEXT("SelectedDiamond"))) Selected->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (auto* Border = Cast<UBorder>(GetWidgetFromName(TEXT("ItemBorder"))))
	{
		FSlateBrush Brush = Border->Background; Brush.TintColor = FLinearColor::FromSRGBColor(FColor::FromHex(bSelected ? TEXT("FFF1CC") : TEXT("FCFAF4")));
		Brush.OutlineSettings.Width = bSelected ? 1.2f : 0.f; Border->SetBrush(Brush);
	}
	ReceiveEntryChanged();
}

void ULxCharacterEntryWidget::SelectEntry()
{
	if (Panel.IsValid()) Panel->SelectPending(CharacterID);
}
