#include "LxManagedSkillBackpackModule.h"
#include "LxCharacterItemManagementComponent.h"

#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ULxManagedSkillBackpackModule::ULxManagedSkillBackpackModule()
{
}

void ULxManagedSkillBackpackModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedSkillBackpackModule, ReplicatedSkillItemIDTags);
	DOREPLIFETIME_CONDITION(ULxManagedSkillBackpackModule, RuneBook, COND_OwnerOnly);
}

void ULxManagedSkillBackpackModule::OnModuleShutdown()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(IntakeTimer);
}

void ULxManagedSkillBackpackModule::OnModuleInitialize()
{
	RuneBook.AcquisitionVersion = 1;
	ScheduleRuneIntake();
	RebuildSkillItemSlots();
	SyncReplicatedSkillItemIDTags();
}

bool ULxManagedSkillBackpackModule::AddSkillItemsByTagID(const TArray<FGameplayTag>& InSkillItemIDTags)
{
	bool bAllSucceeded = !InSkillItemIDTags.IsEmpty();
	for (const FGameplayTag SkillItemIDTag : InSkillItemIDTags)
	{
		// 永久学习已由装备授予的技能时，也需要解除卸装回收标记。
		EquipmentOnlySkillItemIDTags.Remove(SkillItemIDTag);
		bAllSucceeded = AddSkillItemByTagID(SkillItemIDTag) && bAllSucceeded;
	}
	return bAllSucceeded;
}

void ULxManagedSkillBackpackModule::SyncEquipmentGrantedSkillItems(const TArray<FGameplayTag>& InSkillItemIDTags)
{
	TSet<FGameplayTag> NewEquipmentSkillTags;
	for (const FGameplayTag SkillItemIDTag : InSkillItemIDTags)
	{
		if (SkillItemIDTag.IsValid())
		{
			NewEquipmentSkillTags.Add(SkillItemIDTag);
		}
	}

	TArray<TObjectPtr<ULxSkillItem>> RemovedSkillItems;
	for (int32 Index = SkillItemList.Num() - 1; Index >= 0; --Index)
	{
		ULxSkillItem* SkillItem = SkillItemList[Index];
		if (SkillItem && EquipmentOnlySkillItemIDTags.Contains(SkillItem->ItemIDTag())
			&& !NewEquipmentSkillTags.Contains(SkillItem->ItemIDTag()))
		{
			EquipmentOnlySkillItemIDTags.Remove(SkillItem->ItemIDTag());
			RemovedSkillItems.Add(SkillItem);
			SkillItemList.RemoveAt(Index);
		}
	}

	bool bItemsChanged = !RemovedSkillItems.IsEmpty();
	for (const FGameplayTag SkillItemIDTag : InSkillItemIDTags)
	{
		if (!SkillItemIDTag.IsValid() || ContainsSkillItem(SkillItemIDTag))
		{
			continue;
		}

		ULxSkillItem* SkillItem = Cast<ULxSkillItem>(
			ULxItemBase::CreateItemObject(this, FLxItemQuote(SkillItemIDTag, 1)));
		if (SkillItem && SkillItem->ItemIsValid())
		{
			SkillItemList.Add(SkillItem);
			EquipmentOnlySkillItemIDTags.Add(SkillItemIDTag);
			bItemsChanged = true;
		}
	}

	if (bItemsChanged)
	{
		// 先更新列表并解绑旧展示槽，再通知快捷栏中的共享技能引用失效。
		RebuildSkillItemSlots();
		for (ULxSkillItem* SkillItem : RemovedSkillItems)
		{
			SkillItem->InvalidateSkillItem();
		}
		SyncReplicatedSkillItemIDTags();
		OnDataChange.Broadcast();
	}
}

bool ULxManagedSkillBackpackModule::AddSkillItemByTagID(FGameplayTag InSkillItemIDTag)
{
	if (!InSkillItemIDTag.IsValid())
	{
		return false;
	}

	if (ContainsSkillItem(InSkillItemIDTag))
	{
		return true;
	}

	ULxSkillItem* SkillItem = Cast<ULxSkillItem>(ULxItemBase::CreateItemObject(this, FLxItemQuote(InSkillItemIDTag, 1)));
	return AddSkillItemObject(SkillItem);
}

bool ULxManagedSkillBackpackModule::AddSkillItemObject(ULxSkillItem* InSkillItem)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid() || InSkillItem->ItemType() != ELxItemType::Skill)
	{
		return false;
	}

	if (ContainsSkillItem(InSkillItem->ItemIDTag()))
	{
		return true;
	}

	SkillItemList.Add(InSkillItem);
	RebuildSkillItemSlots();
	OnDataChange.Broadcast();
	SyncReplicatedSkillItemIDTags();
	return true;
}

void ULxManagedSkillBackpackModule::GetAllSkillItemSlots(TArray<ULxItemSlotData*>& OutSkillItemSlots) const
{
	OutSkillItemSlots.Reset();
	for (ULxItemSlotData* SlotData : SkillItemSlotList)
	{
		OutSkillItemSlots.Add(SlotData);
	}
}

void ULxManagedSkillBackpackModule::QuerySkillItemSlotsByTag(FGameplayTag InSkillTag, TArray<ULxItemSlotData*>& OutSkillItemSlots) const
{
	OutSkillItemSlots.Reset();
	if (!InSkillTag.IsValid())
	{
		GetAllSkillItemSlots(OutSkillItemSlots);
		return;
	}

	for (ULxItemSlotData* SlotData : SkillItemSlotList)
	{
		if (!SlotData || !SlotData->IsValid() || !SlotData->GetItem())
		{
			continue;
		}

		if (SlotData->GetItem()->ItemIDTag().MatchesTag(InSkillTag))
		{
			OutSkillItemSlots.Add(SlotData);
		}
	}
}

ULxSkillItem* ULxManagedSkillBackpackModule::FindSkillItemByTagID(FGameplayTag InSkillItemIDTag) const
{
	if (!InSkillItemIDTag.IsValid())
	{
		return nullptr;
	}

	for (ULxSkillItem* SkillItem : SkillItemList)
	{
		if (SkillItem && SkillItem->ItemIsValid() && !SkillItem->GetRuneSkillId().IsValid() && SkillItem->ItemIDTag() == InSkillItemIDTag)
		{
			return SkillItem;
		}
	}
	return nullptr;
}

void ULxManagedSkillBackpackModule::RebuildSkillItemSlots()
{
	for (ULxItemSlotData* SlotData : SkillItemSlotList)
	{
		if (SlotData)
		{
			SlotData->OnItemDataChanged.RemoveAll(this);
		}
	}

	SkillItemSlotList.Reset();
	SkillItemSlotList.Reserve(SkillItemList.Num());

	for (int32 Index = 0; Index < SkillItemList.Num(); ++Index)
	{
		ULxSkillItem* SkillItem = SkillItemList[Index];
		if (!SkillItem || !SkillItem->ItemIsValid())
		{
			continue;
		}

		ULxItemSlotData* NewSlot = NewObject<ULxItemSlotData>(this);
		NewSlot->InitItemSlot(ELxItemSlotType::SkillDisplay, LxTag_Item_Skill, SkillItem);
		NewSlot->SetSlotIndex(SkillItemSlotList.Num());
		NewSlot->OnItemDataChanged.AddUObject(this, &ULxManagedSkillBackpackModule::HandleSkillSlotChanged);
		SkillItemSlotList.Add(NewSlot);
	}
}

bool ULxManagedSkillBackpackModule::ContainsSkillItem(FGameplayTag InSkillItemIDTag) const
{
	if (!InSkillItemIDTag.IsValid())
	{
		return false;
	}

	for (const ULxSkillItem* SkillItem : SkillItemList)
	{
		if (SkillItem && !SkillItem->GetRuneSkillId().IsValid() && SkillItem->GetSkillItemInformation().ItemIDTag == InSkillItemIDTag)
		{
			return true;
		}
	}

	return false;
}

void ULxManagedSkillBackpackModule::HandleSkillSlotChanged(ULxItemBase* InItemData)
{
	OnDataChange.Broadcast();
	SyncReplicatedSkillItemIDTags();
}

void ULxManagedSkillBackpackModule::SyncReplicatedSkillItemIDTags()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	ReplicatedSkillItemIDTags.Reset();
	for (ULxSkillItem* SkillItem : SkillItemList)
	{
		if (SkillItem && SkillItem->ItemIsValid() && !SkillItem->GetRuneSkillId().IsValid())
		{
			ReplicatedSkillItemIDTags.AddUnique(SkillItem->ItemIDTag());
		}
	}
}

void ULxManagedSkillBackpackModule::OnRep_ReplicatedSkillItemIDTags()
{
	TArray<TObjectPtr<ULxSkillItem>> RemovedSkillItems;
	for (int32 Index = SkillItemList.Num() - 1; Index >= 0; --Index)
	{
		ULxSkillItem* SkillItem = SkillItemList[Index];
		if (!SkillItem || (!SkillItem->GetRuneSkillId().IsValid()
			&& !ReplicatedSkillItemIDTags.Contains(SkillItem->ItemIDTag())))
		{
			if (SkillItem)
			{
				RemovedSkillItems.Add(SkillItem);
			}
			SkillItemList.RemoveAt(Index);
		}
	}
	for (const FGameplayTag SkillItemIDTag : ReplicatedSkillItemIDTags)
	{
		// 保留仍拥有的技能实例，使快捷栏引用与技能背包保持一致。
		if (ContainsSkillItem(SkillItemIDTag))
		{
			continue;
		}
		ULxSkillItem* SkillItem = Cast<ULxSkillItem>(
			ULxItemBase::CreateItemObject(this, FLxItemQuote(SkillItemIDTag, 1)));
		if (SkillItem && SkillItem->ItemIsValid())
		{
			SkillItemList.Add(SkillItem);
		}
	}

	RebuildSkillItemSlots();
	for (ULxSkillItem* SkillItem : RemovedSkillItems)
	{
		SkillItem->InvalidateSkillItem();
	}
	OnDataChange.Broadcast();
}
