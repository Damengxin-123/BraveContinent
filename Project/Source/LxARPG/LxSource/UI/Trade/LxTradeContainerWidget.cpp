#include "LxTradeContainerWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTradeContainerInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemOperationUIRouter.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/TileView.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemDragInfo.h"

bool ULxTradeContainerWidget::GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const
{
	if (!IsVisible() || !GetIsEnabled() || !TradeContainerComponent || !TradeContainerComponent->GetOwner()) return false;
	OutContainer = FLxItemContainerAddress();
	OutContainer.Kind = ELxItemContainerKind::Trade;
	OutContainer.Owner = TradeContainerComponent->GetOwner();
	OutContainer.RuntimeNodeIndex = TradeContainerComponent->GetRuntimeNodeIndex();
	OutContainer.InteractionTreeRevision = TradeContainerComponent->GetInteractionTreeRevision();
	return true;
}

ULxItemTransferTicket* ULxTradeContainerWidget::PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason)
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address) || !SourceSlot
		|| TradeContainerComponent->GetTradeSlotAt(SourceSlot->GetSlotIndex()) != SourceSlot)
	{
		OutReason = NSLOCTEXT("LxTradeOperations", "TradeWindowSourceInvalid", "交易窗口或商品槽位已经失效");
		return nullptr;
	}
	return TradeContainerComponent->BeginSafeExtractTradeItem(SourceSlot->GetSlotIndex(), OutReason);
}

bool ULxTradeContainerWidget::CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	FLxItemContainerAddress Address;
	const ALxBaseCharacter* Player = GetOwningPlayer() ? Cast<ALxBaseCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	ULxCharacterDataTransactionComponent* Transaction = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!GetQuickItemContainer_Implementation(Address) || !Ticket || Ticket->bCompleted || !Ticket->SourceSlot
		|| Ticket->SourceSlot->GetSlotType() != ELxItemSlotType::Backpack || Ticket->SourceSlot->GetItem() != Ticket->Item
		|| !LxSafeItemOperations::MatchesExpectedRecord(Ticket->SourceSlot, Ticket->ExpectedItem)
		|| !TradeContainerComponent->CanSellBackpackSlot(Ticket->SourceSlot, Transaction))
	{
		OutReason = NSLOCTEXT("LxTradeOperations", "CannotQuickSell", "只能出售当前背包中的物品；物品已变化、没有收购价或金币空间不足");
		return false;
	}
	return true;
}

bool ULxTradeContainerWidget::ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket,
	const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason)
{
	if (Request.Source.Kind != ELxItemContainerKind::Backpack || !CanReceiveQuickItemTransfer_Implementation(Ticket, OutReason)) return false;
	FLxItemOperationRequest Received = Request;
	if (!GetQuickItemContainer_Implementation(Received.Target)) return false;
	ULxUIManager* Layout = GetOwningUIManager();
	return Layout && Layout->GetItemOperationRouter()->SubmitOperation(Received, Ticket, SourceWindow, OutReason);
}

void ULxTradeContainerWidget::NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result)
{
	LastItemOperationResult = Result;
	OnItemOperationCompleted(Result);
	RefreshTradePresentation();
}

void ULxTradeContainerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bBlockSceneMouseInput = true;
	if (TradeGoodsList)
	{
		TradeGoodsList->OnItemClicked().RemoveAll(this);
		TradeGoodsList->OnItemSelectionChanged().RemoveAll(this);
		TradeGoodsList->OnItemClicked().AddUObject(this, &ULxTradeContainerWidget::HandleTradeSelection);
		TradeGoodsList->OnItemSelectionChanged().AddUObject(this, &ULxTradeContainerWidget::HandleTradeSelection);
	}
	if (TradePurchaseButton) TradePurchaseButton->OnClicked.AddUniqueDynamic(this, &ULxTradeContainerWidget::BuySelectedTradeItem);
	if (TradePurchaseOneButton) TradePurchaseOneButton->OnClicked.AddUniqueDynamic(this, &ULxTradeContainerWidget::BuyOneSelectedTradeItem);
	RefreshTradePresentation();
	HideTradeInteraction();
}

void ULxTradeContainerWidget::NativeDestruct()
{
	HideTradeInteraction();
	UnbindTradeContainerComponent();
	UnbindPlayerInteractionComponent();
	if (BoundTradeData) BoundTradeData->OnBackpackItemChanged.RemoveAll(this);
	BoundTradeData = nullptr;
	if (TradePurchaseButton) TradePurchaseButton->OnClicked.RemoveDynamic(this, &ULxTradeContainerWidget::BuySelectedTradeItem);
	if (TradePurchaseOneButton) TradePurchaseOneButton->OnClicked.RemoveDynamic(this, &ULxTradeContainerWidget::BuyOneSelectedTradeItem);
	if (TradeGoodsList)
	{
		TradeGoodsList->OnItemClicked().RemoveAll(this);
		TradeGoodsList->OnItemSelectionChanged().RemoveAll(this);
	}
	Super::NativeDestruct();
}

void ULxTradeContainerWidget::CloseUIDisplay()
{
	EndUIDrag();
	CloseTradeInteraction();
}

void ULxTradeContainerWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction)
{
	Super::UpdateUIComponents(InTransaction);
	if (BoundTradeData != InTransaction)
	{
		if (BoundTradeData) BoundTradeData->OnBackpackItemChanged.RemoveAll(this);
		BoundTradeData = InTransaction;
		if (BoundTradeData) BoundTradeData->OnBackpackItemChanged.AddUObject(this, &ULxTradeContainerWidget::HandleBackpackChanged);
	}
	RefreshTradePresentation();
}

bool ULxTradeContainerWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	const auto* Drag = Cast<ULxItemDragInfo>(Operation);
	return Drag ? SellDroppedBackpackItem(Drag->SourceSlot) : Super::NativeOnDrop(Geometry, Event, Operation);
}

bool ULxTradeContainerWidget::SellDroppedBackpackItem(ULxItemSlotData* ItemSlot)
{
	FLxItemContainerAddress Address;
	ULxCharacterDataTransactionComponent* Data = BoundTradeData;
	TArray<ULxItemSlotData*> Backpack;
	if (Data) Data->GetAllBackpackItems(Backpack);
	if (!GetQuickItemContainer_Implementation(Address) || !Backpack.Contains(ItemSlot)
		|| !TradeContainerComponent->CanSellBackpackSlot(ItemSlot, Data))
	{
		LastItemOperationResult.bSucceeded = false;
		LastItemOperationResult.Message = NSLOCTEXT("LxTradeUI", "SaleRejected", "无法出售此物品，请检查收购价格和背包空间");
		RefreshTradePresentation();
		return false;
	}
	const bool Submitted = TradeContainerComponent->SellBackpackSlot(ItemSlot, Data);
	LastItemOperationResult.bSucceeded = Submitted;
	LastItemOperationResult.Message = Submitted
		? NSLOCTEXT("LxTradeUI", "SaleSubmitted", "已提交出售") : NSLOCTEXT("LxTradeUI", "SaleFailed", "出售失败，物品未改变");
	RefreshTradePresentation();
	OnItemOperationCompleted(LastItemOperationResult);
	return Submitted;
}

void ULxTradeContainerWidget::BuySelectedTradeItem()
{
	BuySelectedTradeQuantity(0);
}

void ULxTradeContainerWidget::BuyOneSelectedTradeItem()
{
	BuySelectedTradeQuantity(1);
}

void ULxTradeContainerWidget::BuySelectedTradeQuantity(int32 Count)
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address) || !SelectedTradeSlot
		|| TradeContainerComponent->GetTradeSlotAt(SelectedTradeSlot->GetSlotIndex()) != SelectedTradeSlot) return;
	const bool CanBuy = Count == 0 ? TradeContainerComponent->CanBuyTradeSlot(SelectedTradeSlot, BoundTradeData)
		: TradeContainerComponent->CanBuyTradeSlotCount(SelectedTradeSlot, BoundTradeData, Count);
	if (!CanBuy) return;
	const bool Submitted = Count == 0 ? TradeContainerComponent->BuyTradeSlot(SelectedTradeSlot, BoundTradeData)
		: TradeContainerComponent->BuyTradeSlotCount(SelectedTradeSlot, BoundTradeData, Count);
	LastItemOperationResult.bSucceeded = Submitted;
	LastItemOperationResult.Message = Submitted
		? NSLOCTEXT("LxTradeUI", "PurchaseSubmitted", "已提交购买") : NSLOCTEXT("LxTradeUI", "PurchaseFailed", "购买失败，请检查金币和背包空间");
	RefreshTradePresentation();
	OnItemOperationCompleted(LastItemOperationResult);
}

void ULxTradeContainerWidget::SelectTradeSlot(ULxItemSlotData* ItemSlot)
{
	if (!TradeContainerComponent || !ItemSlot || !ItemSlot->IsValid()
		|| TradeContainerComponent->GetTradeSlotAt(ItemSlot->GetSlotIndex()) != ItemSlot) return;
	SelectedTradeSlot = ItemSlot;
	if (TradeGoodsList)
	{
		TGuardValue<bool> Guard(bSynchronizingTradeSelection, true);
		for (UObject* Entry : TradeGoodsList->GetListItems())
			if (const auto* Data = Cast<ULxItemUIData>(Entry); Data && Data->m_pSlotData == ItemSlot) { TradeGoodsList->SetSelectedItem(Entry); break; }
	}
	LastItemOperationResult.Message = FText::GetEmpty();
	RefreshTradePresentation();
}

void ULxTradeContainerWidget::HandleTradeSelection(UObject* ItemData)
{
	if (bSynchronizingTradeSelection) return;
	if (auto* Data = Cast<ULxItemUIData>(ItemData)) SelectTradeSlot(Data->m_pSlotData);
}

void ULxTradeContainerWidget::HandleBackpackChanged(const TArray<ULxItemSlotData*>& Slots)
{
	RefreshTradePresentation();
}

void ULxTradeContainerWidget::SetMerchantPresentation(const FText& Name, const FText& Greeting, UTexture2D* Portrait)
{
	MerchantName = Name;
	MerchantGreeting = Greeting;
	MerchantPortrait = Portrait;
	RefreshTradePresentation();
}

void ULxTradeContainerWidget::RefreshTradePresentation()
{
	LatestGold = BoundTradeData ? BoundTradeData->GetGoldCount() : 0;
	RequestUIRefresh();
}

void ULxTradeContainerWidget::PublishTradeItemList()
{
	bTradeListPending = true;
	RefreshTradePresentation();
}

void ULxTradeContainerWidget::SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent)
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
		SetTradeContainerComponent(nullptr);
	}
}

void ULxTradeContainerWidget::SetTradeContainerComponent(ULxTradeContainerInteractionComponent* InTradeContainerComponent)
{
	if (TradeContainerComponent == InTradeContainerComponent)
	{
		RefreshTradeItemList();
		if (TradeContainerComponent)
		{
			ShowTradeInteraction();
		}
		else
		{
			HideTradeInteraction();
		}
		return;
	}

	if (TradeContainerComponent)
	{
		TradeContainerComponent->SetTradeContainerState(ELxInteractionDataState::Interactable);
	}

	UnbindTradeContainerComponent();
	SelectedTradeSlot = nullptr;
	LastItemOperationResult = FLxItemOperationResult();
	TradeContainerComponent = InTradeContainerComponent;
	BindTradeContainerComponent();
	RefreshTradeItemList();
	if (TradeContainerComponent)
	{
		ShowTradeInteraction();
		OnTradeContainerOpened(TradeContainerComponent);
	}
	else
	{
		HideTradeInteraction();
		OnTradeContainerClosed();
	}
}

void ULxTradeContainerWidget::CloseTradeInteraction()
{
	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->CancelInteraction();
		return;
	}

	SetTradeContainerComponent(nullptr);
}

TArray<UObject*> ULxTradeContainerWidget::GetTradeItemUIDataList()
{
	TArray<UObject*> ItemUIDataList;
	for (ULxItemSlotData* ItemSlot : TradeItemSlotList)
	{
		ULxItemUIData* ItemUIData = NewObject<ULxItemUIData>(this);
		ItemUIData->m_pSlotData = ItemSlot;
		ItemUIData->ItemOwnerWindow = this;
		ItemUIDataList.Add(ItemUIData);
	}
	return ItemUIDataList;
}

void ULxTradeContainerWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (auto* Manager = GetOwningUIManager()) Manager->FitContainerBesideBackpack(this, Geometry.GetLocalSize());
}

void ULxTradeContainerWidget::ShowTradeInteraction()
{
	SetVisibility(ESlateVisibility::Visible);
	if (auto* Manager = GetOwningUIManager()) Manager->OpenContainerWithBackpack(this);
	SetMouseCursorVisible(true);
}

void ULxTradeContainerWidget::HideTradeInteraction()
{
	SetVisibility(ESlateVisibility::Collapsed);
	SetMouseCursorVisible(false);
}

void ULxTradeContainerWidget::SetMouseCursorVisible(bool bInVisible)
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

void ULxTradeContainerWidget::BindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.AddUObject(this, &ULxTradeContainerWidget::HandleInteractionOptionActivated);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.AddUObject(this, &ULxTradeContainerWidget::HandleInteractionCancelled);
}

void ULxTradeContainerWidget::UnbindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent = nullptr;
}

void ULxTradeContainerWidget::BindTradeContainerComponent()
{
	if (!TradeContainerComponent)
	{
		return;
	}

	TradeContainerComponent->OnTradeSlotListChanged.RemoveAll(this);
	TradeContainerComponent->OnTradeSlotListChanged.AddUObject(this, &ULxTradeContainerWidget::HandleTradeSlotListChanged);
}

void ULxTradeContainerWidget::UnbindTradeContainerComponent()
{
	if (!TradeContainerComponent)
	{
		return;
	}

	TradeContainerComponent->OnTradeSlotListChanged.RemoveAll(this);
	TradeContainerComponent = nullptr;
	TradeItemSlotList.Reset();
}

void ULxTradeContainerWidget::RefreshTradeItemList()
{
	TradeItemSlotList.Reset();

	if (TradeContainerComponent)
	{
		TArray<ULxItemSlotData*> Slots;
		TradeContainerComponent->GetTradeItemSlotList(Slots);
		HandleTradeSlotListChanged(Slots);
		return;
	}

	PublishTradeItemList();
}

void ULxTradeContainerWidget::HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType)
{
	if (InteractionType != ELxInteractionActionType::TradeContainer || !Option.InteractionNode)
	{
		return;
	}

	SetTradeContainerComponent(Cast<ULxTradeContainerInteractionComponent>(Option.InteractionNode->GetInteractionFeature()));
}

void ULxTradeContainerWidget::HandleInteractionCancelled()
{
	SetTradeContainerComponent(nullptr);
}

void ULxTradeContainerWidget::HandleTradeSlotListChanged(const TArray<ULxItemSlotData*>& TradeSlots)
{
	TradeItemSlotList.Reset();
	for (ULxItemSlotData* SlotData : TradeSlots)
	{
		TradeItemSlotList.Add(SlotData);
	}

	PublishTradeItemList();
}

void ULxTradeContainerWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (bTradeListPending)
	{
		bTradeListPending = false;
		RenderTradeItemList();
	}
	ULxItemBase* Item = SelectedTradeSlot && SelectedTradeSlot->IsValid() ? SelectedTradeSlot->GetItem() : nullptr;
	const bool HasItem = Item && TradeContainerComponent;
	const bool CanBuy = HasItem && TradeContainerComponent->CanBuyTradeSlot(SelectedTradeSlot, BoundTradeData);
	const bool CanBuyOne = HasItem && TradeContainerComponent->CanBuyTradeSlotCount(SelectedTradeSlot, BoundTradeData, 1);
	const int32 Count = HasItem ? static_cast<int32>(Item->ItemCount()) : 0;
	const int32 UnitPrice = HasItem ? ULxTradeContainerInteractionComponent::CalculateStackTotalPrice(Item->ItemInformation().ItemSellPrice, 1, TradeContainerComponent->GetTradeItemValueRate()) : 0;
	const int32 TotalPrice = HasItem ? SelectedTradeSlot->GetItemValue() : 0;
	if (TradeDetailName) TradeDetailName->SetText(HasItem ? Item->ItemDisplayName() : FText::FromString(TEXT("未选择商品")));
	if (TradeDetailType)
	{
		const UEnum* Types = StaticEnum<ELxItemType>();
		TradeDetailType->SetText(HasItem ? Types->GetDisplayNameTextByValue(static_cast<int64>(Item->ItemType())) : FText::GetEmpty());
	}
	if (TradeDetailIcon)
	{
		TradeDetailIcon->SetBrushFromTexture(HasItem ? Item->ItemIcon().LoadSynchronous() : nullptr);
		TradeDetailIcon->SetVisibility(HasItem ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (TradeUnitPrice) TradeUnitPrice->SetText(HasItem ? FText::Format(NSLOCTEXT("LxTradeUI", "GoldPrice", "{0} 金币"), FText::AsNumber(UnitPrice)) : FText::FromString(TEXT("—")));
	if (TradeTotalPrice) TradeTotalPrice->SetText(HasItem ? FText::Format(NSLOCTEXT("LxTradeUI", "GoldPrice", "{0} 金币"), FText::AsNumber(TotalPrice)) : FText::FromString(TEXT("—")));
	if (TradeStockText) TradeStockText->SetText(!HasItem ? FText::FromString(TEXT("—")) : TradeContainerComponent->IsTradeSlotLimitedStock(SelectedTradeSlot) ? FText::AsNumber(Count) : FText::FromString(TEXT("不限量")));
	if (TradeDescription) TradeDescription->SetText(HasItem ? Item->ItemDisplayDescription() : FText::FromString(TEXT("选择商店商品查看详情。")));
	if (TradePurchaseButton) TradePurchaseButton->SetIsEnabled(CanBuy);
	if (TradePurchaseOneButton) TradePurchaseOneButton->SetIsEnabled(CanBuyOne);
	if (TradePurchaseText) TradePurchaseText->SetText(NSLOCTEXT("LxTradeUI", "PurchaseWholeStack", "整组购买"));
	if (TradeGoldText) TradeGoldText->SetText(FText::Format(NSLOCTEXT("LxTradeUI", "Wallet", "持有金币  {0}"), FText::AsNumber(LatestGold)));
	if (TradeStatusText)
	{
		TradeStatusText->SetText(!LastItemOperationResult.Message.IsEmpty() ? LastItemOperationResult.Message : FText::FromString(!HasItem ? TEXT("请选择商品") : CanBuy ? TEXT("可以购买") : CanBuyOne ? TEXT("可购买1件") : TEXT("金币或背包空间不足")));
		TradeStatusText->SetColorAndOpacity(FLinearColor::FromSRGBColor(FColor::FromHex(CanBuy || CanBuyOne ? TEXT("347953") : TEXT("947655"))));
	}
	if (TradeMerchantName) TradeMerchantName->SetText(MerchantName.IsEmpty() ? FText::FromString(TEXT("商人")) : MerchantName);
	if (TradeMerchantGreeting) TradeMerchantGreeting->SetText(MerchantGreeting.IsEmpty() ? FText::FromString(TEXT("你好啊，请问需要点什么？")) : MerchantGreeting);
	if (TradeMerchantPortrait)
	{
		TradeMerchantPortrait->SetBrushFromTexture(MerchantPortrait);
		TradeMerchantPortrait->SetVisibility(MerchantPortrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	OnTradePresentationUpdated();
}

void ULxTradeContainerWidget::RenderTradeItemList()
{
	TArray<UObject*> Entries = GetTradeItemUIDataList();
	OnTradeItemListUpdated(Entries);
	if (!TradeItemSlotList.Contains(SelectedTradeSlot) || !SelectedTradeSlot || !SelectedTradeSlot->IsValid())
	{
		SelectedTradeSlot = nullptr;
		for (ULxItemSlotData* ItemSlot : TradeItemSlotList) if (ItemSlot && ItemSlot->IsValid()) { SelectedTradeSlot = ItemSlot; break; }
	}
	if (TradeGoodsList)
	{
		TGuardValue<bool> Guard(bSynchronizingTradeSelection, true);
		Entries.RemoveAll([](UObject* Entry) { auto* Data = Cast<ULxItemUIData>(Entry); return !Data || !Data->m_pSlotData || !Data->m_pSlotData->IsValid(); });
		TradeGoodsList->SetListItems(Entries);
		for (UObject* Entry : Entries) if (CastChecked<ULxItemUIData>(Entry)->m_pSlotData == SelectedTradeSlot) { TradeGoodsList->SetSelectedItem(Entry); break; }
	}
}
