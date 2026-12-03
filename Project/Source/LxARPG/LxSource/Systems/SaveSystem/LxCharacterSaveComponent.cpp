#include "LxCharacterSaveComponent.h"
#include "LxARPG/Migration/LxMigrationSampleCharacter.h"

#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"

#include "LxGameSaveData.h"
#include "LxCharacterPresentation.h"
#include "LxARPG/LxSource/Model/Content/Logic/LxCharacterContentComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxCharacterProfessionComponent.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxCharacterQuestModule.h"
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

FGameplayTag ULxCharacterSaveComponent::GetSaveID() const
{
	const FGameplayTag ExplicitID = Super::GetSaveID();
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	return ExplicitID.IsValid() || !Character ? ExplicitID : Character->GetCharacterIDTag();
}

bool ULxCharacterSaveComponent::InitializeSaveComponent()
{
	return bSaveLocalProfile ? Super::InitializeSaveComponent() : true;
}

bool ULxCharacterSaveComponent::CaptureSaveData(ULxGameSaveData* InSaveData) const
{
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterContentComponent* Content = Character ? Character->GetCharacterContentComponent() : nullptr;
	if (!InSaveData || !Character || !Character->HasAuthority() || !GetSaveID().IsValid() || !Content
		|| !Content->GetBackpackModule() || !Content->GetEquipmentModule()
		|| !Content->GetProfessionModule() || !Content->GetQuestModule())
	{
		return false;
	}
	FLxCharacterSaveRecord Record;
	LxCharacterPresentation::Capture(Character, Record);
	Record.SaveID = GetSaveID();
	Record.CharacterIndex = CharacterIndex;
	if (auto* Skills = Content->GetSkillBackpackModule()) Record.RuneBook = Skills->GetRuneBook();
	CaptureShortcutSaveData(Record.ShortcutSlots);
	Record.BackpackSlotCount = Content->GetBackpackModule()->GetAllItems().Num();
	if (!LxItemSaveData::CaptureSlots(Content->GetBackpackModule()->GetAllItems(), Record.BackpackSlots, true)
		|| !LxItemSaveData::CaptureSlots(Content->GetEquipmentModule()->GetEquipmentSlots(), Record.EquipmentSlots, true))
	{
		return false;
	}
	if (!Record.ExtractEquipmentInstances()) return false;
	Record.QuestRecords = Content->GetQuestModule()->GetAllQuestRecords();
	Content->GetProfessionModule()->CaptureProfessionSaveData(Record.Professions);
	InSaveData->Players.Add(Record.SaveID, MoveTemp(Record));
	return true;
}

bool ULxCharacterSaveComponent::RestoreSaveData(const ULxGameSaveData* InSaveData)
{
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterContentComponent* Content = Character ? Character->GetCharacterContentComponent() : nullptr;
	if (!InSaveData || !Character || !Character->HasAuthority() || !GetSaveID().IsValid() || !Content
		|| !Content->GetBackpackModule() || !Content->GetEquipmentModule()
		|| !Content->GetProfessionModule() || !Content->GetQuestModule())
	{
		return false;
	}
	const FLxCharacterSaveRecord* Record = InSaveData->Players.Find(GetSaveID());
	if (!Record)
	{
		return true;
	}
	if (Record->SaveID != GetSaveID() || (CharacterIndex.IsValid() && Record->CharacterIndex.IsValid() && Record->CharacterIndex != CharacterIndex))
	{
		return false;
	}
	if (!Record->bHasGameplayData)
	{
		return true;
	}
    TArray<FLxItemSlotSaveRecord> BackpackSlots, EquipmentSlots;
    if (!Record->ResolveEquipmentInstances(BackpackSlots, EquipmentSlots)) return false;
    int32 BackpackCapacity = Record->BackpackSlotCount;
    if (!MigrateWeaponHands(EquipmentSlots, BackpackSlots, BackpackCapacity)) return false;
	// 先检查全部数据，避免坏存档导致背包已替换但其他记录恢复失败。
	ULxSkillBackpackModule* Skills = Content->GetSkillBackpackModule();
	if (!ValidateShortcutSaveData(Record->ShortcutSlots)
		|| (Skills && !Skills->RestoreRuneBook(Record->RuneBook, false))
		|| !Content->GetBackpackModule()->RestoreBackpackSaveData(BackpackCapacity, BackpackSlots, false)
		|| !Content->GetEquipmentModule()->RestoreEquipmentSaveData(EquipmentSlots, false)
		|| !Content->GetQuestModule()->RestoreQuestSaveData(Record->QuestRecords, false)
		|| !Content->GetProfessionModule()->RestoreProfessionSaveData(Record->Professions, false))
	{
		return false;
	}
	// 职业先恢复，再由装备刷新来源效果，避免装备授予的职业进度被随后覆盖。
	if (!Content->GetBackpackModule()->RestoreBackpackSaveData(BackpackCapacity, BackpackSlots)
		|| !Content->GetQuestModule()->RestoreQuestSaveData(Record->QuestRecords)
		|| !Content->GetProfessionModule()->RestoreProfessionSaveData(Record->Professions)
		|| !Content->GetEquipmentModule()->RestoreEquipmentSaveData(EquipmentSlots)) return false;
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
