#include "LxWarehouseWidget.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemOperationUIRouter.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/TileView.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxWarehouseInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "GameFramework/PlayerController.h"

void ULxWarehouseWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bBlockSceneMouseInput = true;
	if (StorageSortButton) StorageSortButton->OnClicked.AddUniqueDynamic(this, &ULxWarehouseWidget::SortWarehouseDisplay);
	if (StorageItemList)
	{
		StorageItemList->OnItemClicked().RemoveAll(this);
		StorageItemList->OnItemSelectionChanged().RemoveAll(this);
		StorageItemList->OnItemClicked().AddUObject(this, &ULxWarehouseWidget::HandleStorageItemSelected);
		StorageItemList->OnItemSelectionChanged().AddUObject(this, &ULxWarehouseWidget::HandleStorageItemSelected);
	}
	HideWarehouseInteraction();
	RefreshWarehousePresentation();
}

void ULxWarehouseWidget::CloseUIDisplay()
{
	EndUIDrag();
	CloseWarehouseInteraction();
}

bool ULxWarehouseWidget::GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const
{
	if (!IsVisible() || !GetIsEnabled() || !WarehouseComponent || !WarehouseComponent->GetOwner()) return false;
	OutContainer = FLxItemContainerAddress();
	OutContainer.Kind = ELxItemContainerKind::Warehouse;
	OutContainer.Owner = WarehouseComponent->GetOwner();
	OutContainer.RuntimeNodeIndex = WarehouseComponent->GetRuntimeNodeIndex();
	OutContainer.InteractionTreeRevision = WarehouseComponent->GetInteractionTreeRevision();
	return true;
}

ULxItemTransferTicket* ULxWarehouseWidget::PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason)
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address) || !SourceSlot
		|| WarehouseComponent->GetWarehouseSlotAt(SourceSlot->GetSlotIndex()) != SourceSlot)
	{
		OutReason = NSLOCTEXT("LxItemOperations", "WarehouseSourceInvalid", "仓库来源槽位已失效");
		return nullptr;
	}
	return WarehouseComponent->BeginSafeExtractItem(SourceSlot->GetSlotIndex(), OutReason);
}

bool ULxWarehouseWidget::CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address))
	{
		OutReason = NSLOCTEXT("LxItemOperations", "WarehouseWindowInvalid", "仓库窗口已失效");
		return false;
	}
	return WarehouseComponent->CanAcceptSafeItem(Ticket, OutReason);
}

bool ULxWarehouseWidget::ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket,
	const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason)
{
	FLxItemOperationRequest Received = Request;
	if (!GetQuickItemContainer_Implementation(Received.Target)) return false;
	ULxUIManager* Layout = GetOwningUIManager();
	return Layout && Layout->GetItemOperationRouter()->SubmitOperation(Received, Ticket, SourceWindow, OutReason);
}

void ULxWarehouseWidget::NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result)
{
	LastItemOperationResult = Result;
	OnItemOperationCompleted(Result);
	RefreshWarehousePresentation();
}

void ULxWarehouseWidget::NativeDestruct()
{
	if (auto* Controller = GetOwningPlayer<ALxPlayerController>()) Controller->WatchDedicatedWarehouse(nullptr);
	HideWarehouseInteraction();
	UnbindWarehouseComponent();
	UnbindPlayerInteractionComponent();
	if (StorageSortButton) StorageSortButton->OnClicked.RemoveDynamic(this, &ULxWarehouseWidget::SortWarehouseDisplay);
	if (StorageItemList)
	{
		StorageItemList->OnItemClicked().RemoveAll(this);
		StorageItemList->OnItemSelectionChanged().RemoveAll(this);
		StorageItemList->ClearListItems();
	}
	Super::NativeDestruct();
}

void ULxWarehouseWidget::SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent)
{
	if (PlayerInteractionComponent == InPlayerInteractionComponent)
	{
		return;
	}

	UnbindPlayerInteractionComponent();
	PlayerInteractionComponent = InPlayerInteractionComponent;
	BindPlayerInteractionComponent();

	if (!PlayerInteractionComponent)
	{
		SetWarehouseComponent(nullptr);
	}
}

void ULxWarehouseWidget::SetWarehouseComponent(ULxWarehouseInteractionComponent* InWarehouseComponent)
{
	if (WarehouseComponent == InWarehouseComponent)
	{
		RefreshWarehouseItemList();
		if (WarehouseComponent)
		{
			ShowWarehouseInteraction();
		}
		else
		{
			HideWarehouseInteraction();
		}
		return;
	}

	if (WarehouseComponent)
	{
		WarehouseComponent->SetWarehouseState(ELxInteractionDataState::Interactable);
	}

	UnbindWarehouseComponent();
	bSortedStorageDisplay = false;
	SelectedWarehouseSlot = nullptr;
	WarehouseComponent = InWarehouseComponent;
	if (auto* Controller = GetOwningPlayer<ALxPlayerController>()) Controller->WatchDedicatedWarehouse(InWarehouseComponent);
	BindWarehouseComponent();
	RefreshWarehouseItemList();
	if (WarehouseComponent)
	{
		ShowWarehouseInteraction();
		OnWarehouseOpened(WarehouseComponent);
		RefreshWarehousePresentation();
	}
	else
	{
		HideWarehouseInteraction();
		OnWarehouseClosed();
		RefreshWarehousePresentation();
	}
}

void ULxWarehouseWidget::CloseWarehouseInteraction()
{
	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->CancelInteraction();
		return;
	}

	SetWarehouseComponent(nullptr);
}

TArray<UObject*> ULxWarehouseWidget::GetWarehouseItemUIDataList()
{
	TArray<UObject*> ItemUIDataList;
	for (ULxItemSlotData* ItemSlot : WarehouseItemSlotList)
	{
		ULxItemUIData* ItemUIData = NewObject<ULxItemUIData>(this);
		ItemUIData->m_pSlotData = ItemSlot;
		ItemUIData->ItemOwnerWindow = this;
		ItemUIDataList.Add(ItemUIData);
	}
	if (bSortedStorageDisplay)
	{
		// 只排序独立的界面引用，不改变容器槽位顺序及拖放、快捷存取使用的真实索引。
		ItemUIDataList.StableSort([](const UObject& A, const UObject& B)
		{
			const auto* DataA = Cast<ULxItemUIData>(&A);
			const auto* DataB = Cast<ULxItemUIData>(&B);
			ULxItemSlotData* ItemSlotA = DataA ? DataA->m_pSlotData.Get() : nullptr;
			ULxItemSlotData* ItemSlotB = DataB ? DataB->m_pSlotData.Get() : nullptr;
			const bool bValidA = ItemSlotA && ItemSlotA->IsValid() && ItemSlotA->GetItem();
			const bool bValidB = ItemSlotB && ItemSlotB->IsValid() && ItemSlotB->GetItem();
			if (bValidA != bValidB) return bValidA;
			if (!bValidA) return false;
			ULxItemBase* ItemA = ItemSlotA->GetItem();
			ULxItemBase* ItemB = ItemSlotB->GetItem();
			if (ItemA->ItemType() != ItemB->ItemType()) return ItemA->ItemType() < ItemB->ItemType();
			if (ItemA->ItemRarity() != ItemB->ItemRarity()) return ItemA->ItemRarity() < ItemB->ItemRarity();
			return ItemA->ItemDisplayName().ToString().Compare(ItemB->ItemDisplayName().ToString()) < 0;
		});
	}
	return ItemUIDataList;
}

void ULxWarehouseWidget::SortWarehouseDisplay()
{
	if (!WarehouseComponent || !IsVisible() || !GetIsEnabled()) return;
	bSortedStorageDisplay = true;
	PublishWarehouseItemList();
}

void ULxWarehouseWidget::SelectWarehouseSlot(ULxItemSlotData* ItemSlot)
{
	if (!WarehouseComponent || !ItemSlot || !WarehouseItemSlotList.Contains(ItemSlot)
		|| !ItemSlot->IsValid() || !ItemSlot->GetItem()) return;
	SelectedWarehouseSlot = ItemSlot;
	RefreshWarehousePresentation();
}

void ULxWarehouseWidget::HandleStorageItemSelected(UObject* ItemData)
{
	if (bSynchronizingStorageSelection) return;
	if (auto* Data = Cast<ULxItemUIData>(ItemData)) SelectWarehouseSlot(Data->m_pSlotData);
}

int32 ULxWarehouseWidget::GetWarehouseUsedSlotCount() const
{
	int32 UsedCount = 0;
	for (ULxItemSlotData* ItemSlot : WarehouseItemSlotList)
		if (ItemSlot && ItemSlot->IsValid() && ItemSlot->GetItem()) ++UsedCount;
	return UsedCount;
}

int32 ULxWarehouseWidget::GetWarehouseCapacity() const
{
	return WarehouseItemSlotList.Num();
}

void ULxWarehouseWidget::RefreshWarehousePresentation()
{
	const int32 UsedCount = GetWarehouseUsedSlotCount();
	if (!SelectedWarehouseSlot || !WarehouseItemSlotList.Contains(SelectedWarehouseSlot)
		|| !SelectedWarehouseSlot->IsValid() || !SelectedWarehouseSlot->GetItem())
	{
		SelectedWarehouseSlot = nullptr;
		// 优先采用当前显示顺序，整理后移除选中物品也能选择可见列表中的第一件。
		const TArray<UObject*> DisplayItems = StorageItemList ? StorageItemList->GetListItems() : GetWarehouseItemUIDataList();
		for (UObject* ItemData : DisplayItems)
		{
			auto* Data = Cast<ULxItemUIData>(ItemData);
			ULxItemSlotData* ItemSlot = Data ? Data->m_pSlotData.Get() : nullptr;
			if (ItemSlot && WarehouseItemSlotList.Contains(ItemSlot) && ItemSlot->IsValid() && ItemSlot->GetItem())
			{
				SelectedWarehouseSlot = ItemSlot;
				break;
			}
		}
	}
	if (StorageItemList)
	{
		TGuardValue<bool> SelectionGuard(bSynchronizingStorageSelection, true);
		UObject* SelectionData = nullptr;
		for (UObject* ItemData : StorageItemList->GetListItems())
			if (auto* Data = Cast<ULxItemUIData>(ItemData); Data && Data->m_pSlotData == SelectedWarehouseSlot && SelectedWarehouseSlot) SelectionData = Data;
		if (SelectionData) StorageItemList->SetSelectedItem(SelectionData);
		else StorageItemList->ClearSelection();
	}
	ULxItemBase* SelectedItem = SelectedWarehouseSlot ? SelectedWarehouseSlot->GetItem() : nullptr;
	if (StorageSelectedNameText) StorageSelectedNameText->SetText(SelectedItem ? SelectedItem->ItemDisplayName()
		: NSLOCTEXT("LxWarehouseUI", "NoSelection", "未选择物品"));
	if (StorageSelectedDescriptionText) StorageSelectedDescriptionText->SetText(SelectedItem ? SelectedItem->ItemDisplayDescription()
		: NSLOCTEXT("LxWarehouseUI", "SelectionHint", "选择仓库物品查看简要信息"));
	if (StorageSelectedCountText) StorageSelectedCountText->SetText(SelectedItem
		? FText::Format(NSLOCTEXT("LxWarehouseUI", "SelectedCount", "数量 {0}"), FText::AsNumber(SelectedItem->ItemCount())) : FText::GetEmpty());
	if (StorageSelectedIcon)
	{
		UTexture2D* IconTexture = SelectedItem ? SelectedItem->ItemIcon().LoadSynchronous() : nullptr;
		StorageSelectedIcon->SetBrushFromTexture(IconTexture);
		StorageSelectedIcon->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (StorageCapacityText)
		StorageCapacityText->SetText(FText::Format(NSLOCTEXT("LxWarehouseUI", "StorageCapacity", "容量 {0} / {1}"),
			FText::AsNumber(UsedCount), FText::AsNumber(GetWarehouseCapacity())));
	if (StorageHintText)
		StorageHintText->SetText(WarehouseComponent
			? NSLOCTEXT("LxWarehouseUI", "StorageHint", "打开背包后，可拖拽物品或按住 Ctrl 左键快速存取；Alt 右键拆分")
			: NSLOCTEXT("LxWarehouseUI", "StorageUnavailable", "尚未打开仓库"));
	if (StorageEmptyText)
	{
		StorageEmptyText->SetText(NSLOCTEXT("LxWarehouseUI", "StorageEmpty", "仓库暂无物品"));
		StorageEmptyText->SetVisibility(WarehouseComponent && UsedCount == 0
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (StorageSortButton)
	{
		StorageSortButton->SetIsEnabled(WarehouseComponent && UsedCount > 1);
		StorageSortButton->SetToolTipText(NSLOCTEXT("LxWarehouseUI", "SortDisplayHint", "按类型、品质和名称排列仓库物品"));
	}
}

void ULxWarehouseWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    if (auto* Manager = GetOwningUIManager()) Manager->FitContainerBesideBackpack(this, Geometry.GetLocalSize());
}

void ULxWarehouseWidget::ShowWarehouseInteraction()
{
	SetVisibility(ESlateVisibility::Visible);
	if (auto* Manager = GetOwningUIManager()) Manager->OpenContainerWithBackpack(this);
	SetMouseCursorVisible(true);
}

void ULxWarehouseWidget::HideWarehouseInteraction()
{
	SetVisibility(ESlateVisibility::Collapsed);
	SetMouseCursorVisible(false);
}

void ULxWarehouseWidget::SetMouseCursorVisible(bool bInVisible)
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (!PlayerController)
	{
		return;
	}

	if (ULxLocalPlayerSubsystem* LocalPlayerSubsystem = ULxLocalPlayerSubsystem::GetFromLocalPlayer(PlayerController->GetLocalPlayer()))
	{
		if (ULxUIManager* UIManager = LocalPlayerSubsystem->GetUIManager())
		{
			UIManager->RefreshCursorState();
			return;
		}
	}

	if (bInVisible)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = true;
		return;
	}

	FInputModeGameOnly InputMode;
	PlayerController->SetInputMode(InputMode);
	PlayerController->bShowMouseCursor = false;
}

void ULxWarehouseWidget::BindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.AddUObject(this, &ULxWarehouseWidget::HandleInteractionOptionActivated);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.AddUObject(this, &ULxWarehouseWidget::HandleInteractionCancelled);
}

void ULxWarehouseWidget::UnbindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent = nullptr;
}

void ULxWarehouseWidget::BindWarehouseComponent()
{
	if (!WarehouseComponent)
	{
		return;
	}

	WarehouseComponent->OnWarehouseSlotListChanged.RemoveAll(this);
	WarehouseComponent->OnWarehouseSlotListChanged.AddUObject(this, &ULxWarehouseWidget::HandleWarehouseSlotListChanged);
}

void ULxWarehouseWidget::UnbindWarehouseComponent()
{
	if (!WarehouseComponent)
	{
		return;
	}

	WarehouseComponent->OnWarehouseSlotListChanged.RemoveAll(this);
	WarehouseComponent = nullptr;
	WarehouseItemSlotList.Reset();
	SelectedWarehouseSlot = nullptr;
}

void ULxWarehouseWidget::RefreshWarehouseItemList()
{
	WarehouseItemSlotList.Reset();

	if (WarehouseComponent)
	{
		TArray<ULxItemSlotData*> Slots;
		WarehouseComponent->GetWarehouseItemSlotList(Slots);
		HandleWarehouseSlotListChanged(Slots);
		return;
	}

	PublishWarehouseItemList();
}

void ULxWarehouseWidget::PublishWarehouseItemList()
{
	RequestUIRefresh();
}

void ULxWarehouseWidget::HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType)
{
	if (InteractionType != ELxInteractionActionType::Warehouse || !Option.InteractionNode)
	{
		return;
	}

	// 仓库类型交互节点被激活后，将节点上的仓库组件交给仓库界面显示。
	SetWarehouseComponent(Cast<ULxWarehouseInteractionComponent>(Option.InteractionNode->GetInteractionFeature()));
}

void ULxWarehouseWidget::HandleInteractionCancelled()
{
	SetWarehouseComponent(nullptr);
}

void ULxWarehouseWidget::HandleWarehouseSlotListChanged(const TArray<ULxItemSlotData*>& WarehouseSlots)
{
	WarehouseItemSlotList.Reset();
	for (ULxItemSlotData* SlotData : WarehouseSlots)
	{
		WarehouseItemSlotList.Add(SlotData);
	}

	PublishWarehouseItemList();
}

void ULxWarehouseWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	OnWarehouseItemListUpdated(GetWarehouseItemUIDataList());
	// 旧蓝图可以继续更新被折叠的旧列表，新网格在回调后重读当前上下文，避免恢复旧仓库。
	if (StorageItemList) StorageItemList->SetListItems(GetWarehouseItemUIDataList());
	RefreshWarehousePresentation();
}
