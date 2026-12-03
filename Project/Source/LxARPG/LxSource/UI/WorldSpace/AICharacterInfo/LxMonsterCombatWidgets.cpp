#include "LxMonsterCombatWidgets.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

namespace
{
	/** 特殊伤害对应的图标字符和字体颜色。 */
	struct FDamageStyle
	{
		/** 伤害类型标签的末段名称。 */
		const TCHAR* TagLeaf;
		/** 与伤害类型对应的符号。 */
		const TCHAR* Icon;
		/** 用于该类型图标和数值的颜色。 */
		FColor Color;
	};

	/** 项目内的元素伤害配色，按配置中的伤害标签匹配。 */
	const FDamageStyle DamageStyles[] = {
		{TEXT("火焰伤害"), TEXT("▲"), FColor(255, 133, 75)},
		{TEXT("冰霜伤害"), TEXT("❄"), FColor(118, 215, 255)},
		{TEXT("雷霆伤害"), TEXT("↯"), FColor(202, 165, 255)},
		{TEXT("自然伤害"), TEXT("♣"), FColor(150, 235, 114)},
		{TEXT("暗影伤害"), TEXT("◆"), FColor(233, 138, 204)},
	};

	/** 让默认文字在明亮背景下保持清晰。 */
	void SetOutlinedFont(UTextBlock& Text, int32 Size)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		Font.OutlineSettings.OutlineSize = 2;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.04f, 0.03f, 0.03f, 1.00f);
		Text.SetFont(Font);
	}
}

void ULxMonsterBehaviorWidget::SetBehaviorText(const FText& Text)
{
	CurrentBehavior = Text;
	if (BehaviorText) BehaviorText->SetText(CurrentBehavior);
	OnBehaviorTextChanged(Text);
}

TSharedRef<SWidget> ULxMonsterBehaviorWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BehaviorText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BehaviorText"));
		BehaviorText->SetJustification(ETextJustify::Center);
		SetOutlinedFont(*BehaviorText, 20);
		WidgetTree->RootWidget = BehaviorText;
	}
	if (BehaviorText) BehaviorText->SetText(CurrentBehavior);
	return Super::RebuildWidget();
}

void ULxMonsterDamageWidget::SetDamage(float Amount, FGameplayTag DamageType, bool bCritical)
{
	CurrentAmount = Amount;
	CurrentDamageType = DamageType;
	bCurrentCritical = bCritical;
	RefreshDamageText();
	OnDamageChanged(Amount, DamageType, bCritical);
}

TSharedRef<SWidget> ULxMonsterDamageWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		WidgetTree->RootWidget = Row;
		CriticalIcon = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CriticalIcon"));
		DamageTypeIcon = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DamageTypeIcon"));
		DamageText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DamageText"));
		for (UTextBlock* Icon : {CriticalIcon.Get(), DamageTypeIcon.Get()})
		{
			SetOutlinedFont(*Icon, 24);
			UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(Icon);
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(0.00f, 0.00f, 4.00f, 0.00f));
		}
		SetOutlinedFont(*DamageText, 32);
		Row->AddChildToHorizontalBox(DamageText)->SetVerticalAlignment(VAlign_Center);
	}
	RefreshDamageText();
	return Super::RebuildWidget();
}

void ULxMonsterDamageWidget::RefreshDamageText()
{
	const FLinearColor CriticalColor(FColor(255, 215, 102));
	FLinearColor DamageColor = bCurrentCritical ? CriticalColor : FLinearColor(FColor(255, 246, 233));
	const TCHAR* TypeIcon = TEXT("◇");
	if (CurrentDamageType.IsValid())
	{
		const FString TagName = CurrentDamageType.ToString();
		for (const FDamageStyle& Style : DamageStyles)
		{
			if (TagName.EndsWith(FString(TEXT(".")) + Style.TagLeaf))
			{
				TypeIcon = Style.Icon;
				DamageColor = FLinearColor(Style.Color);
				break;
			}
		}
	}
	if (CriticalIcon)
	{
		CriticalIcon->SetText(FText::FromString(TEXT("✦")));
		CriticalIcon->SetColorAndOpacity(FSlateColor(CriticalColor));
		CriticalIcon->SetVisibility(bCurrentCritical ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (DamageTypeIcon)
	{
		DamageTypeIcon->SetText(FText::FromString(TypeIcon));
		DamageTypeIcon->SetColorAndOpacity(FSlateColor(DamageColor));
		DamageTypeIcon->SetVisibility(CurrentDamageType.IsValid() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (DamageText)
	{
		FNumberFormattingOptions Format;
		Format.SetMaximumFractionalDigits(2).SetUseGrouping(false);
		DamageText->SetText(FText::AsNumber(FMath::Max(0.01f, CurrentAmount), &Format));
		DamageText->SetColorAndOpacity(FSlateColor(DamageColor));
	}
}
