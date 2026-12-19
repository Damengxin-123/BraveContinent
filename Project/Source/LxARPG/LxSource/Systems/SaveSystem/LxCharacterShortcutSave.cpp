#include "LxARPG/LxSource/Model/DataTransaction/LxManagedItemSaveModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedBackpackModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedEquipmentModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedProfessionModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedQuestModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedSkillBackpackModule.h"
#include "LxCharacterSaveComponent.h"

#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

ULxItemSlotData* ULxManagedItemSaveModule::GetShortcutSlot(int32 ShortcutIndex)
{
	if (ShortcutIndex < 0 || ShortcutIndex >= ShortcutSlotCount) return nullptr;
	ShortcutSlots.SetNum(ShortcutSlotCount);
	if (!ShortcutSlots[ShortcutIndex])
	{
		ShortcutSlots[ShortcutIndex] = NewObject<ULxItemSlotData>(this);
		ShortcutSlots[ShortcutIndex]->InitItemSlot(ELxItemSlotType::Shortcut);
		ShortcutSlots[ShortcutIndex]->SetSlotIndex(ShortcutIndex);
	}
	return ShortcutSlots[ShortcutIndex];
}

void ULxManagedItemSaveModule::CaptureShortcutSaveData(TArray<FLxShortcutSaveRecord>& OutRecords) const
{
	OutRecords.SetNum(ShortcutSlotCount);
	auto* Content = GetItemManager();
	if (!Content) return;
	for (int32 Index = 0; Index < ShortcutSlotCount; ++Index)
	{
		FLxShortcutSaveRecord& Record = OutRecords[Index];
		Record = FLxShortcutSaveRecord();
		ULxItemBase* Item = ShortcutSlots.IsValidIndex(Index) && ShortcutSlots[Index] ? ShortcutSlots[Index]->GetItem() : nullptr;
		if (!Item || !Item->ItemIsValid()) continue;
		// 物品移动或排序后，以同一个实例当前所在的槽位为准，区分同标签的不同物品堆。
		const auto FindSource = [Item, &Record](const TArray<TObjectPtr<ULxItemSlotData>>& Slots, ELxShortcutItemSource Source)
		{
			for (int32 SlotIndex = 0; SlotIndex < Slots.Num(); ++SlotIndex)
			{
				if (Slots[SlotIndex] && Slots[SlotIndex]->GetItem() == Item)
				{
					Record.Source = Source;
					Record.SlotIndex = SlotIndex;
					Record.ItemIDTag = Item->ItemIDTag();
					return true;
				}
			}
			return false;
		};
		if (Content->BackpackModule.Get() && FindSource(Content->BackpackModule.Get()->GetAllItems(), ELxShortcutItemSource::Backpack)) continue;
		if (Content->EquipmentModule.Get() && FindSource(Content->EquipmentModule.Get()->GetEquipmentSlots(), ELxShortcutItemSource::Equipment)) continue;
		const auto* Skills = Content->SkillBackpackModule.Get();
		const auto* Skill = Cast<ULxSkillItem>(Item);
		if (!Skills || !Skill) continue;
		const FGuid RuneId = Skill->GetRuneSkillId();
		const ULxSkillItem* Owned = RuneId.IsValid()
			? Skills->FindRuneSkill(RuneId) : Skills->FindSkillItemByTagID(Item->ItemIDTag());
		if (Owned != Item) continue;
		Record.Source = ELxShortcutItemSource::SkillBackpack;
		Record.ItemIDTag = Item->ItemIDTag();
		Record.RuneSkillId = RuneId;
	}
}

bool ULxManagedItemSaveModule::RestoreLANShortcuts(const TArray<FLxShortcutSaveRecord>& Records)
{
    if (!ValidateShortcutSaveData(Records)) return false;
    RestoreShortcutSaveData(Records);
    TArray<FLxShortcutSaveRecord> Captured; CaptureShortcutSaveData(Captured);
    for (int32 Index = 0; Index < Records.Num(); ++Index)
        if (!Captured.IsValidIndex(Index) || !FLxShortcutSaveRecord::StaticStruct()->CompareScriptStruct(&Records[Index], &Captured[Index], 0)) return false;
    return true;
}

bool ULxManagedItemSaveModule::ValidateShortcutSaveData(const TArray<FLxShortcutSaveRecord>& Records)
{
	if (Records.Num() > ShortcutSlotCount) return false;
	for (const FLxShortcutSaveRecord& Record : Records)
	{
		if (Record.RuneSkillId.IsValid() && Record.Source != ELxShortcutItemSource::SkillBackpack) return false;
		switch (Record.Source)
		{
		case ELxShortcutItemSource::None:
			if (Record.SlotIndex != INDEX_NONE || Record.ItemIDTag.IsValid()) return false;
			break;
		case ELxShortcutItemSource::Backpack:
		case ELxShortcutItemSource::Equipment:
			if (Record.SlotIndex < 0 || !Record.ItemIDTag.IsValid()) return false;
			break;
		case ELxShortcutItemSource::SkillBackpack:
			if (Record.SlotIndex != INDEX_NONE || !Record.ItemIDTag.IsValid()) return false;
			break;
		default:
			return false;
		}
	}
	return true;
}

void ULxManagedItemSaveModule::RestoreShortcutSaveData(const TArray<FLxShortcutSaveRecord>& Records)
{
	auto* Content = GetItemManager();
	for (int32 Index = 0; Index < ShortcutSlotCount; ++Index)
	{
		ULxItemSlotData* Shortcut = GetShortcutSlot(Index);
		ULxItemBase* Item = nullptr;
		if (Content && Records.IsValidIndex(Index))
		{
			const FLxShortcutSaveRecord& Record = Records[Index];
			if (Record.Source == ELxShortcutItemSource::Backpack && Content->BackpackModule.Get())
			{
				if (ULxItemSlotData* Slot = Content->BackpackModule.Get()->GetBackpackSlotAt(Record.SlotIndex)) Item = Slot->GetItem();
			}
			else if (Record.Source == ELxShortcutItemSource::Equipment && Content->EquipmentModule.Get())
			{
				const auto& Slots = Content->EquipmentModule.Get()->GetEquipmentSlots();
				if (Slots.IsValidIndex(Record.SlotIndex) && Slots[Record.SlotIndex]) Item = Slots[Record.SlotIndex]->GetItem();
			}
			else if (Record.Source == ELxShortcutItemSource::SkillBackpack && Content->SkillBackpackModule.Get())
			{
				const auto* Skills = Content->SkillBackpackModule.Get();
				Item = Record.RuneSkillId.IsValid()
					? Skills->FindRuneSkill(Record.RuneSkillId) : Skills->FindSkillItemByTagID(Record.ItemIDTag);
			}
			// 已消耗、失去技能或缺失来源时清空快捷格，不重新生成物品或授予技能。
			if (Item && Item->ItemIDTag() != Record.ItemIDTag) Item = nullptr;
		}
		Shortcut->ClearItem(false);
		if (Item) Shortcut->SetItem(Item, false);
		Shortcut->NotifyItemDataChanged();
	}
}
