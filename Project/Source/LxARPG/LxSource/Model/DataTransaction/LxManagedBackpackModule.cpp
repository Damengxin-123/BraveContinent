#include "LxManagedBackpackModule.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxShortcutSaveData.h"
#include "LxManagedExchange.h"
#include "LxCharacterItemManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "Misc/ScopeExit.h"

#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "Algo/Sort.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 查找第一个空背包槽位。 */
	ULxItemSlotData* ManagedFindEmptyBackpackSlot(const TArray<TObjectPtr<ULxItemSlotData>>& InSlots)
	{
		for (ULxItemSlotData* Slot : InSlots)
		{
			if (Slot != nullptr && !Slot->IsValid())
			{
				return Slot;
			}
		}
		return nullptr;
	}

	/** 判断物品对象是否匹配指定标签 ID。 */
	bool ManagedItemMatches(ULxItemBase* InItem, FGameplayTag InItemIDTag)
	{
		return InItem != nullptr
			&& InItem->ItemIsValid()
			&& InItem->ItemIDTag() == InItemIDTag;
	}
}

void ULxManagedBackpackModule::OnModuleInitialize()
{
	InitializeBackpack();
}

void ULxManagedBackpackModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ULxManagedBackpackModule, ReplicatedBackpackSlots);
	DOREPLIFETIME(ULxManagedBackpackModule, bHasDimensionalSatchel);
}

bool ULxManagedBackpackModule::AddItemByTagID(FGameplayTag InItemIDTag, int32 InItemCount)
{
	if (!InItemIDTag.IsValid() || InItemCount <= 0)
	{
		return false;
	}

	if (AActor* OwnerActor = GetOwner(); OwnerActor && !OwnerActor->HasAuthority())
	{
		if (ULxCharacterItemManagementComponent* OwnerItemManager = GetItemManager())
		{
			OwnerItemManager->ServerAddBackpackItems({FLxItemQuote(InItemIDTag, InItemCount)});
		}
		return true;
	}

	const FLxItemInformationBase* ItemConfig = LxItemConfig::GetItemData(InItemIDTag);
	if (ItemConfig == nullptr || ItemConfig->ItemCountMax <= 0)
	{
		return false;
	}

	if (m_vBackpackSlots.IsEmpty())
	{
		InitializeBackpack();
	}

	CleanupInvalidItems();

	const int32 MaxStackCount = ItemConfig->ItemCountMax;
	// 多个32位堆叠的容量合计使用64位，避免高堆叠上限使容量检查溢出。
	int64 AvailableCount = 0;
	int32 EmptySlotCount = 0;

	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot == nullptr)
		{
			continue;
		}

		if (!Slot->IsValid())
		{
			++EmptySlotCount;
			continue;
		}

		ULxItemBase* ExistingItem = Slot->GetItem();
		if (ManagedItemMatches(ExistingItem, InItemIDTag) && ExistingItem->ItemIsStackable())
		{
			AvailableCount += FMath::Max(0, MaxStackCount - ExistingItem->ItemCount());
		}
	}

	AvailableCount += static_cast<int64>(EmptySlotCount) * MaxStackCount;
	if (AvailableCount < InItemCount)
	{
		return false;
	}

	int32 RemainingCount = InItemCount;

	// 先把新增数量堆叠到已有背包槽位中的同类物品里，保持数量变化事件从物品对象发出。
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (RemainingCount <= 0)
		{
			break;
		}

		if (Slot == nullptr || !Slot->IsValid())
		{
			continue;
		}

		ULxItemBase* ExistingItem = Slot->GetItem();
		if (!ManagedItemMatches(ExistingItem, InItemIDTag) || !ExistingItem->ItemIsStackable())
		{
			continue;
		}

		const int32 StackableCount = FMath::Min(RemainingCount, MaxStackCount - ExistingItem->ItemCount());
		if (StackableCount <= 0)
		{
			continue;
		}

		ULxItemBase* IncomingStack = ULxItemBase::CreateItemObject(this, FLxItemQuote(InItemIDTag, StackableCount));
		if (IncomingStack == nullptr || !IncomingStack->ItemIsValid())
		{
			return false;
		}

		ExistingItem->ItemStack(IncomingStack);
		RemainingCount -= StackableCount - IncomingStack->ItemCount();
	}

	// 剩余数量按最大堆叠数拆分为多个物品对象放入空槽位。
	while (RemainingCount > 0)
	{
		ULxItemSlotData* EmptySlot = ManagedFindEmptyBackpackSlot(m_vBackpackSlots);
		if (EmptySlot == nullptr)
		{
			break;
		}

		const int32 NewStackCount = FMath::Min(RemainingCount, MaxStackCount);
		ULxItemBase* NewItem = ULxItemBase::CreateItemObject(this, FLxItemQuote(InItemIDTag, NewStackCount));
		if (NewItem == nullptr || !NewItem->ItemIsValid())
		{
			return false;
		}

		if (!EmptySlot->SetItem(NewItem))
		{
			return false;
		}

		RemainingCount -= NewStackCount;
	}

	CleanupInvalidItems();
	RefreshTrackedBindings();
	OnDataChange.Broadcast();
	SyncReplicatedBackpackSlots();
	return RemainingCount <= 0;
}

bool ULxManagedBackpackModule::CanAddItemList(const TArray<FLxItemQuote>& InItemList) const
{
	if (InItemList.IsEmpty())
	{
		return false;
	}

	TMap<FGameplayTag, int64> RequiredCountMap;
	TMap<FGameplayTag, int64> ExistingStackSpaceMap;
	TMap<FGameplayTag, int32> MaxStackCountMap;
	int32 EmptySlotCount = 0;

	for (const FLxItemQuote& ItemQuote : InItemList)
	{
		if (!ItemQuote.ItemIDTag.IsValid() || ItemQuote.ItemCount <= 0)
		{
			return false;
		}

		const FLxItemInformationBase* ItemConfig = LxItemConfig::GetItemData(ItemQuote.ItemIDTag);
		if (ItemConfig == nullptr || ItemConfig->ItemCountMax <= 0)
		{
			return false;
		}

		RequiredCountMap.FindOrAdd(ItemQuote.ItemIDTag) += ItemQuote.ItemCount;
		MaxStackCountMap.FindOrAdd(ItemQuote.ItemIDTag) = ItemConfig->ItemCountMax;
	}

	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot == nullptr || !Slot->IsValid())
		{
			++EmptySlotCount;
			continue;
		}

		ULxItemBase* ExistingItem = Slot->GetItem();
		if (!ExistingItem->ItemIsStackable())
		{
			continue;
		}

		const FGameplayTag ItemKey = ExistingItem->ItemIDTag();
		if (const int32* MaxStackCount = MaxStackCountMap.Find(ItemKey))
		{
			ExistingStackSpaceMap.FindOrAdd(ItemKey) += FMath::Max(0, *MaxStackCount - ExistingItem->ItemCount());
		}
	}

	int64 RequiredEmptySlotCount = 0;
	for (const TPair<FGameplayTag, int64>& RequiredPair : RequiredCountMap)
	{
		const int64 ExistingStackSpace = ExistingStackSpaceMap.FindRef(RequiredPair.Key);
		const int64 RemainingCount = FMath::Max<int64>(0, RequiredPair.Value - ExistingStackSpace);
		if (RemainingCount <= 0)
		{
			continue;
		}

		const int32 MaxStackCount = MaxStackCountMap.FindRef(RequiredPair.Key);
		RequiredEmptySlotCount += FMath::DivideAndRoundUp(RemainingCount, static_cast<int64>(MaxStackCount));
	}

	return RequiredEmptySlotCount <= EmptySlotCount;
}

bool ULxManagedBackpackModule::AddItemList(const TArray<FLxItemQuote>& InItemList)
{
	if (LxSafeItemOperations::IsContainerBusy(this)) return false;
	if (!CanAddItemList(InItemList))
	{
		return false;
	}

	for (const FLxItemQuote& ItemQuote : InItemList)
	{
		if (!AddItemByTagID(ItemQuote.ItemIDTag, ItemQuote.ItemCount))
		{
			return false;
		}
	}
	return true;
}

bool ULxManagedBackpackModule::CheckHaveItemList(const TArray<FLxItemQuote>& InItemList) const
{
	if (InItemList.IsEmpty())
	{
		return false;
	}

	// 同类物品可分布在多个堆叠，批次总需求不能缩回单堆的32位范围。
	TMap<FGameplayTag, int64> RequiredCountMap;
	for (const FLxItemQuote& ItemQuote : InItemList)
	{
		if (!ItemQuote.ItemIDTag.IsValid() || ItemQuote.ItemCount <= 0)
		{
			return false;
		}

		RequiredCountMap.FindOrAdd(ItemQuote.ItemIDTag) += ItemQuote.ItemCount;
	}

	for (const TPair<FGameplayTag, int64>& RequiredPair : RequiredCountMap)
	{
		if (!CheckHaveItem(RequiredPair.Key, RequiredPair.Value))
		{
			return false;
		}
	}
	return true;
}

bool ULxManagedBackpackModule::RemoveItemList(const TArray<FLxItemQuote>& InItemList)
{
	if (LxSafeItemOperations::IsContainerBusy(this)) return false;
	if (!CheckHaveItemList(InItemList))
	{
		return false;
	}

	TMap<FGameplayTag, int64> RequiredCountMap;
	for (const FLxItemQuote& ItemQuote : InItemList)
	{
		RequiredCountMap.FindOrAdd(ItemQuote.ItemIDTag) += ItemQuote.ItemCount;
	}

	for (const TPair<FGameplayTag, int64>& RequiredPair : RequiredCountMap)
	{
		if (!RemoveItemAt(RequiredPair.Key, RequiredPair.Value))
		{
			return false;
		}
	}
	return true;
}

bool ULxManagedBackpackModule::RemoveItemAt(FGameplayTag InItemIDTag, int64 InItemCount)
{
	if (!CheckHaveItem(InItemIDTag, InItemCount))
	{
		return false;
	}

	BeginSafeItemBatch();
	ON_SCOPE_EXIT { EndSafeItemBatch(); };
	int64 RemainingRemoveCount = InItemCount;
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (!Slot || !ManagedItemMatches(Slot->GetItem(), InItemIDTag)) continue;
		ULxItemBase* Item = Slot->GetItem();
		const int32 Previous = Item->ItemCount();
		const int32 Removed = static_cast<int32>(FMath::Min<int64>(RemainingRemoveCount, Previous));
		const int32 Remaining = Previous - Removed;
		if (!Item->SetItemCountSafely(Remaining, false)) return false;
		if (Remaining == 0) Slot->ClearItem();
		Item->BroadcastItemCountChanged();
		RemainingRemoveCount -= Removed;
		if (RemainingRemoveCount == 0) break;
	}

	return true;
}

bool ULxManagedBackpackModule::CheckHaveItem(FGameplayTag InItemIDTag, int64 InItemCount) const
{
	if (!InItemIDTag.IsValid() || InItemCount <= 0)
	{
		return false;
	}

	int64 FoundCount = 0;
	for (ULxItemBase* Item : m_vItemList)
	{
		if (ManagedItemMatches(Item, InItemIDTag))
		{
			FoundCount += Item->ItemCount();
			if (FoundCount >= InItemCount)
			{
				return true;
			}
		}
	}
	return false;
}

void ULxManagedBackpackModule::SortingOfItems()
{
	if (LxSafeItemOperations::IsContainerBusy(this)) return;
	// 整理先清空再重排，期间禁止槽位回调重建物品缓存或向界面发布临时空背包。
	BeginSafeItemBatch();
	CleanupInvalidItems();

	Algo::Sort(m_vItemList, [](const TObjectPtr<ULxItemBase>& Left, const TObjectPtr<ULxItemBase>& Right)
	{
		if (Left == nullptr || Right == nullptr)
		{
			return Left != nullptr;
		}
		return *Left < *Right;
	});

	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot)
		{
			Slot->ClearItem();
		}
	}

	for (int32 Index = 0; Index < m_vItemList.Num() && Index < m_vBackpackSlots.Num(); ++Index)
	{
		if (m_vBackpackSlots[Index])
		{
			m_vBackpackSlots[Index]->SetItem(m_vItemList[Index]);
		}
	}

	EndSafeItemBatch();
}

TArray<TObjectPtr<ULxItemSlotData>>& ULxManagedBackpackModule::GetAllItems()
{
	return m_vBackpackSlots;
}

ULxItemSlotData* ULxManagedBackpackModule::GetBackpackSlotAt(int32 SlotIndex) const
{
	return m_vBackpackSlots.IsValidIndex(SlotIndex) ? m_vBackpackSlots[SlotIndex] : nullptr;
}

int64 ULxManagedBackpackModule::GetGoldCount() const
{
	int64 GoldCount = 0;
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot && ManagedItemMatches(Slot->GetItem(), LxTag_Item_Material_Currency_Gold))
		{
			GoldCount += static_cast<int64>(Slot->GetItem()->ItemCount());
		}
	}
	return GoldCount;
}

int32 ULxManagedBackpackModule::GetUsedSlotCount() const
{
	int32 UsedSlotCount = 0;
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot && Slot->IsValid()) ++UsedSlotCount;
	}
	return UsedSlotCount;
}

int32 ULxManagedBackpackModule::GetTotalSlotCount() const
{
	return m_vBackpackSlots.Num();
}

bool ULxManagedBackpackModule::MoveBackpackSlot(int32 SourceSlotIndex, int32 TargetSlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	ULxItemSlotData* SourceSlot = GetBackpackSlotAt(SourceSlotIndex);
	ULxItemSlotData* TargetSlot = GetBackpackSlotAt(TargetSlotIndex);
	if (!SourceSlot || !TargetSlot || SourceSlot == TargetSlot)
	{
		return false;
	}

	const ELxItemSlotDropResult DropResult = TargetSlot->ItemEnterToThis(SourceSlot);
	const bool bSucceeded = DropResult == ELxItemSlotDropResult::Swapped
		|| DropResult == ELxItemSlotDropResult::StackedAll
		|| DropResult == ELxItemSlotDropResult::StackedPartial
		|| DropResult == ELxItemSlotDropResult::EnterSuccess;
	if (!bSucceeded)
	{
		return false;
	}

	SyncReplicatedBackpackSlots();
	return true;
}

ULxItemTransferTicket* ULxManagedBackpackModule::BeginSafeExtractItem(int32 SlotIndex, FText& OutReason)
{
	return LxSafeItemOperations::BeginSafeExtract(GetBackpackSlotAt(SlotIndex), OutReason);
}

bool ULxManagedBackpackModule::CanAcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	return LxSafeItemOperations::CanAccept(Ticket, m_vBackpackSlots, OutReason);
}

bool ULxManagedBackpackModule::AcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(Ticket)) return false;
	auto* Source = Ticket->SourceSlot ? Ticket->SourceSlot->GetTypedOuter<ULxManagedBackpackModule>() : nullptr;
	if (Source && (!Source->GetOwner() || !Source->GetOwner()->HasAuthority())) return false;
	// 通用安全转移器只识别旧背包，独立背包自行合并来源与目标的变更通知。
	if (!CanAcceptSafeItem(Ticket, OutReason)) return false;
	if (Source && Source != this) Source->BeginSafeItemBatch();
	BeginSafeItemBatch();
	ON_SCOPE_EXIT
	{
		EndSafeItemBatch();
		if (Source && Source != this) Source->EndSafeItemBatch();
	};
	return LxSafeItemOperations::Accept(Ticket, m_vBackpackSlots, OutReason);
}

bool ULxManagedBackpackModule::SplitItemStack(int32 SlotIndex, int32 Count, FText& OutReason)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	BeginSafeItemBatch();
	ON_SCOPE_EXIT { EndSafeItemBatch(); };
	return LxSafeItemOperations::Split(GetBackpackSlotAt(SlotIndex), m_vBackpackSlots, Count, OutReason);
}

bool ULxManagedBackpackModule::InstallDimensionalSatchel()
{
	constexpr int32 ExtraSlots = 16;
	auto* Character = GetOwner();
	if (!Character || !Character->HasAuthority() || bHasDimensionalSatchel || bInstallingDimensionalSatchel
		|| LxSafeItemOperations::IsContainerBusy(this) || GetTotalSlotCount() > 100000 - ExtraSlots) return false;
	TGuardValue<bool> Guard(bInstallingDimensionalSatchel, true);
	const FGameplayTag Satchel = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.背包扩展"));
	BeginSafeItemBatch();
	ON_SCOPE_EXIT { EndSafeItemBatch(); };
	if (!LxManagedExchange::SpendBackpackItems(Character, this, {FLxItemQuote(Satchel, 1)})) return false;
	const int32 NewCapacity = m_vBackpackSlots.Num() + ExtraSlots;
	m_vBackpackSlots.Reserve(NewCapacity);
	for (int32 Index = m_vBackpackSlots.Num(); Index < NewCapacity; ++Index)
	{
		auto* Slot = NewObject<ULxItemSlotData>(this);
		Slot->SetSlotIndex(Index);
		Slot->InitItemSlot(ELxItemSlotType::Backpack, LxTag_Item, nullptr);
		Slot->OnItemDataChanged.AddUObject(this, &ULxManagedBackpackModule::HandleBackpackSlotChanged);
		m_vBackpackSlots.Add(Slot);
	}
	BackpackSlotCount = NewCapacity;
	RestoreDimensionalSatchel(true);
	return true;
}

void ULxManagedBackpackModule::RestoreDimensionalSatchel(bool bInstalled)
{
	if (bHasDimensionalSatchel == bInstalled) return;
	const auto* Character = GetOwner();
	auto* Data = GetItemManager();
	if (!Data || !Character->HasAuthority()) return;
	bHasDimensionalSatchel = bInstalled;
	FLxEffectPackage CarryWeight;
	CarryWeight.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
	CarryWeight.SourceContext.SourceActor = GetOwner();
	CarryWeight.SourceContext.SourceName = TEXT("次元扩展行囊");
	CarryWeight.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	if (bInstalled)
	{
		auto& Modifier = CarryWeight.AttributeModifierEffects.AddDefaulted_GetRef();
		Modifier.AttributeIDTag = LxTag_Attribute_Action_CarryWeight;
		Modifier.ModifierValue = 50.00f;
	}
	Data->ApplyItemEffects(CarryWeight);
}

void ULxManagedBackpackModule::BeginSafeItemBatch()
{
	++SafeItemBatchDepth;
}

void ULxManagedBackpackModule::EndSafeItemBatch()
{
	if (SafeItemBatchDepth <= 0) return;
	if (--SafeItemBatchDepth > 0) return;
	CleanupInvalidItems();
	RefreshTrackedBindings();
	OnDataChange.Broadcast();
	SyncReplicatedBackpackSlots();
}

void ULxManagedBackpackModule::SyncReplicatedBackpackSlots()
{
	if (SafeItemBatchDepth > 0 || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	// 完整采集成功后再替换网络快照，避免失败时向客户端发送部分容器。
	TArray<FLxItemSaveRecord> Snapshot;
	Snapshot.Reserve(m_vBackpackSlots.Num());
	for (ULxItemSlotData* SlotData : m_vBackpackSlots)
	{
		FLxItemSaveRecord Record;
        if (!LxItemSaveData::CaptureItem(SlotData ? SlotData->GetItem() : nullptr, Record)) return;
        Snapshot.Add(MoveTemp(Record));
	}
    ReplicatedBackpackSlots = MoveTemp(Snapshot);
}

void ULxManagedBackpackModule::NotifyItemUsedFromSlot(ULxItemBase* UsedItem)
{
	if (UsedItem == nullptr)
	{
		return;
	}

	OnItemUsed.Broadcast(UsedItem);
	OnDataChange.Broadcast();
}

void ULxManagedBackpackModule::HandleTrackedItemCountChanged(ULxItemBase* Item)
{
	if (SafeItemBatchDepth > 0) return;
	CleanupInvalidItems();
	RefreshTrackedBindings();
	OnDataChange.Broadcast();
	SyncReplicatedBackpackSlots();
}

void ULxManagedBackpackModule::HandleBackpackSlotChanged(ULxItemBase* InItemData)
{
	if (SafeItemBatchDepth > 0) return;
	CleanupInvalidItems();
	RefreshTrackedBindings();
	OnDataChange.Broadcast();
	SyncReplicatedBackpackSlots();
}

void ULxManagedBackpackModule::RefreshTrackedBindings()
{
	// 先解除所有旧实例监听，确保移入仓库的物品不再回调来源背包。
	for (ULxItemBase* Item : TrackedItems)
	{
		if (!Item) continue;
		Item->OnItemCountChanged.RemoveAll(this);
		Item->OnItemUseSucceeded.RemoveAll(this);
	}
	TrackedItems.Reset();
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot == nullptr)
		{
			continue;
		}

		Slot->OnItemDataChanged.RemoveAll(this);
		Slot->OnItemDataChanged.AddUObject(this, &ULxManagedBackpackModule::HandleBackpackSlotChanged);

		if (Slot->GetItem() != nullptr)
		{
			Slot->GetItem()->OnItemCountChanged.RemoveAll(this);
			Slot->GetItem()->OnItemCountChanged.AddUObject(this, &ULxManagedBackpackModule::HandleTrackedItemCountChanged);
			Slot->GetItem()->OnItemUseSucceeded.RemoveAll(this);
			Slot->GetItem()->OnItemUseSucceeded.AddUObject(this, &ULxManagedBackpackModule::NotifyItemUsedFromSlot);
			TrackedItems.AddUnique(Slot->GetItem());
		}
	}
}

void ULxManagedBackpackModule::CleanupInvalidItems()
{
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot != nullptr && Slot->GetItem() != nullptr && !Slot->GetItem()->ItemIsValid())
		{
			Slot->ClearItem();
		}
	}

	m_vItemList.Reset();
	for (ULxItemSlotData* Slot : m_vBackpackSlots)
	{
		if (Slot != nullptr && Slot->GetItem() != nullptr && Slot->GetItem()->ItemIsValid())
		{
			m_vItemList.AddUnique(Slot->GetItem());
		}
	}
}

void ULxManagedBackpackModule::InitializeBackpack()
{
	// 扩缩容后旧格子可能仍被拖拽或列表条目引用，必须解除其模块监听。
	for (ULxItemSlotData* OldSlot : m_vBackpackSlots)
	{
		if (OldSlot) OldSlot->OnItemDataChanged.RemoveAll(this);
	}
	m_vBackpackSlots.Empty();
	m_vItemList.Empty();

	for (int32 Index = 0; Index < BackpackSlotCount; ++Index)
	{
		ULxItemSlotData* NewSlot = NewObject<ULxItemSlotData>(this);
		NewSlot->SetSlotIndex(Index);
		NewSlot->InitItemSlot(ELxItemSlotType::Backpack, LxTag_Item, nullptr);
		NewSlot->OnItemDataChanged.AddUObject(this, &ULxManagedBackpackModule::HandleBackpackSlotChanged);
		m_vBackpackSlots.Add(NewSlot);
	}
}

void ULxManagedBackpackModule::ApplyReplicatedBackpackSlots()
{
	// 复制会替换物品实例，先保留快捷栏来源，再按真实槽位重新绑定。
	auto* Data = GetItemManager() ? GetItemManager()->GetTransaction() : nullptr;
	TArray<FLxShortcutSaveRecord> Bindings;
	if (Data) Data->CaptureLANShortcuts(Bindings);

	// 网络快照包含全部空槽位，数组长度就是服务端真实容量，允许恢复较小容量。
	BeginSafeItemBatch();
	const int32 DesiredSlotCount = ReplicatedBackpackSlots.Num();
	if (m_vBackpackSlots.Num() != DesiredSlotCount)
	{
		BackpackSlotCount = DesiredSlotCount;
		InitializeBackpack();
	}

	for (int32 Index = 0; Index < m_vBackpackSlots.Num(); ++Index)
	{
		ULxItemSlotData* SlotData = m_vBackpackSlots[Index];
		if (!SlotData)
		{
			continue;
		}

		SlotData->SetSlotIndex(Index);
		if (!ReplicatedBackpackSlots.IsValidIndex(Index)
			|| !ReplicatedBackpackSlots[Index].ItemIDTag.IsValid()
			|| ReplicatedBackpackSlots[Index].ItemCount <= 0)
		{
			SlotData->ClearItem();
			continue;
		}

		ULxItemBase* NewItem = LxItemSaveData::CreateItem(this, ReplicatedBackpackSlots[Index]);
		if (NewItem)
		{
			SlotData->SetItem(NewItem);
		}
		else
		{
			SlotData->ClearItem();
		}
	}

	// 完整恢复后只发布最终概况，避免逐格替换时展示临时金币或容量。
	if (Data && !Bindings.IsEmpty()) Data->RestoreLANShortcuts(Bindings);
	EndSafeItemBatch();
}

void ULxManagedBackpackModule::OnRep_BackpackSlots()
{
	ApplyReplicatedBackpackSlots();
}

bool ULxManagedBackpackModule::RestoreBackpackSaveData(int32 InSlotCount,
	const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply)
{
	if (bApply && LxSafeItemOperations::IsContainerBusy(this)) return false;
	if ((GetOwner() && !GetOwner()->HasAuthority()) || InSlotCount < 0 || InSlotCount > 100000)
	{
		return false;
	}
	TArray<TObjectPtr<ULxItemSlotData>> RestoredSlots;
	RestoredSlots.Reserve(InSlotCount);
	for (int32 Index = 0; Index < InSlotCount; ++Index)
	{
		ULxItemSlotData* Slot = NewObject<ULxItemSlotData>(this);
		Slot->SetSlotIndex(Index);
		Slot->InitItemSlot(ELxItemSlotType::Backpack, LxTag_Item, nullptr);
		RestoredSlots.Add(Slot);
	}
	if (!LxItemSaveData::RestoreSlots(this, InSlots, RestoredSlots))
	{
		return false;
	}
	if (!bApply)
	{
		return true;
	}
	for (ULxItemSlotData* OldSlot : m_vBackpackSlots)
	{
		if (OldSlot)
		{
			OldSlot->OnItemDataChanged.RemoveAll(this);
			if (ULxItemBase* OldItem = OldSlot->GetItem())
			{
				OldItem->OnItemCountChanged.RemoveAll(this);
				OldItem->OnItemUseSucceeded.RemoveAll(this);
			}
		}
	}
	BackpackSlotCount = InSlotCount;
	m_vBackpackSlots = MoveTemp(RestoredSlots);
	CleanupInvalidItems();
	RefreshTrackedBindings();
	SyncReplicatedBackpackSlots();
	OnDataChange.Broadcast();
	return true;
}
