#include "LxWorldSaveEntryWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "LxMainMenuWidget.h"

namespace LxWorldSaveEntry
{
	/** UTC 存储值按玩家当前系统时区显示，时间未知时明确保留缺失状态。 */
	FText DateText(const FDateTime& Value, const TCHAR* MissingText)
	{
		if (Value.GetTicks() <= 0) return FText::FromString(MissingText);
		const double OffsetMinutes = FMath::RoundToDouble((FDateTime::Now() - FDateTime::UtcNow()).GetTotalMinutes());
		return FText::FromString((Value + FTimespan::FromMinutes(OffsetMinutes)).ToString(TEXT("%Y-%m-%d %H:%M")));
	}
}

void ULxWorldSaveEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SelectButton) SelectButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleSelected);
}

void ULxWorldSaveEntryWidget::NativeDestruct()
{
	if (SelectButton) SelectButton->OnClicked.RemoveDynamic(this, &ThisClass::HandleSelected);
	Super::NativeDestruct();
}

void ULxWorldSaveEntryWidget::SetSaveProfile(ULxMainMenuWidget* InMenu, const FLxSaveProfile& InProfile, bool bSelected)
{
	Menu = InMenu; Profile = InProfile;
	if (NameText) NameText->SetText(FText::FromString(Profile.Name));
	const int64 TotalMinutes = FMath::FloorToInt64(FMath::IsFinite(Profile.TotalPlaySeconds) ? FMath::Max(0.00, Profile.TotalPlaySeconds) / 60.00 : 0.00);
	if (PlaytimeText) PlaytimeText->SetText(FText::FromString(FString::Printf(TEXT("%lld小时%02lld分钟"), TotalMinutes / 60, TotalMinutes % 60)));
	// 旧目录只有保存时间，仍可显示最后使用时间；创建时间不以保存时间冒充。
	const FDateTime LastTime = Profile.LastOpenedAt.GetTicks() > 0 ? Profile.LastOpenedAt : Profile.LastPlayedAt.GetTicks() > 0 ? Profile.LastPlayedAt
		: (Profile.CreatedAt.GetTicks() == 0 ? Profile.SavedAt : FDateTime());
	if (LastPlayedText) LastPlayedText->SetText(LxWorldSaveEntry::DateText(LastTime, TEXT("尚未游玩")));
	if (CreatedText) CreatedText->SetText(LxWorldSaveEntry::DateText(Profile.CreatedAt, TEXT("未记录")));
	if (ItemBorder)
	{
		FSlateBrush Brush = ItemBorder->Background;
		Brush.TintColor = bSelected ? SelectedBackgroundColor : NormalBackgroundColor;
		Brush.OutlineSettings.Color = bSelected ? SelectedOutlineColor : NormalOutlineColor;
		ItemBorder->SetBrush(Brush);
	}
	ReceiveSaveProfileChanged(bSelected);
}

void ULxWorldSaveEntryWidget::HandleSelected()
{
	if (Menu.IsValid()) Menu->SelectWorld(Profile.ID);
}
