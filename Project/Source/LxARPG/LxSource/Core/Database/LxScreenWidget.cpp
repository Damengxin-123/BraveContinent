#include "LxScreenWidget.h"

#include "Blueprint/IUserListEntry.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ListViewBase.h"
#include "Components/PanelWidget.h"
#include "Containers/Ticker.h"

namespace
{
	/** 共享等待队列只弱引用已经收到快照、暂时不能刷新的界面。 */
	TSet<TWeakObjectPtr<ULxScreenWidget>> PendingScreenWidgets;
	/** 队列为空时注销的共享调度句柄。 */
	FTSTicker::FDelegateHandle ScreenRefreshTicker;
}

void ULxScreenWidget::RequestUIRefresh()
{
	bRefreshPending = true;
	if (IsDesignTime() || TryRefreshUI()) return;
	PendingScreenWidgets.Add(this);
	if (!ScreenRefreshTicker.IsValid())
	{
		ScreenRefreshTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateStatic(&ULxScreenWidget::RefreshPendingWidgets));
	}
}

void ULxScreenWidget::SetVisibility(ESlateVisibility InVisibility)
{
	Super::SetVisibility(InVisibility);
	if (!IsDesignTime() && TryRefreshUI()) PendingScreenWidgets.Remove(this);
}

void ULxScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bUIConstructed = true;
	if (bRefreshPending) RequestUIRefresh();
}

void ULxScreenWidget::NativeDestruct()
{
	bUIConstructed = false;
	PendingScreenWidgets.Remove(this);
	Super::NativeDestruct();
}

void ULxScreenWidget::RefreshUIFromSnapshot_Implementation()
{
}

bool ULxScreenWidget::IsUIHierarchyVisible() const
{
	TArray<const UWidget*, TInlineAllocator<16>> Visited;
	for (const UWidget* Widget = this; Widget && !Visited.Contains(Widget);)
	{
		const ESlateVisibility WidgetVisibility = Widget->GetVisibility();
		if (WidgetVisibility == ESlateVisibility::Hidden || WidgetVisibility == ESlateVisibility::Collapsed) return false;
		Visited.Add(Widget);
		const UWidget* Parent = Widget->GetParent();
		if (!Parent)
			if (const auto* Entry = Cast<IUserListEntry>(Widget)) Parent = Entry->GetOwningListView();
		if (!Parent)
			if (const auto* Tree = Widget->GetTypedOuter<UWidgetTree>()) Parent = Cast<UUserWidget>(Tree->GetOuter());
		Widget = Parent;
	}
	return true;
}

bool ULxScreenWidget::TryRefreshUI()
{
	if (!bRefreshPending || !bUIConstructed) return true;
	if (bRefreshingUI || !IsUIHierarchyVisible()) return false;
	bRefreshPending = false;
	TGuardValue<bool> Guard(bRefreshingUI, true);
	RefreshUIFromSnapshot();
	return !bRefreshPending;
}

bool ULxScreenWidget::RefreshPendingWidgets(float DeltaSeconds)
{
	TArray<TWeakObjectPtr<ULxScreenWidget>, TInlineAllocator<16>> Pending;
	for (const auto& Entry : PendingScreenWidgets) Pending.Add(Entry);
	for (const auto& Entry : Pending)
		if (auto* Widget = Entry.Get(); !Widget || Widget->TryRefreshUI()) PendingScreenWidgets.Remove(Entry);
	if (!PendingScreenWidgets.IsEmpty()) return true;
	ScreenRefreshTicker.Reset();
	return false;
}
