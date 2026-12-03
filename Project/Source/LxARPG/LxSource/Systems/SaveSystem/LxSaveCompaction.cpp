#include "LxSaveCompaction.h"

#include "LxGameSaveData.h"
#include "LxSaveProfiles.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

namespace
{
	/** 只删除与默认物品记录完全一致的空槽，装备 GUID 引用和任何实例字段都属于有效数据。 */
	bool IsEmptyItem(const FLxItemSaveRecord& Item)
	{
		const FLxItemSaveRecord Empty;
		return FLxItemSaveRecord::StaticStruct()->CompareScriptStruct(&Item, &Empty, 0);
	}
	/** 检查槽位身份，返回最高索引对应的容量，避免精简后掩盖重复或异常记录。 */
	template <typename SlotType>
	bool CheckIndices(const TArray<SlotType>& Slots, int32 Limit, int32& OutCapacity, FString& Error)
	{
		TSet<int32> Seen; OutCapacity = 0;
		for (const SlotType& Slot : Slots)
		{
			if (Slot.SlotIndex < 0 || Slot.SlotIndex >= Limit || Seen.Contains(Slot.SlotIndex))
			{ Error = TEXT("存档槽位索引重复或越界，未提交转换。"); return false; }
			Seen.Add(Slot.SlotIndex); OutCapacity = FMath::Max(OutCapacity, Slot.SlotIndex + 1);
		}
		return true;
	}

	/** 容器空记录只允许索引不同，其余字段必须全部为空，确保旧动态状态不会被删除。 */
	bool IsEmptyContainerItem(const FLxInteractionItemSaveRecord& Item)
	{
		FLxInteractionItemSaveRecord Copy = Item; Copy.SlotIndex = INDEX_NONE;
		const FLxInteractionItemSaveRecord Empty;
		return FLxInteractionItemSaveRecord::StaticStruct()->CompareScriptStruct(&Copy, &Empty, 0);
	}
}

bool LxSaveCompaction::CompactCharacter(FLxCharacterSaveRecord& Record, FString& Error)
{
	if (Record.BackpackSlotCount < 0 || Record.BackpackSlotCount > 100000)
	{ Error = TEXT("角色背包容量无效，未提交转换。"); return false; }
	int32 Capacity = 0;
	if (!CheckIndices(Record.BackpackSlots, Record.BackpackSlotCount, Capacity, Error)
		|| !CheckIndices(Record.EquipmentSlots, 65536, Capacity, Error)) return false;
	TArray<FLxItemSlotSaveRecord> Backpack, Equipment;
	if (!Record.ResolveEquipmentInstances(Backpack, Equipment))
	{ Error = TEXT("装备实例引用不完整，未提交转换。"); return false; }
	Record.BackpackSlots.RemoveAll([](const FLxItemSlotSaveRecord& Slot) { return IsEmptyItem(Slot.Item); });
	Record.EquipmentSlots.RemoveAll([](const FLxItemSlotSaveRecord& Slot) { return IsEmptyItem(Slot.Item); });
	Error.Reset(); return true;
}

bool LxSaveCompaction::CompactWorld(ULxGameSaveData* Data, FString& Error)
{
	if (!Data) return false;
	// 先在副本上转换，任何一个对象校验失败都不改变原始快照。
	TStrongObjectPtr<ULxGameSaveData> Copy(DuplicateObject(Data, GetTransientPackage()));
	for (auto& Player : Copy->Players) if (!CompactCharacter(Player.Value, Error)) return false;
	for (auto& Object : Copy->Interactions) for (auto& Pair : Object.Value.Features)
	{
		FLxInteractionFeatureSaveRecord& Feature = Pair.Value;
		if (Feature.InteractionType != ELxInteractionActionType::Warehouse && Feature.InteractionType != ELxInteractionActionType::TreasureChest) continue;
		if ((Feature.DataVersion != 0 && Feature.DataVersion != 1) || Feature.ContainerSlotCount < INDEX_NONE || Feature.ContainerSlotCount > 65536)
		{ Error = TEXT("容器格式或容量无效，未提交转换。"); return false; }
		int32 Capacity = 0;
		if (Feature.DataVersion == 0)
		{
			if (!CheckIndices(Feature.Slots, 65536, Capacity, Error)) return false;
			Feature.Slots.RemoveAll([](const FLxItemSlotSaveRecord& Slot) { return IsEmptyItem(Slot.Item); });
		}
		else
		{
			if (!CheckIndices(Feature.ItemSlots, 65536, Capacity, Error)) return false;
			Feature.ItemSlots.RemoveAll([](const FLxInteractionItemSaveRecord& Item) { return IsEmptyContainerItem(Item); });
		}
		if (Capacity > 0) Feature.ContainerSlotCount = FMath::Max(Feature.ContainerSlotCount, Capacity);
	}
	Data->Players = MoveTemp(Copy->Players); Data->Interactions = MoveTemp(Copy->Interactions);
	Error.Reset(); return true;
}

bool LxSaveCompaction::Compact(USaveGame* Data, FString& Error)
{
	if (auto* Role = Cast<ULxCharacterProfileSave>(Data)) return CompactCharacter(Role->Record, Error);
	if (auto* Map = Cast<ULxGameSaveData>(Data)) return CompactWorld(Map, Error);
	Error = TEXT("仅支持角色和地图快照转换。"); return false;
}

bool LxSaveCompaction::Equivalent(const USaveGame* Before, const USaveGame* After, FString& Error)
{
	if (!Before || !After || Before->GetClass() != After->GetClass()) { Error = TEXT("转换前后存档类型不一致。"); return false; }
	TStrongObjectPtr<USaveGame> A(DuplicateObject(Before, GetTransientPackage())), B(DuplicateObject(After, GetTransientPackage()));
	if (!Compact(A.Get(), Error) || !Compact(B.Get(), Error)) return false;
	for (TFieldIterator<FProperty> It(A->GetClass()); It; ++It)
		if (!It->HasAnyPropertyFlags(CPF_Transient) && !It->Identical_InContainer(A.Get(), B.Get()))
		{ Error = TEXT("转换前后持久数据不一致：") + It->GetName(); return false; }
	Error.Reset(); return true;
}
