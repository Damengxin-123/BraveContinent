#include "LxManagedExchange.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxManagedBackpackModule.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "UObject/StrongObjectPtr.h"
namespace
{
	/** 单个真实槽位的交易前后状态；所有创建和容量验证先于数据写入。 */
	struct FManagedSlotState
	{
		/** 保持槽位及其原实例存活，通知回调触发回收也不影响提交。 */
		TStrongObjectPtr<ULxItemSlotData> Slot;
		/** 保留交易前完整对象，失败时从未移除该引用。 */
		TStrongObjectPtr<ULxItemBase> OriginalItem;
		/** 交易完成后该槽位持有的原实例或预先创建的完整实例。 */
		TStrongObjectPtr<ULxItemBase> FinalItem;
		/** 来源的完整属性快照，用于最终检查。 */
		FLxItemSaveRecord OriginalRecord;
		/** 提交时写入的最终堆叠数量。 */
		int32 FinalCount = 0;
	};

	/** 商品、金币和背包槽位共同组成的全量交易计划。 */
	struct FManagedExchangePlan
	{
		/** 真实背包模块；负责最终的一次批量刷新。 */
		ULxManagedBackpackModule* Backpack = nullptr;
		/** 参与背包事务的商人或兑换交互对象。 */
		UObject* OperationOwner = nullptr;
		/** 所有背包槽位和本次商品槽位的完整最终状态。 */
		TArray<FManagedSlotState> States;
		/** 需要从商城迁移到背包的有限库存原实例。 */
		ULxItemBase* MigratingItem = nullptr;

		/** 采集真实槽位，拒绝忙碌容器、错误格子和重复对象引用。 */
		bool Initialize(UObject* InOperationOwner, ULxManagedBackpackModule* InBackpack, bool bReadOnly = false)
		{
			OperationOwner = InOperationOwner;
			Backpack = InBackpack;
			if (!OperationOwner || !Backpack || (!bReadOnly && (LxSafeItemOperations::IsContainerBusy(OperationOwner)
				|| LxSafeItemOperations::IsContainerBusy(Backpack)))) return false;
			TSet<ULxItemSlotData*> Slots;
			TSet<ULxItemBase*> Items;
			for (ULxItemSlotData* Slot : Backpack->GetAllItems())
			{
				if (!Slot || Slot->GetSlotType() != ELxItemSlotType::Backpack
					|| Slot->GetTypedOuter<ULxManagedBackpackModule>() != Backpack || Slots.Contains(Slot)
					|| (!bReadOnly && LxSafeItemOperations::IsSlotBusy(Slot))) return false;
				Slots.Add(Slot);
				ULxItemBase* Item = Slot->GetItem();
				if (Item && (!Item->ItemIsValid() || Items.Contains(Item))) return false;
				if (Item) Items.Add(Item);
				FManagedSlotState& State = States.AddDefaulted_GetRef();
				State.Slot.Reset(Slot);
				State.OriginalItem.Reset(Item);
				State.FinalItem.Reset(Item);
				State.FinalCount = Item ? Item->ItemCount() : 0;
				if (!LxItemSaveData::CaptureItem(Item, State.OriginalRecord)) return false;
			}
			return !States.IsEmpty();
		}

		/** 按精确物品标识从虚拟背包扣除金币或材料。 */
		bool RemoveItem(FGameplayTag ItemID, int32 Count)
		{
			if (Count <= 0) return true;
			if (!ItemID.IsValid()) return false;
			int64 Available = 0;
			for (const FManagedSlotState& State : States)
				if (State.FinalItem && State.FinalItem->ItemIDTag() == ItemID) Available += State.FinalCount;
			if (Available < Count) return false;
			int32 Remaining = Count;
			for (FManagedSlotState& State : States)
			{
				if (!State.FinalItem || State.FinalItem->ItemIDTag() != ItemID) continue;
				const int32 Removed = FMath::Min(Remaining, State.FinalCount);
				if (Removed > 0 && !State.Slot->ItemIsLeave()) return false;
				State.FinalCount -= Removed;
				Remaining -= Removed;
				if (State.FinalCount == 0) State.FinalItem.Reset();
				if (Remaining == 0) break;
			}
			return Remaining == 0;
		}

		/** 仅允许完整属性相同的普通物品合并，装备始终保持独立身份。 */
		bool CanMerge(const FLxItemSaveRecord& Record, const FManagedSlotState& State) const
		{
			if (!State.FinalItem || State.FinalItem->ItemType() == ELxItemType::Equipment) return false;
			FLxItemSaveRecord Existing;
			if (!LxItemSaveData::CaptureItem(State.FinalItem.Get(), Existing)) return false;
			FLxItemSaveRecord Comparable = Record;
			Comparable.ItemCount = Existing.ItemCount;
			return FLxItemSaveRecord::StaticStruct()->CompareScriptStruct(&Existing, &Comparable, 0);
		}

		/** 先合并同属性堆叠，再预先构建所有新增实例，容量不足时丢弃计划。 */
		bool AddRecord(const FLxItemSaveRecord& Record, ULxItemBase* Original = nullptr, ULxItemSlotData* OnlySlot = nullptr)
		{
			ULxItemBase* Prototype = Original;
			TStrongObjectPtr<ULxItemBase> CreatedPrototype;
			if (!Prototype)
			{
				FLxItemSaveRecord Single = Record;
				Single.ItemCount = 1;
				CreatedPrototype.Reset(LxItemSaveData::CreateItem(Backpack, Single));
				Prototype = CreatedPrototype.Get();
			}
			if (!LxSafeItemOperations::IsSupportedItem(Prototype) || Record.ItemCount <= 0) return false;
			const int32 Maximum = Prototype->ItemType() == ELxItemType::Equipment ? 1 : Prototype->ItemInformation().ItemCountMax;
			if (Maximum <= 0 || (Prototype->ItemType() == ELxItemType::Equipment && Record.ItemCount != 1)) return false;
			int32 Remaining = Record.ItemCount;
			for (FManagedSlotState& State : States)
			{
				if (OnlySlot && State.Slot.Get() != OnlySlot) continue;
				if (State.Slot->GetSlotType() != ELxItemSlotType::Backpack || !State.Slot->ItemIsEnter()
					|| !Record.ItemIDTag.MatchesTag(State.Slot->GetItemTypeTag()) || !CanMerge(Record, State)) continue;
				const int32 Added = FMath::Min(Remaining, FMath::Max(0, Maximum - State.FinalCount));
				State.FinalCount += Added;
				Remaining -= Added;
				if (Remaining == 0) return true;
			}
			for (FManagedSlotState& State : States)
			{
				if (OnlySlot && State.Slot.Get() != OnlySlot) continue;
				if (State.Slot->GetSlotType() != ELxItemSlotType::Backpack || State.FinalItem
					|| !State.Slot->ItemIsEnter() || !Record.ItemIDTag.MatchesTag(State.Slot->GetItemTypeTag())) continue;
				const int32 Added = FMath::Min(Remaining, Maximum);
				if (Original)
				{
					State.FinalItem.Reset(Original);
					Original = nullptr;
				}
				else
				{
					FLxItemSaveRecord NewRecord = Record;
					NewRecord.ItemCount = Added;
					State.FinalItem.Reset(LxItemSaveData::CreateItem(Backpack, NewRecord));
					if (!State.FinalItem || !State.FinalItem->CanSetItemCountSafely(Added)) return false;
				}
				State.FinalCount = Added;
				Remaining -= Added;
				if (Remaining == 0) return true;
			}
			return false;
		}

		/** 校验原槽位仍为规划时的完整状态，随后统一写入并发布最终状态。 */
		bool Commit(TFunctionRef<bool()> SaveWorld = [] { return true; })
		{
			TArray<UObject*> Containers = {OperationOwner, Backpack};
			/** 通知回调可以触发回收，因此锁住的容器也持有强引用直到通知结束。 */
			TArray<TStrongObjectPtr<UObject>> ProtectedContainers;
			/** 保留最终容器中的实例，移除的金币和售出物品才需要归零。 */
			TSet<ULxItemBase*> RetainedItems;
			for (const FManagedSlotState& State : States) if (State.FinalItem) RetainedItems.Add(State.FinalItem.Get());
			for (const FManagedSlotState& State : States)
			{
				FLxItemSaveRecord CurrentRecord;
				if (State.Slot->GetItem() != State.OriginalItem.Get()
					|| !LxItemSaveData::CaptureItem(State.Slot->GetItem(), CurrentRecord)
					|| !FLxItemSaveRecord::StaticStruct()->CompareScriptStruct(&CurrentRecord, &State.OriginalRecord, 0)
					|| (State.FinalItem && !State.FinalItem->CanSetItemCountSafely(State.FinalCount))
					|| (State.OriginalItem && !RetainedItems.Contains(State.OriginalItem.Get())
						&& !State.OriginalItem->CanSetItemCountSafely(0))) return false;
				Containers.AddUnique(State.Slot->GetOuter());
				if (State.OriginalItem) Containers.AddUnique(State.OriginalItem->GetOuter());
			}
			for (UObject* Container : Containers) ProtectedContainers.Emplace(Container);
			if (!LxSafeItemOperations::AcquireContainerOperationLocks(Containers)) return false;
			/** 无论提前失败还是通知结束，都释放金币与物品共用的容器锁。 */
			struct FUnlock
			{
				/** 当前交易持有的全部容器。 */
				TArray<UObject*>& Containers;
				/** 释放本作用域持有的锁。 */
				~FUnlock() { LxSafeItemOperations::ReleaseContainerOperationLocks(Containers); }
			} Unlock{Containers};
			if (MigratingItem)
			{
				bool bPlacedOriginal = false;
				for (const FManagedSlotState& State : States)
					bPlacedOriginal |= State.Slot->GetSlotType() == ELxItemSlotType::Backpack && State.FinalItem.Get() == MigratingItem;
				if (bPlacedOriginal && MigratingItem->GetOuter() != Backpack)
				{
					constexpr ERenameFlags Flags = REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty;
					if (!MigratingItem->Rename(nullptr, Backpack, Flags | REN_Test)
						|| !MigratingItem->Rename(nullptr, Backpack, Flags)) return false;
				}
			}
			// 世界物品变更计划无迁移实例，此时所有失败检查已完成。
			if (!SaveWorld()) return false;
			Backpack->BeginSafeItemBatch();
			/** 数量事件在全部槽位写入后去重发布，快捷引用也能失效已售出物品。 */
			TSet<ULxItemBase*> CountChangedItems;
			for (FManagedSlotState& State : States)
			{
				if (State.FinalItem && State.FinalItem->ItemCount() != State.FinalCount)
				{
					State.FinalItem->SetItemCountSafely(State.FinalCount, false);
					CountChangedItems.Add(State.FinalItem.Get());
				}
				if (State.OriginalItem && !RetainedItems.Contains(State.OriginalItem.Get()))
				{
					State.OriginalItem->SetItemCountSafely(0, false);
					CountChangedItems.Add(State.OriginalItem.Get());
				}
				if (State.FinalItem.Get() == State.OriginalItem.Get()) continue;
				if (State.FinalItem) State.Slot->SetItem(State.FinalItem.Get(), false);
				else State.Slot->ClearItem(false);
			}
			for (ULxItemBase* Item : CountChangedItems) Item->BroadcastItemCountChanged();
			for (FManagedSlotState& State : States)
				if (State.FinalItem.Get() != State.OriginalItem.Get()
					&& (!State.FinalItem || !CountChangedItems.Contains(State.FinalItem.Get()))) State.Slot->NotifyItemDataChanged();
			Backpack->EndSafeItemBatch();
			return true;
		}
	};
	/** 制作和任务共用入包规则，所有成品先加入同一份槽位计划。 */
	bool PlanManagedReward(FManagedExchangePlan& Plan, const FLxItemQuote& Reward, bool bReadOnly)
	{
		if (!Reward.ItemIDTag.IsValid() || Reward.ItemCount <= 0) return false;
		auto* Backpack = Plan.Backpack;
		const auto* Info = LxItemConfig::GetItemData(Reward.ItemIDTag);
		if (!Info || !LxItemQuantity::IsInRange(Info->ItemCountMax)) return false;
		if (Info->ItemType == ELxItemType::Equipment)
		{
			// 每件装备独占一格。预览只计空位，提交前分别创建实例，避免复制标识和随机词条。
			int32 Remaining = Reward.ItemCount;
			for (FManagedSlotState& State : Plan.States)
			{
				if (State.FinalItem || !State.Slot->ItemIsEnter() || !Reward.ItemIDTag.MatchesTag(State.Slot->GetItemTypeTag())) continue;
				if (!bReadOnly)
				{
					State.FinalItem.Reset(ULxItemBase::CreateItemObject(Backpack, FLxItemQuote(Reward.ItemIDTag, 1)));
					if (!LxSafeItemOperations::IsSupportedItem(State.FinalItem.Get())) return false;
					State.FinalCount = 1;
				}
				if (--Remaining == 0) return true;
			}
			return false;
		}
		TStrongObjectPtr<ULxItemBase> Item(ULxItemBase::CreateItemObject(Backpack, FLxItemQuote(Reward.ItemIDTag, 1)));
		FLxItemSaveRecord Record;
		if (!LxSafeItemOperations::IsSupportedItem(Item.Get()) || !LxItemSaveData::CaptureItem(Item.Get(), Record)) return false;
		Record.ItemCount = Reward.ItemCount;
		return Plan.AddRecord(Record);
	}

	/** 制作先预扣材料，允许成品利用这一步腾出的格子。 */
	bool BuildManagedExchangePlan(UObject* OperationOwner, ULxManagedBackpackModule* Backpack,
		const TArray<FLxItemQuote>& Costs, const FLxItemQuote& Reward, FManagedExchangePlan& Plan, bool bReadOnly)
	{
		if (Costs.IsEmpty() || !Plan.Initialize(OperationOwner, Backpack, bReadOnly)) return false;
		for (const FLxItemQuote& Cost : Costs)
			if (Cost.ItemCount <= 0 || !Plan.RemoveItem(Cost.ItemIDTag, Cost.ItemCount)) return false;
		return PlanManagedReward(Plan, Reward, bReadOnly);
	}
}
bool LxManagedExchange::ExchangeBackpackRewards(UObject* Owner, ULxManagedBackpackModule* Backpack,
	const TArray<FLxItemQuote>& Rewards, int32 CostCount, TFunctionRef<bool(FGameplayTag)> MatchesCost)
{
	if (CostCount < 0 || !Backpack || !Backpack->GetOwner() || !Backpack->GetOwner()->HasAuthority()) return false;
	FManagedExchangePlan Plan;
	if (!Plan.Initialize(Owner, Backpack)) return false;
	for (FManagedSlotState& State : Plan.States)
	{
		if (CostCount == 0) break;
		if (!State.FinalItem || !State.Slot->ItemIsLeave() || !MatchesCost(State.FinalItem->ItemIDTag())) continue;
		const int32 Taken = FMath::Min(CostCount, State.FinalCount);
		State.FinalCount -= Taken;
		CostCount -= Taken;
		if (State.FinalCount == 0) State.FinalItem.Reset();
	}
	if (CostCount != 0) return false;
	for (const auto& Reward : Rewards)
		if (!PlanManagedReward(Plan, Reward, false)) return false;
	return Plan.Commit();
}
bool LxManagedExchange::SpendBackpackItems(UObject* Owner, ULxManagedBackpackModule* Backpack,
	const TArray<FLxItemQuote>& Costs)
{
	if (!Backpack || !Backpack->GetOwner() || !Backpack->GetOwner()->HasAuthority() || Costs.IsEmpty()) return false;
	FManagedExchangePlan Plan;
	if (!Plan.Initialize(Owner, Backpack)) return false;
	for (const auto& Cost : Costs)
		if (Cost.ItemCount <= 0 || !Plan.RemoveItem(Cost.ItemIDTag, Cost.ItemCount)) return false;
	return Plan.Commit();
}
bool LxManagedExchange::ExchangeBackpackItems(UObject* OperationOwner, ULxManagedBackpackModule* Backpack,
	const TArray<FLxItemQuote>& Costs, const FLxItemQuote& Reward)
{
	if (!Backpack || !Backpack->GetOwner() || !Backpack->GetOwner()->HasAuthority()) return false;
	FManagedExchangePlan Plan;
	return BuildManagedExchangePlan(OperationOwner, Backpack, Costs, Reward, Plan, false) && Plan.Commit();
}
