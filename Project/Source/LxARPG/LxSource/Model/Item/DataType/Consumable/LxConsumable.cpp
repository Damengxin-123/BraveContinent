#include "LxConsumable.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/World/InteractionObjects/LxHouseControl.h"

ULxConsumable::ULxConsumable()
{
	m_fConsumableInformation = FLxConsumableInformation();
}

ULxConsumable::~ULxConsumable()
{
}

ELxItemUseState ULxConsumable::ItemUse()
{
	// 直接调用物品对象也不能在交易或存取最终通知中消耗仍处于事务锁内的实例。
	if (LxSafeItemOperations::IsContainerBusy(GetOuter())) return ELxItemUseState::Failed;
	if (!ItemIsValid()) return ELxItemUseState::Failed;

	auto* Backpack = Cast<ULxCharacterBackpackModule>(GetOuter());
	const auto* Player = Backpack ? Cast<ALxPlayerCharacter>(Backpack->GetOwner()) : nullptr;
	if (ItemIDTag().GetTagName() == TEXT("物品.消耗品.地契"))
	{
		if (Player && Player->GetController())
			if (auto* House = Player->GetController()->FindComponentByClass<ULxHouseControl>())
				House->Open(true);
		// 确认选址前不触发消耗或使用成功通知。
		return ELxItemUseState::Failed;
	}
	if (Player && !Player->HasAuthority() && !IsProfessionBook())
	{
		if (auto* Controller = Cast<ALxPlayerController>(Player->GetController()))
			for (const ULxItemSlotData* Slot : Backpack->GetAllItems())
				if (Slot && Slot->GetItem() == this)
				{
					Controller->ServerUseBackpackConsumable(Slot->GetSlotIndex(), ItemIDTag());
					break;
				}
		return ELxItemUseState::Failed;
	}
	ULxEquipmentVisualComponent* Actions = Player ? Player->FindComponentByClass<ULxEquipmentVisualComponent>() : nullptr;
	if (Actions && Player->HasAuthority() && !Actions->CanStartConsumableAction()) return ELxItemUseState::Failed;
	if (IsProfessionBook()) return ReadProfessionBook();

	--m_fConsumableInformation.ItemCount;
	if (Actions) Actions->StartConsumableAction();
	BroadcastItemCountChanged();
	return ELxItemUseState::ActivateEntry;
}

ELxItemUseState ULxConsumable::ReadProfessionBook()
{
	if (bReadingProfessionBook) return ELxItemUseState::Failed;
	ULxCharacterBackpackModule* Backpack = Cast<ULxCharacterBackpackModule>(GetOuter());
	const auto* Character = Backpack ? Cast<ALxBaseCharacter>(Backpack->GetOwner()) : nullptr;
	ULxCharacterDataTransferComponent* Data = Character ? Character->GetCharacterDataTransferComponent() : nullptr;
	if (!Character || !Data) return ELxItemUseState::Failed;

	// 快捷栏可引用同一背包物品，始终向服务端提交实际来源槽位。
	int32 BackpackIndex = INDEX_NONE;
	for (const ULxItemSlotData* Slot : Backpack->GetAllItems())
		if (Slot && Slot->GetItem() == this) { BackpackIndex = Slot->GetSlotIndex(); break; }
	if (BackpackIndex == INDEX_NONE) return ELxItemUseState::Failed;

	const FGameplayTag Profession = m_fConsumableInformation.ProfessionToLearn;
	FLxProfessionLearnCheckResult Check;
	if (!Data->CanLearnProfession(Profession, Check)) return ELxItemUseState::Failed;
	if (!Character->HasAuthority())
	{
		if (auto* Controller = Cast<ALxPlayerController>(Character->GetController()))
			Controller->ServerReadProfessionBook(BackpackIndex, ItemIDTag());
		return ELxItemUseState::Failed;
	}

	TGuardValue<bool> Reading(bReadingProfessionBook, true);
	const int32 PreviousCount = ItemCount();
	if (!SetItemCountSafely(PreviousCount - 1, false)) return ELxItemUseState::Failed;
	if (!Data->LearnProfession(Profession, 1, true, true))
	{
		SetItemCountSafely(PreviousCount, false);
		return ELxItemUseState::Failed;
	}
	if (Character->IsA<ALxPlayerCharacter>())
		if (auto* Actions = Character->FindComponentByClass<ULxEquipmentVisualComponent>()) Actions->StartConsumableAction();
	BroadcastItemCountChanged();
	return ELxItemUseState::ActivateEntry;
}

FLxString ULxConsumable::ItemCountText()
{
	return m_fConsumableInformation.ItemCount > 1 ? FLxString(m_fConsumableInformation.ItemCount) : FLxString();
}

void ULxConsumable::SetItemData(const FLxItemInformationBase* InItemData, FLxItemCount InItemCount)
{
	if (InItemData)
	{
		if (InItemData->ItemType == ELxItemType::Consumable)
		{
			m_fConsumableInformation = *static_cast<const FLxConsumableInformation*>(InItemData);
			m_fConsumableInformation.ItemCount = InItemCount;
		}
	}
}

FLxItemInformationBase* ULxConsumable::ItemBase()
{
	return &m_fConsumableInformation;
}
