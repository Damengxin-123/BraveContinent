#include "LxProfessionLevelNodeWidget.h"

#include "LxProfessionUIData.h"
#include "LxProfessionEffectLineWidget.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace LxProfessionLevelNode
{
	/** 职业经验以紧凑数字显示，最多保留两位小数，避免窄列中出现不必要的小数位。 */
	FText ExperienceText(float Value)
	{
		FNumberFormattingOptions Options;
		Options.SetUseGrouping(false).SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(2);
		return FText::AsNumber(Value, &Options);
	}
}

void ULxProfessionLevelNodeWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	SetProfessionLevelNodeData(Cast<ULxProfessionLevelNodeUIData>(ListItemObject));
}

void ULxProfessionLevelNodeWidget::SetProfessionLevelNodeData(ULxProfessionLevelNodeUIData* InProfessionLevelNodeData, bool bInMaxLevel)
{
	ProfessionLevelNodeData = InProfessionLevelNodeData;
	bMaxLevel = bInMaxLevel;
	// 保留旧蓝图中的事件连线，并在事件完成后同步新的等级行控件。
	OnProfessionLevelNodeUpdated(ProfessionLevelNodeData);
	RefreshLevelPresentation();
}

void ULxProfessionLevelNodeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshLevelPresentation();
}

void ULxProfessionLevelNodeWidget::RefreshLevelPresentation()
{
	const auto* Data = ProfessionLevelNodeData.Get();
	FText LevelText;
	FText RequiredExperienceText;
	FText StateText;
	FText LegacyExperienceText;
	if (Data)
	{
		LevelText = FText::Format(NSLOCTEXT("LxProfession", "LevelRowNumber", "等级 {0}"), FText::AsNumber(Data->Level));
		RequiredExperienceText = bMaxLevel || Data->RequiredExperience <= 0.f
			? NSLOCTEXT("LxProfession", "LevelRowNoNextLevel", "—")
			: Data->bCurrentLevel
				? FText::Format(NSLOCTEXT("LxProfession", "LevelRowCurrentExperience", "{0} / {1}"), LxProfessionLevelNode::ExperienceText(Data->CurrentExperience), LxProfessionLevelNode::ExperienceText(Data->RequiredExperience))
				: LxProfessionLevelNode::ExperienceText(Data->RequiredExperience);
		StateText = Data->bCurrentLevel
			? (bMaxLevel ? NSLOCTEXT("LxProfession", "LevelRowMaxLevel", "已满级") : NSLOCTEXT("LxProfession", "LevelRowCurrent", "当前等级"))
			: Data->bUnlocked ? NSLOCTEXT("LxProfession", "LevelRowUnlocked", "已解锁") : NSLOCTEXT("LxProfession", "LevelRowLocked", "待解锁");
		LegacyExperienceText = Data->bCurrentLevel
			? (bMaxLevel || Data->RequiredExperience <= 0.f
				? NSLOCTEXT("LxProfession", "LegacyLevelMax", "当前 · 已满级")
				: FText::Format(NSLOCTEXT("LxProfession", "LegacyLevelExperience", "当前 · {0} / {1} 经验"), LxProfessionLevelNode::ExperienceText(Data->CurrentExperience), LxProfessionLevelNode::ExperienceText(Data->RequiredExperience)))
			: StateText;
	}
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("等级序号")))) Text->SetText(LevelText);
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("等级升级经验")))) Text->SetText(RequiredExperienceText);
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("等级状态"))))
	{
		Text->SetText(StateText);
		Text->SetColorAndOpacity(Data && Data->bCurrentLevel ? CurrentStateColor : Data && Data->bUnlocked ? UnlockedStateColor : LockedStateColor);
	}
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("等级经验文本"))))
		Text->SetText(LegacyExperienceText);
	if (auto* Highlight = Cast<UBorder>(GetWidgetFromName(TEXT("等级当前高亮"))))
		Highlight->SetVisibility(Data && Data->bCurrentLevel ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);

	if (auto* Effects = Cast<UVerticalBox>(GetWidgetFromName(TEXT("等级加成词条列表"))))
	{
		// 每次刷新先移除旧词条，防止角色切换或重复绑定后累计出重复的加成内容。
		Effects->ClearChildren();
		if (!Data || !EffectLineWidgetClass) return;
		const auto AddEffect = [this, Effects](const FText& Text, const FSlateBrush& Icon) -> bool
		{
			if (auto* Line = CreateWidget<ULxProfessionEffectLineWidget>(this, EffectLineWidgetClass))
			{
				Line->SetEffectIcon(Icon);
				Line->SetEffectText(Text);
				if (Line->GetEffectText().IsEmptyOrWhitespace()) return false;
				auto* Slot = Effects->AddChildToVerticalBox(Line);
				Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				Slot->SetHorizontalAlignment(HAlign_Fill);
				Slot->SetVerticalAlignment(VAlign_Top);
				return true;
			}
			return false;
		};
		FSlateBrush EmptyIcon;
		EmptyIcon.DrawAs = ESlateBrushDrawType::NoDrawType;
		bool bAddedEffect = false;
		for (int32 Index = 0; Index < Data->EffectTextList.Num(); ++Index)
		{
			const FText& Effect = Data->EffectTextList[Index];
			if (!Effect.IsEmptyOrWhitespace())
			{
				bAddedEffect |= AddEffect(Effect, Data->EffectIconList.IsValidIndex(Index) ? Data->EffectIconList[Index] : EmptyIcon);
			}
		}
		if (!bAddedEffect) AddEffect(NSLOCTEXT("LxProfession", "LevelRowEmptyEffects", "本级暂无加成"), EmptyIcon);
	}
}
