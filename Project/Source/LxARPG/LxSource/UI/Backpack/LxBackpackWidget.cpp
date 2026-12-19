#include "LxBackpackWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemOperationUIRouter.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTradeContainerInteractionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"

void ULxBackpackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (SortButton) SortButton->OnClicked.AddUniqueDynamic(this, &ULxBackpackWidget::SortingOfItems);
	if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ULxBackpackWidget::HandleCloseButtonClicked);
	RefreshItemTypeButtonStyles();
	RefreshBackpackSummary();
}

void ULxBackpackWidget::RefreshItemTypeButtonStyles()
{
	const TPair<FName, ELxItemType> Tabs[] = {
		{FName(TEXT("查询全部")), ELxItemType::None},
		{FName(TEXT("查询消耗品")), ELxItemType::Consumable},
		{FName(TEXT("查询材料")), ELxItemType::Material}
	};
	const FLinearColor SelectedColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FFE5A3")));
	for (const auto& Tab : Tabs)
	{
		if (UButton* Button = Cast<UButton>(GetWidgetFromName(Tab.Key)))
		{
			FButtonStyle Style = Button->GetStyle();
			Style.Normal.TintColor = CurrentItemType == Tab.Value ? SelectedColor : FLinearColor::Transparent;
			Button->SetStyle(Style);
		}
	}
}

void ULxBackpackWidget::HandleCloseButtonClicked()
{
	CloseUIDisplay();
}

void ULxBackpackWidget::RefreshBackpackSummary()
{
	GoldCount = CharacterTransaction ? CharacterTransaction->GetGoldCount() : 0;
	UsedSlotCount = CharacterTransaction ? CharacterTransaction->GetUsedSlotCount() : 0;
	TotalSlotCount = CharacterTransaction ? CharacterTransaction->GetTotalSlotCount() : 0;
	if (GoldCountText) GoldCountText->SetText(FText::AsNumber(GoldCount));
	if (CapacityText)
	{
		CapacityText->SetText(FText::Format(NSLOCTEXT("LxBackpack", "Capacity", "{0} / {1}"),
			FText::AsNumber(UsedSlotCount), FText::AsNumber(TotalSlotCount)));
	}
	OnBackpackSummaryUpdated(GoldCount, UsedSlotCount, TotalSlotCount);
}

void ULxBackpackWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction)
{
	BindTransaction(InTransaction);
	Super::UpdateUIComponents(InTransaction);
	UpdatedBackpack();
}

bool ULxBackpackWidget::GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const
{
	if (!IsVisible() || !GetIsEnabled() || !CharacterTransaction || !GetOwningPlayer()
		|| CharacterTransaction->GetOwner() != GetOwningPlayer()->GetPawn()) return false;
	OutContainer = FLxItemContainerAddress();
	OutContainer.Kind = ELxItemContainerKind::Backpack;
	OutContainer.Owner = CharacterTransaction->GetOwner();
	return true;
}

ULxItemTransferTicket* ULxBackpackWidget::PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason)
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address))
	{
		OutReason = NSLOCTEXT("LxItemOperations", "BackpackWindowInvalid", "背包窗口已失效");
		return nullptr;
	}
	if (!SourceSlot || CharacterTransaction->GetBackpackSlotAt(SourceSlot->GetSlotIndex()) != SourceSlot)
	{
		OutReason = NSLOCTEXT("LxItemOperations", "BackpackSourceInvalid", "背包来源槽位已失效");
		return nullptr;
	}
	return CharacterTransaction->BeginSafeExtractItem(SourceSlot->GetSlotIndex(), OutReason);
}

bool ULxBackpackWidget::CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address))
	{
		OutReason = NSLOCTEXT("LxItemOperations", "BackpackWindowInvalid", "背包窗口已失效");
		return false;
	}
    if (Ticket && Ticket->SourceSlot && Ticket->SourceSlot->GetSlotType() == ELxItemSlotType::Transaction)
    {
        // 商品进入背包必须经过交易模块的价格与容量规划，界面不直接搬运商品或扣除金币。
        ULxTradeContainerInteractionComponent* Trade = Ticket->SourceSlot->GetTypedOuter<ULxTradeContainerInteractionComponent>();
        ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(Address.Owner);
        if (!Ticket->IsCompleted() && Trade && Character
            && LxSafeItemOperations::MatchesExpectedRecord(Ticket->SourceSlot, Ticket->ExpectedItem))
            return Trade->CanBuyTradeItem(Character->FindComponentByClass<ULxCharacterDataTransactionComponent>(), Ticket->SourceSlot->GetSlotIndex(), OutReason);
        OutReason = NSLOCTEXT("LxItemOperations", "TradeSourceChanged", "商品已变化，请刷新交易界面后重试");
        return false;
    }
    return CharacterTransaction->CanAcceptSafeItem(Ticket, OutReason);
}

bool ULxBackpackWidget::ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket,
	const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason)
{
	FLxItemOperationRequest Received = Request;
	if (!GetQuickItemContainer_Implementation(Received.Target)) return false;
	ULxUIManager* Layout = GetOwningUIManager();
	return Layout && Layout->GetItemOperationRouter()->SubmitOperation(Received, Ticket, SourceWindow, OutReason);
}

void ULxBackpackWidget::NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result)
{
	LastItemOperationResult = Result;
	OnItemOperationCompleted(Result);
}

void ULxBackpackWidget::NativeDestruct()
{
	if (SortButton) SortButton->OnClicked.RemoveDynamic(this, &ULxBackpackWidget::SortingOfItems);
	if (CloseButton) CloseButton->OnClicked.RemoveDynamic(this, &ULxBackpackWidget::HandleCloseButtonClicked);
	UnbindTransaction();
	RefreshBackpackSummary();
	Super::NativeDestruct();
}

void ULxBackpackWidget::UpdatedBackpack()
{
	if (CharacterTransaction == nullptr)
	{
		m_vItemSlotList.Reset();
		m_vEquipmentSlotList.Reset();
		PendingEquipmentSlotBindingList.Reset();
		RefreshBackpackSummary();
		PresentBackpackItems(GetItemUIDataList());
		PresentEquipmentSlots(GetEquipmentUIDataList());
		return;
	}

	TArray<ULxItemSlotData*> BackpackItems;
	CharacterTransaction->GetAllBackpackItems(BackpackItems);
	HandleBackpackItemsChanged(BackpackItems);

	TArray<ULxItemSlotData*> EquipmentSlots;
	CharacterTransaction->GetAllEquipment(EquipmentSlots);
	HandleEquipmentSlotsChanged(EquipmentSlots);
}

void ULxBackpackWidget::SortingOfItems()
{
	if (CharacterTransaction)
	{
		// 操作入口也走角色数据事务接口组件，排序后的刷新由中转事件回流。
		CharacterTransaction->SortingOfItems();
	}
}

TArray<UObject*> ULxBackpackWidget::GetItemUIDataList()
{
	TArray<UObject*> ItemUIDataList;
	for (ULxItemSlotData* ItemSlot : m_vItemSlotList)
	{
		ULxItemUIData* ItemUIData = NewObject<ULxItemUIData>(this);
		ItemUIData->m_pSlotData = ItemSlot;
		ItemUIData->ItemOwnerWindow = this;
		ItemUIDataList.Add(ItemUIData);
	}
	return ItemUIDataList;
}

TArray<UObject*> ULxBackpackWidget::GetEquipmentUIDataList()
{


	TArray<UObject*> EquipmentUIDataList;
	for (ULxItemSlotData* EquipmentSlot : m_vEquipmentSlotList)
	{
		ULxItemUIData* EquipmentUIData = NewObject<ULxItemUIData>(this);
		EquipmentUIData->m_pSlotData = EquipmentSlot;
		EquipmentUIData->ItemOwnerWindow = this;
		EquipmentUIDataList.Add(EquipmentUIData);
	}
	return EquipmentUIDataList;
}

bool ULxBackpackWidget::BindEquipmentSlotToItemGrid(ULxItemGridWidget* ItemGridWidget, FGameplayTag EquipmentTypeTag)
{
	if (ItemGridWidget == nullptr)
	{
		return false;
	}

	for (int32 SlotIndex = 0; SlotIndex < PendingEquipmentSlotBindingList.Num(); ++SlotIndex)
	{
		ULxItemSlotData* SlotData = PendingEquipmentSlotBindingList[SlotIndex];
		if (SlotData == nullptr || SlotData->GetItemTypeTag() != EquipmentTypeTag)
		{
			continue;
		}

		ItemGridWidget->SetItemSlotData(SlotData);
		ItemGridWidget->SetItemOwnerWindow(this);
		ItemGridWidget->SetVisibility(ESlateVisibility::Visible);
		PendingEquipmentSlotBindingList.RemoveAt(SlotIndex);
		return true;
	}

	ItemGridWidget->SetItemSlotData(nullptr);
	ItemGridWidget->SetVisibility(ESlateVisibility::Collapsed);
	return false;
}

void ULxBackpackWidget::SwitchItemType(ELxItemType NewType)
{
	CurrentItemType = NewType < ELxItemType::ItemSizeMax ? NewType : ELxItemType::None;
	RefreshItemTypeButtonStyles();
	TArray<ULxItemSlotData*> BackpackItems;
	if (CharacterTransaction)
	{
		CharacterTransaction->GetAllBackpackItems(BackpackItems);
	}
	HandleBackpackItemsChanged(BackpackItems);
}

void ULxBackpackWidget::BindTransaction(ULxCharacterDataTransactionComponent* InTransaction)
{
	if (CharacterTransaction == InTransaction)
	{
		return;
	}

	UnbindTransaction();
	CharacterTransaction = InTransaction;

	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnBackpackItemChanged.RemoveAll(this);
	CharacterTransaction->OnBackpackItemChanged.AddUObject(this, &ULxBackpackWidget::HandleBackpackItemsChanged);
	CharacterTransaction->OnAppearanceChanged.RemoveAll(this);
	CharacterTransaction->OnAppearanceChanged.AddUObject(this, &ULxBackpackWidget::HandleEquipmentSlotsChanged);
}

void ULxBackpackWidget::UnbindTransaction()
{
	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnBackpackItemChanged.RemoveAll(this);
	CharacterTransaction->OnAppearanceChanged.RemoveAll(this);
	CharacterTransaction = nullptr;
}

void ULxBackpackWidget::HandleBackpackItemsChanged(const TArray<ULxItemSlotData*>& BackpackItems)
{
	m_vItemSlotList.Reset();
	for (ULxItemSlotData* SlotData : BackpackItems)
	{
		// 每次数据变化都重新应用当前分类，全部分类保留空槽位用于拖放。
		if (CurrentItemType == ELxItemType::None
			|| (SlotData && SlotData->IsValid() && SlotData->GetItem()->ItemType() == CurrentItemType))
		{
			m_vItemSlotList.Add(SlotData);
		}
	}
	bBackpackDisplayPending = true;
	RequestUIRefresh();
}

void ULxBackpackWidget::HandleEquipmentSlotsChanged(const TArray<ULxItemSlotData*>& EquipmentSlots)
{
	m_vEquipmentSlotList.Reset();
	PendingEquipmentSlotBindingList.Reset();
	for (ULxItemSlotData* SlotData : EquipmentSlots)
	{
		m_vEquipmentSlotList.Add(SlotData);
		PendingEquipmentSlotBindingList.Add(SlotData);
	}
	bEquipmentDisplayPending = true;
	RequestUIRefresh();
}

void ULxBackpackWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (bBackpackDisplayPending)
	{
		bBackpackDisplayPending = false;
		RefreshBackpackSummary();
		PresentBackpackItems(GetItemUIDataList());
	}
	if (bEquipmentDisplayPending)
	{
		bEquipmentDisplayPending = false;
		PresentEquipmentSlots(GetEquipmentUIDataList());
	}
}

void ULxBackpackWidget::PresentBackpackItems(const TArray<UObject*>& Items)
{
	OnItemListUpdated(Items);
}

void ULxBackpackWidget::PresentEquipmentSlots(const TArray<UObject*>& Slots)
{
	OnEquipmentListUpdated(Slots);
	OnEquipmentSlotBindingRequested();
}
