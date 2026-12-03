#include "LxTooltipUIManager.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Engine/World.h"
#include "Components/CanvasPanelSlot.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "LxARPG/LxSource/UI/ItemInfo/LxItemTooltipWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"

/** 在普通物品悬浮提示可见时捕获一次 Alt 按下，松开后保留固定状态。 */
class FLxTooltipPinInputProcessor final : public IInputProcessor
{
public:
	/** 弱引用管理器，不延长主界面生命周期。 */
	explicit FLxTooltipPinInputProcessor(ULxTooltipUIManager* InManager) : Manager(InManager) {}

	/** 固定行为完全由按键触发，无需逐帧轮询。 */
	virtual void Tick(float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	/** 同时支持左右 Alt；按住产生的重复事件不会连续创建窗口。 */
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& KeyEvent) override
	{
		return !KeyEvent.IsRepeat() && (KeyEvent.GetKey() == EKeys::LeftAlt || KeyEvent.GetKey() == EKeys::RightAlt)
			&& Manager.IsValid() && Manager->PinItemTooltip();
	}

private:
	/** 当前界面的提示管理器。 */
	TWeakObjectPtr<ULxTooltipUIManager> Manager;
};

void ULxTooltipUIManager::InitializeUIManagement(ULxUIManager* InOwningUIManager)
{
	if (OwningUIManager != InOwningUIManager)
	{
		UnregisterPinInput();
		CloseAllPinnedItemTooltips();
		CancelHideRequest();
		UnbindTooltipPointerEvents();
		SetWidgetVisibility(ItemTooltipWidget, false);
		CurrentTooltipItem.Reset();
		bPointerOverTooltip = false;
	}
	Super::InitializeUIManagement(InOwningUIManager);
	if (OwningUIManager && IsValid(ItemTooltipWidget))
	{
		RegisterPinInput();
		ItemTooltipWidget->OnTooltipMouseEntered.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseEntered);
		ItemTooltipWidget->OnTooltipMouseLeft.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseLeft);
	}
}

void ULxTooltipUIManager::BeginDestroy()
{
	UnregisterPinInput();
	CancelHideRequest();
	UnbindTooltipPointerEvents();
	Super::BeginDestroy();
}

void ULxTooltipUIManager::SetItemTooltipWidget(ULxItemTooltipWidget* InItemTooltipWidget, bool bInShowCursorWhenVisible)
{
	UnregisterPinInput();
	CloseAllPinnedItemTooltips();
	CancelHideRequest();
	UnbindTooltipPointerEvents();
	SetWidgetVisibility(ItemTooltipWidget, false);
	CurrentTooltipItem.Reset();
	bPointerOverTooltip = false;
	ItemTooltipWidget = InItemTooltipWidget;
	bShowCursorWhenVisible = bInShowCursorWhenVisible;
	if (ItemTooltipWidget)
	{
		ItemTooltipWidget->SetTooltipPinned(false);
		ItemTooltipWidget->OnTooltipMouseEntered.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseEntered);
		ItemTooltipWidget->OnTooltipMouseLeft.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseLeft);
		SetWidgetVisibility(ItemTooltipWidget, false);
	}
	if (OwningUIManager && ItemTooltipWidget) RegisterPinInput();
	if (OwningUIManager) OwningUIManager->RefreshCursorState();
}

void ULxTooltipUIManager::RegisterPinInput()
{
	if (!PinInputProcessor && FSlateApplication::IsInitialized())
	{
		PinInputProcessor = MakeShared<FLxTooltipPinInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(PinInputProcessor, 0);
	}
}

void ULxTooltipUIManager::UnregisterPinInput()
{
	if (PinInputProcessor && FSlateApplication::IsInitialized())
		FSlateApplication::Get().UnregisterInputPreProcessor(PinInputProcessor);
	PinInputProcessor.Reset();
}

bool ULxTooltipUIManager::PinItemTooltip()
{
	if (!HasVisibleTooltip() || !CurrentTooltipItem.IsValid() || !OwningUIManager) return false;
	// 保留现有实例及其滚动位置，只为后续悬浮创建新实例，避免固定时发生位置跳变。
	ULxItemTooltipWidget* Replacement = CreateWidget<ULxItemTooltipWidget>(OwningUIManager, ItemTooltipWidget->GetClass());
	if (!Replacement) return false;
	Replacement->SetVisibility(ESlateVisibility::Collapsed);
	Replacement->SetOwningUIManager(OwningUIManager);
	if (!OwningUIManager->MountFloatingWidget(Replacement)) return false;
	Replacement->UpdateUIComponents(CharacterDataTransferComponent);
	CancelHideRequest();
	UnbindTooltipPointerEvents();
	ULxItemTooltipWidget* Pinned = ItemTooltipWidget;
	PinnedTooltips.Add(Pinned);
	Pinned->SetTooltipPinned(true);
	Pinned->OnTooltipClosed.AddUniqueDynamic(this, &ULxTooltipUIManager::HandlePinnedTooltipClosed);
	ItemTooltipWidget = Replacement;
	ItemTooltipWidget->OnTooltipMouseEntered.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseEntered);
	ItemTooltipWidget->OnTooltipMouseLeft.AddUniqueDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseLeft);
	CurrentTooltipItem.Reset();
	bPointerOverTooltip = false;
	ActivatePinnedTooltip(Pinned);
	OwningUIManager->RefreshCursorState();
	return true;
}

void ULxTooltipUIManager::ActivatePinnedTooltip(ULxItemTooltipWidget* InTooltip)
{
	if (!PinnedTooltips.Contains(InTooltip)) return;
	PinnedTooltips.Remove(InTooltip);
	PinnedTooltips.Add(InTooltip);
	for (int32 Index = 0; Index < PinnedTooltips.Num(); ++Index)
	{
		if (auto* Slot = Cast<UCanvasPanelSlot>(PinnedTooltips[Index]->Slot)) Slot->SetZOrder(MAX_int32 / 2 + Index);
	}
	if (ItemTooltipWidget)
		if (auto* Slot = Cast<UCanvasPanelSlot>(ItemTooltipWidget->Slot)) Slot->SetZOrder(MAX_int32 / 2 + PinnedTooltips.Num());
}

void ULxTooltipUIManager::HandlePinnedTooltipClosed(ULxItemTooltipWidget* Tooltip)
{
	if (!Tooltip || PinnedTooltips.Remove(Tooltip) == 0) return;
	Tooltip->OnTooltipClosed.RemoveDynamic(this, &ULxTooltipUIManager::HandlePinnedTooltipClosed);
	Tooltip->SetTooltipPinned(false);
	Tooltip->SetOwningUIManager(nullptr);
	Tooltip->RemoveFromParent();
	if (OwningUIManager) OwningUIManager->RefreshCursorState();
}

bool ULxTooltipUIManager::CloseTopPinnedItemTooltip()
{
	for (int32 Index = PinnedTooltips.Num() - 1; Index >= 0; --Index)
	{
		ULxItemTooltipWidget* Window = PinnedTooltips[Index];
		if (!IsValid(Window) || !Window->IsVisible()) continue;
		Window->CloseUIDisplay();
		return true;
	}
	return false;
}

void ULxTooltipUIManager::CloseAllPinnedItemTooltips()
{
	const TArray<TObjectPtr<ULxItemTooltipWidget>> Windows = PinnedTooltips;
	for (ULxItemTooltipWidget* Window : Windows)
	{
		if (!IsValid(Window)) continue;
		Window->OnTooltipClosed.RemoveDynamic(this, &ULxTooltipUIManager::HandlePinnedTooltipClosed);
		Window->EndUIDrag();
		Window->SetTooltipPinned(false);
		Window->SetVisibility(ESlateVisibility::Collapsed);
		Window->SetOwningUIManager(nullptr);
		Window->RemoveFromParent();
	}
	PinnedTooltips.Reset();
	if (OwningUIManager) OwningUIManager->RefreshCursorState();
}

bool ULxTooltipUIManager::ShowItemTooltip(ULxItemBase* InItem, FVector2D InMouseScreenPosition)
{
	return ShowItemTooltipWithValue(InItem, 0, false, InMouseScreenPosition);
}

bool ULxTooltipUIManager::ShowItemTooltipWithValue(ULxItemBase* InItem, int32 InItemValue, bool bInShowItemValue, FVector2D InMouseScreenPosition)
{
	CancelHideRequest();
	const bool bSameVisibleItem = HasVisibleTooltip() && CurrentTooltipItem.Get() == InItem;
	if (!IsValid(InItem) || !IsValid(ItemTooltipWidget)
		|| !ItemTooltipWidget->SetDisplayItemLogicWithValue(InItem, InItemValue, bInShowItemValue))
	{
		HideItemTooltip();
		return false;
	}

	CurrentTooltipItem = InItem;
	ItemTooltipWidget->SetVisibility(ESlateVisibility::Visible);
	if (!bSameVisibleItem)
	{
		bPointerOverTooltip = false;
		UpdateTooltipPosition(ItemTooltipWidget, InMouseScreenPosition);
	}
	return true;
}

void ULxTooltipUIManager::UpdateItemTooltipPosition(FVector2D InMouseScreenPosition)
{
	if (!HasVisibleTooltip())
	{
		return;
	}
	if (!CurrentTooltipItem.IsValid()) HideItemTooltip();
	// 单次显示固定初始位置，鼠标才能从格子跨越间隙进入滚动框。
}

void ULxTooltipUIManager::HideItemTooltip()
{
	CancelHideRequest();
	bPointerOverTooltip = false;
	CurrentTooltipItem.Reset();
	SetWidgetVisibility(ItemTooltipWidget, false);
	if (OwningUIManager) OwningUIManager->RefreshCursorState();
}

void ULxTooltipUIManager::RequestHideItemTooltip()
{
	if (!HasVisibleTooltip() || bPointerOverTooltip) return;
	CancelHideRequest();
	if (UWorld* World = GetWorld())
	{
		HideTimerWorld = World;
		World->GetTimerManager().SetTimer(HideTooltipTimer, this, &ULxTooltipUIManager::HandleDeferredHide, 0.20f, false);
	}
	else
	{
		HideItemTooltip();
	}
}

void ULxTooltipUIManager::CancelHideRequest()
{
	if (UWorld* World = HideTimerWorld.Get()) World->GetTimerManager().ClearTimer(HideTooltipTimer);
	HideTooltipTimer.Invalidate();
	HideTimerWorld.Reset();
}

void ULxTooltipUIManager::UnbindTooltipPointerEvents()
{
	if (!IsValid(ItemTooltipWidget)) return;
	ItemTooltipWidget->OnTooltipMouseEntered.RemoveDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseEntered);
	ItemTooltipWidget->OnTooltipMouseLeft.RemoveDynamic(this, &ULxTooltipUIManager::HandleTooltipMouseLeft);
}

void ULxTooltipUIManager::HandleDeferredHide()
{
	if (!bPointerOverTooltip) HideItemTooltip();
}

void ULxTooltipUIManager::HandleTooltipMouseEntered()
{
	bPointerOverTooltip = true;
	CancelHideRequest();
}

void ULxTooltipUIManager::HandleTooltipMouseLeft()
{
	bPointerOverTooltip = false;
	RequestHideItemTooltip();
}

bool ULxTooltipUIManager::HasVisibleTooltip() const
{
	return IsValid(ItemTooltipWidget) && IsWidgetVisible(ItemTooltipWidget);
}

bool ULxTooltipUIManager::ShouldShowCursorForTooltip() const
{
	if (bShowCursorWhenVisible && HasVisibleTooltip()) return true;
	for (const ULxItemTooltipWidget* Window : PinnedTooltips)
		if (IsValid(Window) && IsWidgetVisible(Window)) return true;
	return false;
}

bool ULxTooltipUIManager::ContainsWidget(const ULxUIBaseObject* InWidget) const
{
	return ItemTooltipWidget == InWidget || PinnedTooltips.Contains(InWidget);
}

void ULxTooltipUIManager::UpdateTooltipPosition(ULxUIBaseObject* InWidget, FVector2D InAnchorScreenPosition)
{
	if (!InWidget || !OwningUIManager)
	{
		return;
	}

	const float DPIScale = UWidgetLayoutLibrary::GetViewportScale(this);
	FVector2D ViewportSize = UWidgetLayoutLibrary::GetViewportSize(this);
	ViewportSize = DPIScale > 0.0f ? ViewportSize / DPIScale : ViewportSize;
	if (ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0) return;
	if (ULxItemTooltipWidget* Tooltip = Cast<ULxItemTooltipWidget>(InWidget))
	{
		Tooltip->SetTooltipHeightLimit(FMath::Max(0.0f, static_cast<float>(ViewportSize.Y - 24.0)));
	}
	InWidget->ForceLayoutPrepass();
	const FVector2D WidgetSize = InWidget->GetDesiredSize();
	FVector2D PixelPosition;
	FVector2D ViewportPosition;
	USlateBlueprintLibrary::AbsoluteToViewport(this, InAnchorScreenPosition, PixelPosition, ViewportPosition);
	const FVector2D Anchor = DPIScale > 0.0f ? PixelPosition / DPIScale : PixelPosition;

	FVector2D FinalPos = Anchor + FVector2D(12.0f, 12.0f);
	if (FinalPos.X + WidgetSize.X > ViewportSize.X - 12.0f)
	{
		FinalPos.X = Anchor.X - WidgetSize.X - 12.0f;
	}

	if (FinalPos.Y + WidgetSize.Y > ViewportSize.Y - 12.0f)
	{
		FinalPos.Y = Anchor.Y - WidgetSize.Y - 12.0f;
	}
	FinalPos.X = FMath::Clamp(FinalPos.X, 12.0, FMath::Max(12.0, ViewportSize.X - WidgetSize.X - 12.0));
	FinalPos.Y = FMath::Clamp(FinalPos.Y, 12.0, FMath::Max(12.0, ViewportSize.Y - WidgetSize.Y - 12.0));

	OwningUIManager->UpdateManagedUIPosition(InWidget, FinalPos);
}
