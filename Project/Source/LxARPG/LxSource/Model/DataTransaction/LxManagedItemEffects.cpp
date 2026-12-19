#include "LxCharacterItemManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedBackpackModule.h"
#include "LxManagedEquipmentModule.h"
#include "LxManagedQuestModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"

int32 ULxCharacterItemManagementComponent::CountEquippedGems(FName Gem) const
{
	int32 Count = 0;
	if (EquipmentModule)
		for (const auto& Slot : EquipmentModule->GetEquipmentSlots())
			if (const auto* Equipment = Slot ? Cast<ULxEquipment>(Slot->GetItem()) : nullptr;
				Equipment && Equipment->GetSocketGem().GetTagName() == Gem) ++Count;
	return Count;
}

bool ULxCharacterItemManagementComponent::HasEquippedItem(FName ItemTag) const
{
	return EquipmentModule && EquipmentModule->GetEquipmentSlots().ContainsByPredicate([ItemTag](ULxItemSlotData* Slot)
	{
		return Slot && Slot->IsValid() && Slot->GetItem()->ItemIDTag().GetTagName() == ItemTag;
	});
}

void ULxCharacterItemManagementComponent::ApplyItemEffects(const FLxEffectPackage& Package)
{
	if (auto* T = GetTransaction()) T->SubmitItemEffects(Package);
}

void ULxCharacterItemManagementComponent::HandleBackpackItemUsed(ULxItemBase* UsedItem)
{
	if (!UsedItem) return;
	if (auto* T = GetTransaction()) T->RefreshItemEntries(ELxCharacterEntrySource::Backpack, UsedItem);
	QuestModule->RecordItemUse(UsedItem->ItemIDTag());
}
