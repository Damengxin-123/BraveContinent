#include "LxARPG/LxSource/Model/DataTransaction/LxManagedItemSaveModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedBackpackModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedEquipmentModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedProfessionModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedQuestModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedSkillBackpackModule.h"

#include "LxARPG/Migration/LxMigrationSampleCharacter.h"


#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"

#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"

namespace
{
/** 旧存档的武器改为双手后，将副手完整记录迁回背包；满包仅在迁移时补一个保留格。 */
bool MigrateWeaponHands(TArray<FLxItemSlotSaveRecord>& Equipment, TArray<FLxItemSlotSaveRecord>& Backpack, int32& Capacity)
{
    if (Capacity < 0 || Capacity > 100000) return false;
    bool bTwoHands = false;
    for (const auto& Slot : Equipment)
        if (const auto* Config = LxItemConfig::GetEquipmentItemMap().Find(Slot.Item.ItemIDTag))
            bTwoHands |= Config->EquipmentType == ELxEquipmentType::TwoHandedWeapon
                && Config->GetHandSlotTag() == LxTag_Item_Equipment_Weapon;
    if (!bTwoHands) return true;
    for (int32 Index = Equipment.Num() - 1; Index >= 0; --Index)
    {
        const FGameplayTag ItemID = Equipment[Index].Item.ItemIDTag;
        const auto* Config = LxItemConfig::GetEquipmentItemMap().Find(ItemID);
        if (!ItemID.MatchesTag(LxTag_Item_Equipment_Deputy) && (!Config || Config->GetHandSlotTag() != LxTag_Item_Equipment_Deputy)) continue;
        int32 FreeIndex = 0;
        FLxItemSlotSaveRecord* EmptyRecord = nullptr;
        for (; FreeIndex < Capacity; ++FreeIndex)
        {
            auto* Existing = Backpack.FindByPredicate([FreeIndex](const FLxItemSlotSaveRecord& Slot) { return Slot.SlotIndex == FreeIndex; });
            if (!Existing) break;
            const auto& Item = Existing->Item;
            if (!Item.ItemIDTag.IsValid() && Item.ItemCount == 0 && Item.Entries.IsEmpty()
                && !Item.bHasEquipmentState && !Item.EquipmentInstanceID.IsValid())
            {
                EmptyRecord = Existing;
                break;
            }
        }
        if (FreeIndex >= 100000) return false;
        Capacity = FMath::Max(Capacity, FreeIndex + 1);
        FLxItemSlotSaveRecord Moved = Equipment[Index];
        Moved.SlotIndex = FreeIndex;
        Moved.SlotTag = LxTag_Item;
        if (EmptyRecord) *EmptyRecord = Moved; else Backpack.Add(Moved);
        Equipment.RemoveAt(Index);
    }
    return true;
}
}

bool ULxManagedItemSaveModule::CapturePart(FLxCharacterSaveRecord& Record) const
{
	auto* Content = GetItemManager();
	if (!Content || !Content->bModulesReady) return false;
	if (auto* Skills = Content->SkillBackpackModule.Get()) Record.RuneBook = Skills->GetRuneBook();
	CaptureShortcutSaveData(Record.ShortcutSlots);
	Record.BackpackSlotCount = Content->BackpackModule.Get()->GetAllItems().Num();
	Record.bHasDimensionalSatchel = Content->BackpackModule.Get()->HasDimensionalSatchel();
	if (!LxItemSaveData::CaptureSlots(Content->BackpackModule.Get()->GetAllItems(), Record.BackpackSlots, true)
		|| !LxItemSaveData::CaptureSlots(Content->EquipmentModule.Get()->GetEquipmentSlots(), Record.EquipmentSlots, true))
	{
		return false;
	}
	if (!Record.ExtractEquipmentInstances()) return false;
	Record.QuestRecords = Content->QuestModule.Get()->GetQuestRecordsForSave();
	Record.ReputationSpent = Content->QuestModule.Get()->GetReputationSpent();
	Content->ProfessionModule.Get()->CaptureProfessionSaveData(Record.Professions);
	return true;
}

bool ULxManagedItemSaveModule::Restore(const FLxCharacterSaveRecord* Record, bool bApply)
{
	auto* Content = GetItemManager();
	const auto* Character = GetCharacterOwner();
	if (!Content || !Content->bModulesReady || !Record || !Character) return false;
    TArray<FLxItemSlotSaveRecord> BackpackSlots, EquipmentSlots;
    // 保留拒绝不完整存档的策略，并指出具体失败阶段，便于定位旧数据兼容问题。
    const auto Reject = [this](const TCHAR* Stage)
    {
        UE_LOG(LogTemp, Error, TEXT("角色读档校验未通过：%s，角色=%s"), Stage, *GetNameSafe(GetOwner()));
        return false;
    };
    if (!Record->ResolveEquipmentInstances(BackpackSlots, EquipmentSlots)) return Reject(TEXT("装备实例索引"));
    int32 BackpackCapacity = Record->BackpackSlotCount;
    if (!MigrateWeaponHands(EquipmentSlots, BackpackSlots, BackpackCapacity)) return Reject(TEXT("武器槽位迁移"));
	// 先检查全部数据，避免坏存档导致背包已替换但其他记录恢复失败。
	ULxManagedSkillBackpackModule* Skills = Content->SkillBackpackModule.Get();
	if (!ValidateShortcutSaveData(Record->ShortcutSlots)) return Reject(TEXT("快捷栏"));
	if (Skills && !Skills->RestoreRuneBook(Record->RuneBook, false)) return Reject(TEXT("符文书"));
	if (!Content->BackpackModule.Get()->RestoreBackpackSaveData(BackpackCapacity, BackpackSlots, false)) return Reject(TEXT("背包槽位"));
	if (!Content->EquipmentModule.Get()->RestoreEquipmentSaveData(EquipmentSlots, false)) return Reject(TEXT("穿戴槽位"));
	if (!Content->QuestModule.Get()->RestoreReputationSpent(Record->ReputationSpent, false)) return Reject(TEXT("声望消费"));
	if (!Content->QuestModule.Get()->RestoreQuestSaveData(Record->QuestRecords, false)) return Reject(TEXT("任务记录"));
	if (!Content->ProfessionModule.Get()->RestoreProfessionSaveData(Record->Professions, false)) return Reject(TEXT("职业记录"));
	if (!bApply) return true;
	// 职业先恢复，再由装备刷新来源效果，避免装备授予的职业进度被随后覆盖。
	if (!Content->BackpackModule.Get()->RestoreBackpackSaveData(BackpackCapacity, BackpackSlots)
		|| !Content->QuestModule.Get()->RestoreReputationSpent(Record->ReputationSpent, true)
		|| !Content->QuestModule.Get()->RestoreQuestSaveData(Record->QuestRecords)
		|| !Content->ProfessionModule.Get()->RestoreProfessionSaveData(Record->Professions)
		|| !Content->EquipmentModule.Get()->RestoreEquipmentSaveData(EquipmentSlots)) return false;
	Content->BackpackModule.Get()->RestoreDimensionalSatchel(Record->bHasDimensionalSatchel);
	if (Skills && !Skills->RestoreRuneBook(Record->RuneBook, true)) return false;
	// 旧旅人的初始技能不在独立存档字段中。按旧职业重建，再恢复快捷栏，避免老角色丢失技能。
	const auto* Traveler = Cast<ALxMigrationSampleCharacter>(Character);
	if (Skills && Traveler && Record->Professions.ContainsByPredicate([](const FLxProfessionSaveRecord& Job)
		{ return Job.ProfessionIDTag.GetTagName() == TEXT("职业.战斗.测试战士"); }))
	{
		Skills->AddSkillItemsByTagID(Traveler->InitialSkills);
	}
	if (Skills)
		for (const auto& Profession : Record->Professions) Skills->GrantProfessionRunes(Profession.ProfessionIDTag);
	RestoreShortcutSaveData(Record->ShortcutSlots);
	return true;
}
