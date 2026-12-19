#include "NativeGameplayTags.h"
#include "LxCharacterItemManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedBackpackModule.h"
#include "LxManagedEquipmentModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxManagedArrow.h"
#include "Misc/ScopeExit.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "EngineUtils.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/World/InteractionObjects/LxHouseControl.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxTacticalSmoke.h"

namespace
{
    /** 静态表加载前登记诅咒状态。 */
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TagCurse, TEXT("角色状态.元素异常状态.诅咒"));
    /** 静态表加载前登记深渊侵蚀状态。 */
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TagAbyssCorruption, TEXT("角色状态.元素异常状态.深渊侵蚀"));
    /** 静态表加载前登记中毒状态。 */
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TagPoisonState, TEXT("角色状态.元素异常状态.中毒"));
    /** 提前登记神圣祝福，确保静态表反序列化时能识别该效果。 */
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TagHolyBlessing, TEXT("物品.buff.属性提升效果.神圣祝福"));
    /** 提前登记毒素抗性，确保静态表反序列化时能识别该效果。 */
    UE_DEFINE_GAMEPLAY_TAG_STATIC(TagAntidoteProtection, TEXT("物品.buff.属性提升效果.毒素抗性"));
    /** 先撤下维持异常的技能实例，再移除直接施加的同类状态。 */
    void DispelManagedStates(ALxPlayerCharacter* Character, const FGameplayTagContainer& States)
    {
        for (TActorIterator<ALxElementAbnormalAttachSkillUnitActor> It(Character->GetWorld()); It; ++It)
            It->DispelIfAffects(Character, States);
        auto* Attributes = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        if (!Attributes) return;
        if (States.HasTagExact(FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.中毒"), false)))
            Attributes->ClearMonsterPoison();
        for (FGameplayTag State : States)
            Attributes->RemoveStateTag(LxTag_CharacterState_ElementAbnormal, State);
    }

    /** 应用卷轴及药剂的特殊结算。普通的词条消耗品继续使用原结算。 */
    bool ApplyManagedConsumable(ALxPlayerCharacter* Character, FName Item)
    {
        if (!Character || !Character->HasAuthority()) return false;
        auto* Buffs = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        if (!Buffs) return false;
        /** 暖身药剂的冰霜抵抗。 */
        const auto FrostWarmth = FGameplayTag::RequestGameplayTag(TEXT("物品.buff.冰霜抗性"), false);
        /** 药剂生效期间的毒素抵抗。 */
        const FGameplayTag AntidoteProtection = TagAntidoteProtection;
        /** 标记中毒，可被解毒草本药剂驱除。 */
        const FGameplayTag PoisonState = TagPoisonState;
        /** 净化药剂可移除的深渊元素异常。 */
        const FGameplayTag AbyssCorruption = TagAbyssCorruption;
        /** 净化药剂可移除的诅咒状态。 */
        const FGameplayTag Curse = TagCurse;
        /** 教堂卷轴使用的全队祝福。 */
        const FGameplayTag HolyBlessing = TagHolyBlessing;
        if (Item == TEXT("物品.消耗品.抗寒药剂")) return Buffs->AddBuff(FrostWarmth, 1.00f, 120.00f, ELxCharacterEntrySource::Backpack) != nullptr;
        if (Item == TEXT("物品.消耗品.解毒药剂"))
        {
            if (!Buffs->AddBuff(AntidoteProtection, 1.00f, 30.00f, ELxCharacterEntrySource::Backpack)) return false;
            DispelManagedStates(Character, FGameplayTagContainer(PoisonState));
            return true;
        }
        if (Item == TEXT("物品.消耗品.净化药剂"))
        {
            FGameplayTagContainer Purged(AbyssCorruption);
            Purged.AddTag(Curse);
            DispelManagedStates(Character, Purged);
            return true;
        }
        if (!Buffs->AddBuff(HolyBlessing, 1.00f, 60.00f, ELxCharacterEntrySource::Backpack)) return false;
        const float BlessingRadiusMeters = 8.00f;
        for (TActorIterator<ALxBaseCharacter> It(Character->GetWorld()); It; ++It)
        {
            ALxBaseCharacter* Ally = *It;
            auto* AllyBuffs = Ally->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            if (Ally == Character || FLxCompanionCombat::GetPartyOwner(Ally) != Character
                || FVector::DistSquared(Ally->GetActorLocation(), Character->GetActorLocation()) > FMath::Square(BlessingRadiusMeters * 100.00f)
                || !AllyBuffs || !AllyBuffs->IsCharacterAlive()) continue;
            AllyBuffs->AddBuff(HolyBlessing, 1.00f, 60.00f, ELxCharacterEntrySource::Backpack);
        }
        return true;
    }
}

void ULxCharacterItemManagementComponent::ServerUseManagedItem_Implementation(int32 SlotIndex, FGameplayTag ExpectedItem)
{
	auto* Slot = BackpackModule->GetBackpackSlotAt(SlotIndex);
	if (Slot && Slot->IsValid() && Slot->GetItem()->ItemIDTag() == ExpectedItem) UseBackpackItem(SlotIndex);
}

bool ULxCharacterItemManagementComponent::UseBackpackItem(int32 SlotIndex)
{
	auto* Slot = BackpackModule->GetBackpackSlotAt(SlotIndex);
	if (!bModulesReady || bUsingItem || !Slot || !Slot->IsValid() || !GetOwner()
		|| LxSafeItemOperations::IsSlotBusy(Slot)) return false;
	TGuardValue<bool> Guard(bUsingItem, true);
	auto* Used = Slot->GetItem();
	const auto Id = Used->ItemIDTag();
	const FName Item = Id.GetTagName();
	auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	if (Item == TEXT("物品.消耗品.地契"))
	{
		if (Player && Player->GetController())
			if (auto* House = Player->GetController()->FindComponentByClass<ULxHouseControl>()) House->Open(true);
		return false;
	}
	auto* Actions = GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (ALxManagedArrow::IsPhysicalAmmo(Id))
	{
		auto* T = GetTransaction();
		return T && T->SelectBowAmmo(Id);
	}
	if (!GetOwner()->HasAuthority())
	{
		ServerUseManagedItem(SlotIndex, Id);
		return true;
	}

	const FOnLxItemUseSucceeded Listeners = Used->OnItemUseSucceeded;
	if (Item == TEXT("物品.装备.背包扩展"))
	{
		if (!BackpackModule->InstallDimensionalSatchel()) return false;
		Listeners.Broadcast(Used);
		return true;
	}
	if (Used->ItemType() == ELxItemType::Equipment)
	{
		for (ULxItemSlotData* Target : EquipmentModule->GetEquipmentSlots())
			if (Target && Target->AcceptsItemType(Used)) return EquipmentModule->SetEquipmentItem(Target, Used);
		return false;
	}

	const auto* Config = LxItemConfig::GetConsumableItemMap().Find(Id);
	if (!Config || (Actions && !Actions->CanStartConsumableAction())) return false;
	const auto Profession = Config->ProfessionToLearn;
	auto* Data = GetTransaction();
	if (Profession.IsValid())
	{
		if (!Data) return false;
		const auto Necromancer = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.召唤师.亡灵法师"), false);
		if (Item == TEXT("物品.消耗品.职业书.实习魔法师") && Necromancer.IsValid() && Data->HasProfession(Necromancer)) return false;
		FLxProfessionLearnCheckResult Check;
		if (!Data->CanLearnProfession(Profession, Check)) return false;
	}
	// 暂扣一份，效果拒绝时还原。保留使用前的监听器，最后一件物品也能触发词条。
	const int32 Previous = Used->ItemCount();
	if (!Used->SetItemCountSafely(Previous - 1, false)) return false;
	bool bCommitted = false;
	ON_SCOPE_EXIT { if (!bCommitted) Used->SetItemCountSafely(Previous, false); };
	if (Profession.IsValid() && !Data->LearnProfession(Profession, 1, true, true)) return false;
	if (Item == TEXT("物品.消耗品.回城卷轴") && (!Actions || !Actions->StartTownRecall())) return false;
	if (Item == TEXT("物品.消耗品.烟雾弹") && (!Player || !ALxTacticalSmoke::Deploy(*Player))) return false;
	if ((Item == TEXT("物品.消耗品.抗寒药剂") || Item == TEXT("物品.消耗品.解毒药剂")
		|| Item == TEXT("物品.消耗品.祝福卷轴") || Item == TEXT("物品.消耗品.净化药剂"))
		&& !ApplyManagedConsumable(Player, Item)) return false;
	bCommitted = true;
	if (Actions && Item != TEXT("物品.消耗品.回城卷轴")) Actions->StartConsumableAction();
	Used->BroadcastItemCountChanged();
	Listeners.Broadcast(Used);
	return true;
}
