#include "LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntryTableConfig.h"

ULxEquipment::ULxEquipment()
{
	m_fEquipmentInformation = FLxEquipmentInformation();
}

ULxEquipment::~ULxEquipment()
{
}

ELxItemUseState ULxEquipment::ItemUse()
{
	const FGameplayTag Item = ItemIDTag();
	if (Item.GetTagName() != TEXT("物品.装备.背包扩展")) return ELxItemUseState::InstallEquipment;
	return UseFromOwnedBackpack();
}

FLxString ULxEquipment::ItemCountText()
{
	return m_fEquipmentInformation.ItemCount > 1 ? FLxString(m_fEquipmentInformation.ItemCount) : FLxString();
}

ELxEquipmentType ULxEquipment::EquipmentType() const
{
	return m_fEquipmentInformation.EquipmentType;
}

bool FLxEquipmentInformation::AllowsEntry(FGameplayTag EntryID) const
{
    const FLxEntryBase* Entry = LxEntryConfig::GetEntryData(EntryID);
    return Entry && Entry->ApplicablePlacements.HasTagExact(EntryPlacement);
}

FGameplayTag FLxEquipmentInformation::GetHandSlotTag() const
{
    if (ItemIDTag.MatchesTag(LxTag_Item_Equipment_Weapon)) return LxTag_Item_Equipment_Weapon;
    if (ItemIDTag.MatchesTag(LxTag_Item_Equipment_Deputy)) return LxTag_Item_Equipment_Deputy;
    if (ItemIDTag.RequestDirectParent() != LxTag_Item_Equipment) return {};
    switch (EquipmentType)
    {
    case ELxEquipmentType::Weapon:
    case ELxEquipmentType::OneHandedWeapon:
    case ELxEquipmentType::TwoHandedWeapon:
        return LxTag_Item_Equipment_Weapon;
    case ELxEquipmentType::Deputy:
        return LxTag_Item_Equipment_Deputy;
    default:
        return {};
    }
}

TArray<FGameplayTag> ULxEquipment::GetBasicAttackSkills() const
{
    if (GetHandSlotTag() != LxTag_Item_Equipment_Weapon) return {};
    const auto* Visual = m_fEquipmentInformation.VisualDefinition.LoadSynchronous();
    if (Visual && !Visual->MeleeSkills.IsEmpty()) return Visual->MeleeSkills;
    static const FGameplayTag DefaultStrike = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.碎岩重击"));
    return {DefaultStrike};
}

bool ULxEquipment::IsTwoHandedWeapon() const
{
    return EquipmentType() == ELxEquipmentType::TwoHandedWeapon
        && GetHandSlotTag() == LxTag_Item_Equipment_Weapon;
}

FLxEquipmentInformation ULxEquipment::EquipmentInformation() const
{
	return m_fEquipmentInformation;
}

void ULxEquipment::SetItemData(const FLxItemInformationBase* InItemData, FLxItemCount InItemCount)
{
	if (InItemData)
	{
		if (InItemData->ItemType == ELxItemType::Equipment)
		{
			m_fEquipmentInformation = *static_cast<const FLxEquipmentInformation*>(InItemData);
			m_fEquipmentInformation.ItemCount = 1;
            m_fEquipmentInformation.ItemCountMax = 1;
            InstanceID = FGuid::NewGuid();
            m_fEquipmentInformation.Enhancement = FMath::Max(0, m_fEquipmentInformation.EnhancementValueOverride) / 100.f;
            // 静态表未填写ID的占位项与旧加载行为一致，不作为实际词条或稀有度计数。
            int32 NormalCount = 0;
            m_fEquipmentInformation.ItemEntryConfigs.RemoveAll([this, &NormalCount](const FLxItemEntryConfig& Entry)
            {
                return !Entry.EntryQuote.EntryID.IsValid()
                    || (m_fEquipmentInformation.EntryPlacement.IsValid() && !m_fEquipmentInformation.AllowsEntry(Entry.EntryQuote.EntryID))
                    || (Entry.EntryLogicType != ELxEntryLogicType::Base && ++NormalCount > MaxNormalEntries);
            });
            // 旧分类只用于读取兼容；装备运行时统一为基础与普通两类。
            for (FLxItemEntryConfig& Entry : m_fEquipmentInformation.ItemEntryConfigs)
            {
                if (Entry.EntryLogicType != ELxEntryLogicType::Base) Entry.EntryLogicType = ELxEntryLogicType::Normal;
            }
            m_fEquipmentInformation.ItemRarity = CalculateRarity(HasFixedEntries(), GetNormalEntries().Num());
		}
	}
}

FLxItemInformationBase* ULxEquipment::ItemBase()
{
	return &m_fEquipmentInformation;
}

TArray<FLxEquipmentEntry> ULxEquipment::GetNormalEntries() const
{
    TArray<FLxEquipmentEntry> Result;
    for (const FLxItemEntryConfig& Entry : m_fEquipmentInformation.ItemEntryConfigs)
    {
        if (Entry.EntryLogicType == ELxEntryLogicType::Base) continue;
        FLxEquipmentEntry& Normal = Result.AddDefaulted_GetRef();
        Normal.EntryID = Entry.EntryQuote.EntryID;
        Normal.Proportion = Entry.EntryQuote.EntryProportion;
    }
    return Result;
}

ELxItemRarityType ULxEquipment::CalculateRarity(bool bFixed, int32 Count)
{
    if (bFixed) return Count < MaxNormalEntries * .4f ? ELxItemRarityType::Legend : ELxItemRarityType::Epic;
    if (Count < MaxNormalEntries * .1f) return ELxItemRarityType::Ordinary;
    if (Count < MaxNormalEntries * .4f) return ELxItemRarityType::Advanced;
    if (Count < MaxNormalEntries * .6f) return ELxItemRarityType::Rare;
    return ELxItemRarityType::Mythic;
}

FLxEquipmentSaveRecord ULxEquipment::CaptureEquipmentState() const
{
    FLxEquipmentSaveRecord State;
    State.EquipmentID = m_fEquipmentInformation.ItemIDTag;
    State.Enhancement = GetEnhancement();
    State.SocketGem = SocketGem;
    if (!HasFixedEntries()) State.NormalEntries = GetNormalEntries();
    return State;
}

TArray<FGameplayTag> ULxEquipment::GetSupportedGems()
{
    return {
        FGameplayTag::RequestGameplayTag(TEXT("物品.材料.粗糙红宝石"), false),
        FGameplayTag::RequestGameplayTag(TEXT("物品.材料.精细切割红宝石"), false),
        FGameplayTag::RequestGameplayTag(TEXT("物品.材料.蓝纹玛瑙"), false),
        FGameplayTag::RequestGameplayTag(TEXT("物品.材料.矿石.星辉水晶"), false)
    };
}

bool ULxEquipment::CanSocketGem(FGameplayTag Gem) const
{
    if (!Gem.IsValid()) return true;
    const FName Name = Gem.GetTagName();
    const FGameplayTag Staff = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.法杖"), false);
    const bool bStaff = m_fEquipmentInformation.ItemIDTag.MatchesTag(Staff);
    const bool bJewelry = m_fEquipmentInformation.EquipmentType == ELxEquipmentType::Jewelry;
    if (Name == TEXT("物品.材料.粗糙红宝石"))
        return m_fEquipmentInformation.ItemIDTag.GetTagName() == TEXT("物品.装备.武器.法杖.单手法杖.村里最好的法杖")
            || m_fEquipmentInformation.ItemIDTag.GetTagName() == TEXT("物品.装备.副手.水晶球.村里最好的水晶球");
    if (Name == TEXT("物品.材料.矿石.星辉水晶")) return bStaff;
    return (bStaff || bJewelry) && (Name == TEXT("物品.材料.精细切割红宝石") || Name == TEXT("物品.材料.蓝纹玛瑙"));
}

FText ULxEquipment::GetSocketGemName(FGameplayTag Gem)
{
    const auto* Info = Gem.IsValid() ? LxItemConfig::GetItemData(Gem) : nullptr;
    return Info ? Info->ItemDisplayName : NSLOCTEXT("GemSocket", "Empty", "空槽");
}

bool ULxEquipment::SetSocketGem(FGameplayTag Gem)
{
    if (!CanSocketGem(Gem)) return false;
    SocketGem = Gem;
    return true;
}

bool ULxEquipment::RebuildEquipment(float Enhancement, const TArray<FLxEquipmentEntry>& Entries)
{
    if (!FMath::IsFinite(Enhancement) || Enhancement < 0.f || Entries.Num() > MaxNormalEntries) return false;
    const FLxItemInformationBase* Static = LxItemConfig::GetItemData(m_fEquipmentInformation.ItemIDTag);
    if (!Static || Static->ItemType != ELxItemType::Equipment) return false;
    TArray<FLxItemEntryConfig> Configs;
    for (const FLxItemEntryConfig& Config : Static->ItemEntryConfigs)
    {
        if (Config.EntryLogicType == ELxEntryLogicType::Base && Config.EntryQuote.EntryID.IsValid()
            && (!m_fEquipmentInformation.EntryPlacement.IsValid() || m_fEquipmentInformation.AllowsEntry(Config.EntryQuote.EntryID))) Configs.Add(Config);
    }
    const int32 BaseCount = Configs.Num();
    int32 NormalCount = 0;
    for (const FLxEquipmentEntry& Entry : Entries)
    {
        // 已转为基础配置的旧实例词条不再重复生效；锻造也会排除装备已拥有的词条。
        if (TArrayView<const FLxItemEntryConfig>(Configs.GetData(), BaseCount).ContainsByPredicate(
            [&Entry](const FLxItemEntryConfig& Config) { return Config.EntryQuote.EntryID == Entry.EntryID; }))
        {
            continue;
        }
        // 词条比例带符号，减益也必须能按原值恢复。
        if (!LxEntryConfig::GetEntryData(Entry.EntryID) || !FMath::IsFinite(Entry.Proportion)) return false;
        // 读旧档时跳过已不适用于本底子的普通词条，继续恢复装备及其强化度。
        if (m_fEquipmentInformation.EntryPlacement.IsValid() && !m_fEquipmentInformation.AllowsEntry(Entry.EntryID)) continue;
        FLxEntryQuote Quote;
        Quote.EntryID = Entry.EntryID;
        Quote.EntryProportion = float(FMath::RoundToDouble(double(Entry.Proportion) * 100.) / 100.);
        Configs.Emplace(Quote, ELxEntryLogicType::Normal);
        ++NormalCount;
    }
    const float Previous = GetEnhancement();
    m_fEquipmentInformation.Enhancement = float(FMath::RoundToDouble(double(Enhancement) * 100.) / 100.);
    if (!ULxItemBase::RestoreItemEntries(Configs))
    {
        m_fEquipmentInformation.Enhancement = Previous;
        return false;
    }
    m_fEquipmentInformation.ItemRarity = CalculateRarity(HasFixedEntries(), NormalCount);
    return true;
}

bool ULxEquipment::RestoreEquipmentState(const FLxEquipmentSaveRecord& State, const FGuid& InInstanceID)
{
    if (State.EquipmentID != m_fEquipmentInformation.ItemIDTag || !InInstanceID.IsValid()
        || (HasFixedEntries() && !State.NormalEntries.IsEmpty()) || !CanSocketGem(State.SocketGem)) return false;
    TArray<FLxEquipmentEntry> Entries = State.NormalEntries;
    if (HasFixedEntries())
    {
        Entries.Reset();
        const FLxItemInformationBase* Static = LxItemConfig::GetItemData(State.EquipmentID);
        if (!Static) return false;
        for (const FLxItemEntryConfig& Config : Static->ItemEntryConfigs)
        {
            if (Config.EntryLogicType == ELxEntryLogicType::Base || !Config.EntryQuote.EntryID.IsValid()
                || Entries.Num() >= MaxNormalEntries) continue;
            FLxEquipmentEntry& Entry = Entries.AddDefaulted_GetRef();
            Entry.EntryID = Config.EntryQuote.EntryID;
            Entry.Proportion = Config.EntryQuote.EntryProportion;
        }
    }
    if (!RebuildEquipment(State.Enhancement, Entries)) return false;
    InstanceID = InInstanceID;
    SocketGem = State.SocketGem;
    return true;
}

bool ULxEquipment::RestoreItemEntries(const TArray<FLxItemEntryConfig>& InEntries)
{
    if (HasFixedEntries()) return RestoreEquipmentState(CaptureEquipmentState(), InstanceID);
    TArray<FLxEquipmentEntry> Entries;
    for (const FLxItemEntryConfig& Config : InEntries)
    {
        if (Config.EntryLogicType == ELxEntryLogicType::Base) continue;
        FLxEquipmentEntry& Entry = Entries.AddDefaulted_GetRef();
        Entry.EntryID = Config.EntryQuote.EntryID;
        Entry.Proportion = Config.EntryQuote.EntryProportion;
    }
    return RebuildEquipment(GetEnhancement(), Entries);
}

bool ULxEquipment::ApplyCraftingState(float Enhancement, const TArray<FLxEquipmentEntry>& Entries)
{
    // 打造提交必须完整通过校验，防止跳过非法词条后仍报告成功并扣费。
    if (m_fEquipmentInformation.EntryPlacement.IsValid())
    {
        for (const FLxEquipmentEntry& Entry : Entries)
            if (!m_fEquipmentInformation.AllowsEntry(Entry.EntryID)) return false;
    }
    if (HasFixedEntries())
    {
        const TArray<FLxEquipmentEntry> Current = GetNormalEntries();
        if (Current.Num() != Entries.Num()) return false;
        for (int32 Index = 0; Index < Current.Num(); ++Index)
            if (Current[Index].EntryID != Entries[Index].EntryID || Current[Index].Proportion != Entries[Index].Proportion) return false;
    }
    return RebuildEquipment(Enhancement, Entries);
}
