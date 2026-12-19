#include "LxQuestDetailWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxQuestTreeItemData.h"
#include "LxQuestTreeEntryWidget.h"
#include "Components/TreeView.h"
#include "Components/SizeBox.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "LxARPG/LxSource/UI/Option/LxOptionViewData.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/StaticDataSystem/LxGlobalStaticDataManager.h"

void ULxQuestDetailWidget::NativeConstruct()
{
	SetVisibility(ESlateVisibility::Collapsed);
	Super::NativeConstruct();
	RegisterQuestTree(Cast<UTreeView>(GetWidgetFromName(TEXT("任务树列表"))));
}

void ULxQuestDetailWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	auto* Frame = Cast<USizeBox>(GetRootWidget());
	if (!Frame || Frame->GetFName() != TEXT("任务自适应外框")) return;
	const FVector2D Viewport = UWidgetLayoutLibrary::GetViewportSize(this);
	const float Dpi = UWidgetLayoutLibrary::GetViewportScale(this);
	if (Viewport.GetMin() <= 0.0 || Dpi <= 0.f) return;
	const float Scale = FMath::Min(Viewport.X * 0.875 / 1100.0, Viewport.Y * 0.865 / 612.0) / Dpi;
	const float Width = 1100.f * Scale;
	if (!FMath::IsNearlyEqual(Frame->GetWidthOverride(), Width, 0.1f))
	{
		Frame->SetWidthOverride(Width);
		Frame->SetHeightOverride(612.f * Scale);
	}
}

void ULxQuestDetailWidget::NativeDestruct()
{
	RegisterQuestTree(nullptr);
	InvalidateOptions();
	InvalidateTreeItems();
	Super::NativeDestruct();
}

void ULxQuestDetailWidget::SetVisibility(ESlateVisibility InVisibility)
{
	const bool bOpening = !IsVisible() && InVisibility != ESlateVisibility::Collapsed && InVisibility != ESlateVisibility::Hidden;
	Super::SetVisibility(InVisibility);
	if (bOpening)
	{
		if (!bHasOpenedForCharacter)
		{
			SelectedSeriesId = FGameplayTag();
			SelectedQuestId = FGameplayTag();
			SelectedIndex = INDEX_NONE;
			bInitializeExpansion = true;
			bHasOpenedForCharacter = true;
		}
		RefreshQuestDisplay();
	}
}

void ULxQuestDetailWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* Component)
{
	if (CharacterTransaction != Component)
	{
		SelectedIndex = INDEX_NONE;
		SelectedSeriesId = FGameplayTag();
		SelectedQuestId = FGameplayTag();
		SelectedTreeItem = nullptr;
		ExpandedSeries.Reset();
		// 原生控件尚未构造时默认可见，不应误判为玩家已经第一次打开任务窗口。
		const bool bWindowAlreadyOpen = IsVisible() && GetCachedWidget().IsValid();
		bHasOpenedForCharacter = bWindowAlreadyOpen;
		bInitializeExpansion = bWindowAlreadyOpen;
	}
	Super::UpdateUIComponents(Component);
}

void ULxQuestDetailWidget::RegisterQuestTree(UTreeView* Tree)
{
	if (QuestTree)
	{
		QuestTree->OnItemClicked().RemoveAll(this);
		QuestTree->OnItemSelectionChanged().RemoveAll(this);
		QuestTree->OnItemExpansionChanged().RemoveAll(this);
		// 子节点提供者使用弱对象委托，清空旧列表后不会保留可操作的旧行。
		QuestTree->ClearListItems();
	}
	QuestTree = Tree;
	if (QuestTree)
	{
		QuestTree->SetOnGetItemChildren(this, &ULxQuestDetailWidget::GetTreeChildren);
		QuestTree->OnItemClicked().AddUObject(this, &ULxQuestDetailWidget::HandleTreeItemClicked);
		QuestTree->OnItemSelectionChanged().AddUObject(this, &ULxQuestDetailWidget::HandleTreeSelectionChanged);
		QuestTree->OnItemExpansionChanged().AddUObject(this, &ULxQuestDetailWidget::HandleTreeExpansionChanged);
		RefreshQuestTree();
	}
}

void ULxQuestDetailWidget::RefreshQuestDisplay()
{
	InvalidateTreeItems();
	Details = ReadQuestDetails();
	ULxGameInstanceSubsystem* Subsystem = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	ULxGlobalStaticDataManager* Manager = Subsystem ? Subsystem->GetGlobalStaticDataManager() : nullptr;
	LxQuestTreeData::Build(this, Details, Manager ? Manager->GetQuestStaticDataModule() : nullptr, QuestTreeRoots);
	SelectedTreeItem = LxQuestTreeData::FindQuest(QuestTreeRoots, SelectedSeriesId, SelectedQuestId);
	if (!SelectedTreeItem && !Details.IsEmpty())
		SelectedTreeItem = LxQuestTreeData::FindQuest(QuestTreeRoots, Details[0].Progress.QuestSeriesId, Details[0].Progress.QuestId);
	SelectedIndex = SelectedTreeItem ? SelectedTreeItem->DetailIndex : INDEX_NONE;
	SelectedSeriesId = SelectedTreeItem ? SelectedTreeItem->QuestSeriesId : FGameplayTag();
	SelectedQuestId = SelectedTreeItem ? SelectedTreeItem->QuestId : FGameplayTag();
	if (bInitializeExpansion)
	{
		ExpandedSeries.Reset();
		for (auto* Root : QuestTreeRoots)
			if (Root->bIsSeries && Root->QuestSeriesId == SelectedSeriesId) ExpandedSeries.Add(SelectedSeriesId);
		bInitializeExpansion = false;
	}
	for (auto* Root : QuestTreeRoots)
	{
		Root->bExpanded = Root->bIsSeries && ExpandedSeries.Contains(Root->QuestSeriesId);
		Root->OnItemTriggered.BindUObject(this, &ULxQuestDetailWidget::HandleTreeItemTriggered);
		for (auto* Child : Root->Children) Child->OnItemTriggered.BindUObject(this, &ULxQuestDetailWidget::HandleTreeItemTriggered);
	}
	PublishSelection();
}

void ULxQuestDetailWidget::SelectQuest(int32 OptionIndex)
{
	if (!IsVisible() || !Details.IsValidIndex(OptionIndex)) return;
	const auto& Identity = Details[OptionIndex].Progress;
	SelectQuestTreeItem(LxQuestTreeData::FindQuest(QuestTreeRoots, Identity.QuestSeriesId, Identity.QuestId));
}

void ULxQuestDetailWidget::SelectQuestTreeItem(ULxQuestTreeItemData* Item)
{
	if (!IsVisible() || !Item || Item->bIsSeries) return;
	auto* Current = LxQuestTreeData::FindQuest(QuestTreeRoots, Item->QuestSeriesId, Item->QuestId);
	if (!Current || (SelectedTreeItem == Current && Current->bSelected)) return;
	SelectedTreeItem = Current;
	SelectedIndex = Current->DetailIndex;
	SelectedSeriesId = Current->QuestSeriesId;
	SelectedQuestId = Current->QuestId;
	PublishSelection();
}

bool ULxQuestDetailWidget::GetSelectedQuestDetail(FLxQuestDetailViewData& OutDetail) const
{
	OutDetail = SelectedTreeItem ? SelectedTreeItem->DetailSnapshot : FLxQuestDetailViewData();
	return SelectedTreeItem != nullptr && !SelectedTreeItem->bIsSeries;
}

FText ULxQuestDetailWidget::GetSelectedSeriesName() const
{
	if (!SelectedTreeItem) return FText::GetEmpty();
	for (const auto* Root : QuestTreeRoots)
		if (Root->bIsSeries && Root->QuestSeriesId == SelectedSeriesId) return Root->QuestName;
	FString Name = SelectedSeriesId.ToString();
	int32 Separator = INDEX_NONE;
	Name.FindLastChar(TEXT('.'), Separator);
	return FText::FromString(Name.Mid(Separator + 1));
}

FText ULxQuestDetailWidget::GetQuestCountText() const
{
	int32 Active = 0;
	int32 Ready = 0;
	for (const auto& Detail : Details)
	{
		Active += Detail.Progress.State == ELxQuestRuntimeState::InProgress;
		Ready += Detail.Progress.State == ELxQuestRuntimeState::ReadyToSubmit;
	}
	return FText::Format(INVTEXT("进行中 {0}　可提交 {1}"), Active, Ready);
}

void ULxQuestDetailWidget::InvalidateOptions()
{
	for (ULxOptionViewData* Option : Options) if (Option) Option->OnOptionTriggered.Unbind();
}

void ULxQuestDetailWidget::InvalidateTreeItems()
{
	for (auto* Root : QuestTreeRoots)
	{
		Root->OnItemTriggered.Unbind();
		for (auto* Child : Root->Children) Child->OnItemTriggered.Unbind();
	}
}

void ULxQuestDetailWidget::PublishSelection()
{
	InvalidateOptions();
	Options.Reset(Details.Num());
	for (int32 Index = 0; Index < Details.Num(); ++Index)
	{
		ULxOptionViewData* Option = NewObject<ULxOptionViewData>(this);
		Option->OptionIndex = Index;
		Option->OptionText = Details[Index].Definition.DisplayName;
		Option->bSelected = Index == SelectedIndex;
		Option->OnOptionTriggered.BindUObject(this, &ULxQuestDetailWidget::SelectQuest);
		Options.Add(Option);
	}
	for (auto* Root : QuestTreeRoots)
	{
		Root->bSelected = Root == SelectedTreeItem;
		for (auto* Child : Root->Children) Child->bSelected = Child == SelectedTreeItem;
	}
	const TArray<ULxOptionViewData*> Snapshot = Options;
	FLxQuestDetailViewData Detail;
	const bool bHasSelection = GetSelectedQuestDetail(Detail);
	OnQuestListUpdated(Snapshot);
	OnQuestDetailUpdated(bHasSelection, Detail);
	RefreshQuestTree();
	RefreshQuestPresentation();
}

void ULxQuestDetailWidget::GetTreeChildren(UObject* Item, TArray<UObject*>& OutChildren)
{
	OutChildren.Reset();
	if (const auto* Data = Cast<ULxQuestTreeItemData>(Item))
		for (auto* Child : Data->Children) OutChildren.Add(Child);
}

void ULxQuestDetailWidget::RefreshQuestTree()
{
	if (!QuestTree) return;
	TGuardValue<bool> Guard(bUpdatingTree, true);
	TArray<UObject*> Roots;
	for (auto* Root : QuestTreeRoots) Roots.Add(Root);
	if (QuestTree->GetListItems() != Roots) QuestTree->SetListItems(Roots);
	for (auto* Root : QuestTreeRoots)
	{
		if (Root->bIsSeries) QuestTree->SetItemExpansion(Root, Root->bExpanded);
		if (auto* Row = QuestTree->GetEntryWidgetFromItem<ULxQuestTreeEntryWidget>(Root)) Row->RefreshQuestTreeItem();
		for (auto* Child : Root->Children)
			if (auto* Row = QuestTree->GetEntryWidgetFromItem<ULxQuestTreeEntryWidget>(Child)) Row->RefreshQuestTreeItem();
	}
	if (SelectedTreeItem) QuestTree->SetSelectedItem(SelectedTreeItem);
	else QuestTree->ClearSelection();
}

void ULxQuestDetailWidget::HandleTreeItemClicked(UObject* Item)
{
	if (bUpdatingTree) return;
	if (auto* Data = Cast<ULxQuestTreeItemData>(Item))
	{
		// UTreeView 已在通知点击之前翻转系列展开，重复切换会把用户操作抵消。
		if (Data->bIsSeries) RefreshQuestTree();
		else SelectQuestTreeItem(Data);
	}
}

void ULxQuestDetailWidget::HandleTreeSelectionChanged(UObject* Item)
{
	if (!bUpdatingTree) SelectQuestTreeItem(Cast<ULxQuestTreeItemData>(Item));
}

void ULxQuestDetailWidget::HandleTreeExpansionChanged(UObject* Item, bool bExpanded)
{
	if (bUpdatingTree) return;
	if (auto* Data = Cast<ULxQuestTreeItemData>(Item); Data && Data->bIsSeries)
	{
		Data->bExpanded = bExpanded;
		if (bExpanded) ExpandedSeries.Add(Data->QuestSeriesId);
		else ExpandedSeries.Remove(Data->QuestSeriesId);
	}
}

void ULxQuestDetailWidget::HandleTreeItemTriggered(ULxQuestTreeItemData* Item)
{
	if (!IsVisible() || !Item) return;
	if (!Item->bIsSeries) { SelectQuestTreeItem(Item); return; }
	for (auto* Root : QuestTreeRoots)
		if (Root == Item)
		{
			HandleTreeExpansionChanged(Root, !Root->bExpanded);
			RefreshQuestTree();
			break;
		}
}
