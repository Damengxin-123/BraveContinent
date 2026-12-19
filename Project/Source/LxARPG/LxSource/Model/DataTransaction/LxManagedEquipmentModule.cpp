#include "LxManagedEquipmentModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxShortcutSaveData.h"
#include "LxCharacterItemManagementComponent.h"
#include "Net/UnrealNetwork.h"

#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "Misc/ScopeExit.h"

void ULxManagedEquipmentModule::OnModuleInitialize()
{
	InitializeEquipmentSlots();
	SyncReplicatedEquipment();
	OnDataChange.Broadcast();
}

TArray<TObjectPtr<ULxItemSlotData>>& ULxManagedEquipmentModule::GetEquipmentSlots()
{
	return m_vEquipmentSlots;
}

bool ULxManagedEquipmentModule::OwnsEquipmentSlot(const ULxItemSlotData* Slot) const
{
    return Slot && m_vEquipmentSlots.Contains(Slot);
}

ELxItemSlotDropResult ULxManagedEquipmentModule::MoveEquipmentItem(ULxItemSlotData* Target, ULxItemSlotData* Source)
{
    if (!Target || !Source || Target == Source || !Source->IsValid()) return ELxItemSlotDropResult::FailedInvalidSource;
    const bool bSwap = Target->IsValid();
    return CommitEquipmentChange(Target, Source, Source->GetItem())
        ? (bSwap ? ELxItemSlotDropResult::Swapped : ELxItemSlotDropResult::EnterSuccess)
        : ELxItemSlotDropResult::CannotEnter;
}

bool ULxManagedEquipmentModule::SetEquipmentItem(ULxItemSlotData* Target, ULxItemBase* Item)
{
    if (!OwnsEquipmentSlot(Target) || !Item) return false;
    if (Target->GetItem() == Item) return true;
    // 已存在于背包的实例必须移出原格，不能因直接安装接口形成两份引用。
    if (auto* Backpack = GetItemManager())
        for (ULxItemSlotData* Slot : Backpack->BackpackSlots())
            if (Slot && Slot->GetItem() == Item) return CommitEquipmentChange(Target, Slot, Item);
    for (ULxItemSlotData* Slot : m_vEquipmentSlots)
        if (Slot && Slot->GetItem() == Item) return false;
    return CommitEquipmentChange(Target, nullptr, Item);
}

bool ULxManagedEquipmentModule::CommitEquipmentChange(ULxItemSlotData* Target, ULxItemSlotData* Source, ULxItemBase* Item)
{
    if (bCommittingEquipment || (GetOwner() && !GetOwner()->HasAuthority()) || !Target || !Item || !Item->ItemIsValid()
        || !Target->ItemIsEnter() || !Target->AcceptsItemType(Item)
        || (Source && (!Source->ItemIsLeave() || Source->GetItem() != Item))) return false;
    if (!OwnsEquipmentSlot(Target) && !OwnsEquipmentSlot(Source)) return false;
    // 只处理同一角色装备栏，跨角色交换仍由专门的交易流程接管。
    for (ULxItemSlotData* Slot : {Target, Source})
        if (Slot && Slot->GetSlotType() == ELxItemSlotType::Equipment && !OwnsEquipmentSlot(Slot)) return false;
    ULxItemBase* Previous = Target->GetItem();
    if (Source && Previous && (!Source->ItemIsEnter() || !Source->AcceptsItemType(Previous))) return false;
    auto* Backpack = GetItemManager();
    for (ULxItemSlotData* Slot : {Target, Source})
        if (Slot && !OwnsEquipmentSlot(Slot) && (!Backpack || !Backpack->BackpackSlots().Contains(Slot))) return false;
    TMap<ULxItemSlotData*, ULxItemBase*> Planned;
    Planned.Add(Target, Item);
    if (Source) Planned.Add(Source, Previous);
    /** 查询事务提交后的槽位内容，包含即将空出的来源格。 */
    auto After = [&Planned](ULxItemSlotData* Slot) -> ULxItemBase*
    {
        if (!Slot) return nullptr;
        ULxItemBase* const* Value = Planned.Find(Slot);
        return Value ? *Value : Slot->GetItem();
    };
    /** 为卸下装备保留一个可用背包格，保留完整物品实例与强化词条。 */
    auto ReturnToBackpack = [&Planned, &After, Backpack](ULxItemBase* Removed) -> bool
    {
        if (!Removed) return true;
        if (!Backpack) return false;
        for (ULxItemSlotData* Slot : Backpack->BackpackSlots())
            if (Slot && !After(Slot) && Slot->ItemIsEnter() && Removed->ItemIDTag().MatchesTag(Slot->GetItemTypeTag()))
            {
                Planned.Add(Slot, Removed);
                return true;
            }
        return false;
    };
    ULxItemSlotData* Main = nullptr;
    ULxItemSlotData* Deputy = nullptr;
    for (ULxItemSlotData* Slot : m_vEquipmentSlots)
    {
        if (Slot->GetItemTypeTag().MatchesTag(LxTag_Item_Equipment_Weapon)) Main = Slot;
        if (Slot->GetItemTypeTag().MatchesTag(LxTag_Item_Equipment_Deputy)) Deputy = Slot;
    }
    const auto* Weapon = Cast<ULxEquipment>(After(Main));
    if (Weapon && Weapon->IsTwoHandedWeapon() && After(Deputy))
    {
        // 双手武器装备后，不允许用正向或反向交换重新塞入副手。
        if (Planned.Contains(Deputy)) return false;
        ULxItemBase* Removed = After(Deputy);
        Planned.Add(Deputy, nullptr);
        if (!ReturnToBackpack(Removed)) return false;
    }
    if (!Source && !ReturnToBackpack(Previous)) return false;
    TArray<UObject*> Containers;
    for (const auto& Pair : Planned)
    {
        if (LxSafeItemOperations::IsSlotBusy(Pair.Key)) return false;
        Containers.AddUnique(Pair.Key->GetOuter());
    }
    if (!LxSafeItemOperations::AcquireContainerOperationLocks(Containers)) return false;
    ON_SCOPE_EXIT { LxSafeItemOperations::ReleaseContainerOperationLocks(Containers); };
    {
        TGuardValue<bool> Batch(bCommittingEquipment, true);
        if (Backpack) Backpack->BeginEquipmentBatch();
        // 先静默写完全部槽位，再发事件；模型、技能及属性只能看到合法的最终状态。
        for (const auto& Pair : Planned)
            if (Pair.Value) Pair.Key->SetItem(Pair.Value, false); else Pair.Key->ClearItem(false);
        for (const auto& Pair : Planned) Pair.Key->NotifyItemDataChanged();
        if (Backpack) Backpack->EndEquipmentBatch();
    }
    SyncReplicatedEquipment();
    OnDataChange.Broadcast();
    return true;
}

void ULxManagedEquipmentModule::InitializeEquipmentSlots()
{
	if (!m_vEquipmentSlots.IsEmpty())
	{
		return;
	}

	if (EquipmentSlotsConfig.IsEmpty())
	{
		SetDefauitEquipmentSlotsConfig();
	}

	for (int32 Index = 0; Index < EquipmentSlotsConfig.Num(); ++Index)
	{
		ULxItemSlotData* NewSlot = NewObject<ULxItemSlotData>(this);
		NewSlot->SetSlotIndex(Index);
		NewSlot->InitItemSlot(ELxItemSlotType::Equipment, EquipmentSlotsConfig[Index], nullptr);
		NewSlot->OnItemDataChanged.AddUObject(this, &ULxManagedEquipmentModule::HandleEquipmentSlotChanged);
		m_vEquipmentSlots.Add(NewSlot);
	}
}

void ULxManagedEquipmentModule::SetDefauitEquipmentSlotsConfig()
{
	EquipmentSlotsConfig.Empty();
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Weapon);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Deputy);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Helmet);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Armor);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Leggings);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Boots);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Glove);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Belt);
	EquipmentSlotsConfig.Add(LxTag_Item_Equipment_Jewelry);
}

void ULxManagedEquipmentModule::HandleEquipmentSlotChanged(ULxItemBase*)
{
	if (bCommittingEquipment || bRestoringEquipment) return;
	SyncReplicatedEquipment();
	OnDataChange.Broadcast();
}

bool ULxManagedEquipmentModule::RestoreEquipmentSaveData(const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return false;
	}
	InitializeEquipmentSlots();
	TArray<TObjectPtr<ULxItemSlotData>> RestoredSlots;
	for (int32 Index = 0; Index < EquipmentSlotsConfig.Num(); ++Index)
	{
		ULxItemSlotData* Slot = NewObject<ULxItemSlotData>(this);
		Slot->SetSlotIndex(Index);
		Slot->InitItemSlot(ELxItemSlotType::Equipment, EquipmentSlotsConfig[Index], nullptr);
		RestoredSlots.Add(Slot);
	}
	if (!LxItemSaveData::RestoreSlots(this, InSlots, RestoredSlots))
	{
		return false;
	}
    bool bTwoHands = false;
    bool bDeputy = false;
    for (ULxItemSlotData* Slot : RestoredSlots)
    {
        if (const auto* Weapon = Cast<ULxEquipment>(Slot->GetItem())) bTwoHands |= Weapon->IsTwoHandedWeapon();
        bDeputy |= Slot->IsValid() && Slot->GetItemTypeTag().MatchesTag(LxTag_Item_Equipment_Deputy);
    }
    // 角色存档入口先迁移旧副手；其他批量恢复入口也不能装入互斥组合。
    if (bTwoHands && bDeputy) return false;
	if (!bApply)
	{
		return true;
	}
	for (ULxItemSlotData* OldSlot : m_vEquipmentSlots)
	{
		if (OldSlot)
		{
			OldSlot->OnItemDataChanged.RemoveAll(this);
		}
	}
	m_vEquipmentSlots = MoveTemp(RestoredSlots);
	for (ULxItemSlotData* Slot : m_vEquipmentSlots)
	{
		Slot->OnItemDataChanged.AddUObject(this, &ULxManagedEquipmentModule::HandleEquipmentSlotChanged);
	}
	SyncReplicatedEquipment();
	OnDataChange.Broadcast();
	return true;
}

void ULxManagedEquipmentModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ULxManagedEquipmentModule, ReplicatedEquipmentSlots);
}

void ULxManagedEquipmentModule::SyncReplicatedEquipment()
{
    if (GetOwner() && GetOwner()->HasAuthority()) LxItemSaveData::CaptureSlots(m_vEquipmentSlots, ReplicatedEquipmentSlots);
}

void ULxManagedEquipmentModule::OnRep_EquipmentSlots()
{
	// 复制会替换物品实例，先保留快捷栏来源，再按真实槽位重新绑定。
	auto* Data = GetItemManager() ? GetItemManager()->GetTransaction() : nullptr;
	TArray<FLxShortcutSaveRecord> Bindings;
	if (Data) Data->CaptureLANShortcuts(Bindings);

    InitializeEquipmentSlots();
    TGuardValue<bool> Restoring(bRestoringEquipment, true);
    if (LxItemSaveData::RestoreSlots(this, ReplicatedEquipmentSlots, m_vEquipmentSlots))
    {
        if (Data && !Bindings.IsEmpty()) Data->RestoreLANShortcuts(Bindings);
        OnDataChange.Broadcast();
    }
}
