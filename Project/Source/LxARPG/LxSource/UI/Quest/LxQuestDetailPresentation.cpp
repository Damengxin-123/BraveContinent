#include "LxQuestDetailWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/Border.h"
#include "Components/ListView.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "LxQuestRewardEntryWidget.h"

namespace LxQuestDetailPresentation
{
	/** 记录单个详情滚动框上次显示的任务身份，不保存任务或角色的强引用。 */
	struct FDisplayedSelection
	{
		/** 上次显示的任务系列标识。 */
		FGameplayTag SeriesID;
		/** 上次显示的任务标识。 */
		FGameplayTag QuestID;
		/** 上次提供任务数据的角色事务接口组件，切换角色后重新从顶部阅读。 */
		TWeakObjectPtr<UObject> DataSource;
		/** 上次是否有有效的任务选择。 */
		bool bHasSelection = false;
	};

	/** 仅在任务或角色改变时重置阅读位置，弱键缓存随控件回收而清理。 */
	void RefreshSelectionScroll(UScrollBox* Scroll, bool bHasSelection, const FLxQuestDetailViewData& Detail, UObject* DataSource)
	{
		if (!Scroll) return;
		static TMap<TWeakObjectPtr<UScrollBox>, FDisplayedSelection> Selections;
		for (auto Iterator = Selections.CreateIterator(); Iterator; ++Iterator)
			if (!Iterator.Key().IsValid()) Iterator.RemoveCurrent();
		FDisplayedSelection Current;
		Current.bHasSelection = bHasSelection;
		Current.SeriesID = bHasSelection ? Detail.Progress.QuestSeriesId : FGameplayTag();
		Current.QuestID = bHasSelection ? Detail.Progress.QuestId : FGameplayTag();
		Current.DataSource = DataSource;
		const TWeakObjectPtr<UScrollBox> Key(Scroll);
		const FDisplayedSelection* Previous = Selections.Find(Key);
		const bool bChanged = !Previous || Previous->bHasSelection != Current.bHasSelection
			|| Previous->SeriesID != Current.SeriesID || Previous->QuestID != Current.QuestID
			|| Previous->DataSource != Current.DataSource;
		Selections.Add(Key, Current);
		if (bChanged) Scroll->SetScrollOffset(0.f);
	}

	/** 使用参考界面的显示空间颜色，避免把十六进制颜色直接当作线性颜色。 */
	FLinearColor Color(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	/** 任务配置缺失时只显示任务标签末段，避免完整内部标识进入界面。 */
	FText FallbackQuestName(const FGameplayTag& QuestID)
	{
		if (!QuestID.IsValid()) return NSLOCTEXT("LxQuestUI", "QuestDefinitionUnavailable", "任务信息暂不可用");
		const FString Tag = QuestID.ToString();
		int32 LastSeparator = INDEX_NONE;
		Tag.FindLastChar(TEXT('.'), LastSeparator);
		return FText::FromString(Tag.Mid(LastSeparator + 1));
	}
}

void ULxQuestDetailWidget::RefreshQuestPresentation()
{
	const auto SetText = [this](const TCHAR* Name, const FText& Value)
	{
		if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(Value);
	};
	const auto Show = [this](const TCHAR* Name, bool bVisible)
	{
		if (auto* Widget = GetWidgetFromName(Name))
			Widget->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	};

	FLxQuestDetailViewData Detail;
	const bool bHasSelection = GetSelectedQuestDetail(Detail);
	Show(TEXT("任务详情正文"), bHasSelection);
	Show(TEXT("任务奖励区域"), bHasSelection);
	Show(TEXT("任务空态提示"), !bHasSelection);
	SetText(TEXT("任务空态提示"), NSLOCTEXT("LxQuestUI", "QuestListEmpty", "暂无可显示的任务"));
	SetText(TEXT("任务统计"), GetQuestCountText());
	SetText(TEXT("任务底部提示"), NSLOCTEXT("LxQuestUI", "QuestAdvanceThroughDialogue", "请在对应NPC的对话中推进任务。"));
	SetText(TEXT("详情系列名称"), bHasSelection ? GetSelectedSeriesName() : FText::GetEmpty());

	const FText Unavailable = NSLOCTEXT("LxQuestUI", "QuestDefinitionUnavailable", "任务信息暂不可用");
	const FText Name = !bHasSelection ? FText::GetEmpty()
		: Detail.bHasDefinition && !Detail.Definition.DisplayName.IsEmpty() ? Detail.Definition.DisplayName
		: LxQuestDetailPresentation::FallbackQuestName(Detail.Progress.QuestId);
	SetText(TEXT("详情任务名称"), Name);
	if (bHasSelection && !Detail.Definition.RewardItemList.IsEmpty())
		SetText(TEXT("任务底部提示"), INVTEXT("请留出背包空间。"));
	SetText(TEXT("详情任务描述"), !bHasSelection ? FText::GetEmpty() : !Detail.bHasDefinition ? Unavailable
		: !Detail.Definition.DisplayDescription.IsEmpty() ? Detail.Definition.DisplayDescription
		: NSLOCTEXT("LxQuestUI", "QuestDescriptionEmpty", "此任务没有额外描述。"));
	FText Content = !bHasSelection ? FText::GetEmpty() : !Detail.bHasDefinition ? Unavailable
		: !Detail.Definition.QuestContent.IsEmpty() ? Detail.Definition.QuestContent
		: NSLOCTEXT("LxQuestUI", "QuestAdvanceThroughDialogue", "请在对应NPC的对话中推进任务。");
	const bool bCounted = bHasSelection && Detail.bHasDefinition && Detail.Definition.Goal != ELxQuestGoal::Dialogue;
	Show(TEXT("详情目标行"), bCounted);
	SetText(TEXT("详情目标名称"), bCounted ? Detail.Definition.GetGoalLabel() : FText());
	SetText(TEXT("详情目标进度"), bCounted ? Detail.Definition.GetGoalCounter(Detail.Progress.GoalProgress) : FText());
	SetText(TEXT("详情任务内容"), Content);

	FText StateText;
	FLinearColor StateColor = LxQuestDetailPresentation::Color(TEXT("87775F"));
	FLinearColor StateBackground = LxQuestDetailPresentation::Color(TEXT("F0EDE6"));
	if (bHasSelection)
	{
		switch (Detail.Progress.State)
		{
		case ELxQuestRuntimeState::ReadyToSubmit:
			StateText = NSLOCTEXT("LxQuestUI", "QuestStateReady", "可提交");
			StateColor = LxQuestDetailPresentation::Color(TEXT("60945D"));
			StateBackground = LxQuestDetailPresentation::Color(TEXT("ECF3E7"));
			break;
		case ELxQuestRuntimeState::InProgress:
			StateText = NSLOCTEXT("LxQuestUI", "QuestStateInProgress", "进行中");
			StateColor = LxQuestDetailPresentation::Color(TEXT("4386B5"));
			StateBackground = LxQuestDetailPresentation::Color(TEXT("EAF2F7"));
			break;
		case ELxQuestRuntimeState::Completed:
			StateText = NSLOCTEXT("LxQuestUI", "QuestStateCompleted", "已完成");
			break;
		case ELxQuestRuntimeState::NotAccepted:
		default:
			StateText = NSLOCTEXT("LxQuestUI", "QuestStateNotAccepted", "未接取");
			break;
		}
	}
	SetText(TEXT("详情任务状态"), StateText);
	if (auto* State = Cast<UTextBlock>(GetWidgetFromName(TEXT("详情任务状态")))) State->SetColorAndOpacity(StateColor);
	if (auto* Outline = Cast<UBorder>(GetWidgetFromName(TEXT("目标状态外框"))))
		Outline->SetBrushColor(StateColor);
	if (auto* Fill = Cast<UBorder>(GetWidgetFromName(TEXT("目标状态内芯"))))
		Fill->SetBrushColor(StateBackground);

	// 奖励只是任务静态引用的展示对象；列表不持有可拖放的物品槽位，也不执行领取。
	TArray<UObject*> Rewards;
	if (bHasSelection && Detail.bHasDefinition)
	{
		for (const FLxItemQuote& Quote : Detail.Definition.RewardItemList)
		{
			if (!Quote.ItemIDTag.IsValid() || Quote.ItemCount <= 0) continue;
			ULxQuestRewardViewData* Reward = NewObject<ULxQuestRewardViewData>(this);
			Reward->SetRewardData(Quote.ItemIDTag, Quote.ItemCount);
			Rewards.Add(Reward);
		}
		if (Detail.Definition.CombatExperience > 0)
		{
			ULxQuestRewardViewData* Experience = NewObject<ULxQuestRewardViewData>(this);
			Experience->ItemDisplayName = INVTEXT("战斗经验");
			Experience->ItemCount = Detail.Definition.CombatExperience;
			Rewards.Add(Experience);
		}
	}
	if (auto* List = Cast<UListView>(GetWidgetFromName(TEXT("任务奖励列表"))))
	{
		List->SetListItems(Rewards);
		List->SetScrollbarVisibility(ESlateVisibility::Collapsed);
		List->SetVisibility(Rewards.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (auto* Size = Cast<USizeBox>(GetWidgetFromName(TEXT("任务奖励尺寸"))))
	{
		// 固定右栏每行容纳五个带名称的奖励格子，多行奖励随详情正文一起滚动。
		constexpr int32 RewardsPerRow = 5;
		constexpr float RewardRowHeight = 124.f;
		const int32 Rows = FMath::DivideAndRoundUp(Rewards.Num(), RewardsPerRow);
		Size->SetHeightOverride(static_cast<float>(Rows) * RewardRowHeight);
	}
	SetText(TEXT("任务奖励空提示"), Detail.bHasDefinition
		? NSLOCTEXT("LxQuestUI", "QuestRewardEmpty", "此任务没有奖励") : Unavailable);
	Show(TEXT("任务奖励空提示"), bHasSelection && Rewards.IsEmpty());
	// 同一任务更新时保留当前阅读位置，包括正文之后的奖励区域。
	LxQuestDetailPresentation::RefreshSelectionScroll(Cast<UScrollBox>(GetWidgetFromName(TEXT("任务详情滚动"))),
		bHasSelection, Detail, CharacterTransaction.Get());
}
