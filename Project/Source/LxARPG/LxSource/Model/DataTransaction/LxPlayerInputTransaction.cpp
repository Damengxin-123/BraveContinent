#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"

void ULxCharacterDataTransactionComponent::BindPlayerInput(ULxPlayerControlComponent* Source)
{
	if (!Source || Source->GetOwner() != GetOwner()) return;
	Source->OnInput.RemoveAll(this);
	Source->OnInput.AddUObject(this, &ThisClass::RouteShortcut);
	for (int32 Key = int32(ELxInputActionID::Shortcut0); Key <= int32(ELxInputActionID::Shortcut9); ++Key)
		Source->Listen(ELxInputActionID(Key));
	Source->Listen(ELxInputActionID::ShortcutUse);
	Source->Listen(ELxInputActionID::ShortcutSwitch);
}

void ULxCharacterDataTransactionComponent::ReleasePlayerInput()
{
	if (auto* Source = GetOwner()->FindComponentByClass<ULxPlayerControlComponent>())
		Source->OnInput.RemoveAll(this);
	FinishShortcut(true);
	FallbackShortcut = INDEX_NONE;
	ShortcutReceiver.Unbind();
}

void ULxCharacterDataTransactionComponent::FinishShortcut(bool bCancel)
{
	if (bShortcutAttack)
	{
		bShortcutAttack = false;
		if (bCancel) CancelCombatAction(); else EndBasicAttack();
	}
	if (bShortcutCast)
	{
		bShortcutCast = false;
		StopHeldSkillCast(bCancel);
	}
}

void ULxCharacterDataTransactionComponent::RouteShortcut(ELxInputActionID Action, FLxInputValue Value)
{
	constexpr int32 Count = ULxCharacterSaveComponent::ShortcutSlotCount;
	const int32 Key = int32(Action) - int32(ELxInputActionID::Shortcut0);
	const bool bNumber = Key >= 0 && Key < Count;
	if (!bNumber && Action != ELxInputActionID::ShortcutUse && Action != ELxInputActionID::ShortcutSwitch) return;
	if (Action == ELxInputActionID::ShortcutUse && !Value.m_blValue && (bShortcutAttack || bShortcutCast))
	{
		FinishShortcut(false);
		return;
	}
	if (ShortcutReceiver.ExecuteIfBound(Action, Value)) return;
	if (IsResting()) return;
	if (bNumber)
	{
		auto* Slot = GetShortcutSlot(Key);
		if (!Value.m_blValue || !Slot || !Slot->IsValid()) return;
		auto* Item = Slot->GetItem();
		if (Item->ItemType() == ELxItemType::Consumable) { Slot->ItemUse(); return; }
		FinishShortcut(true);
		FallbackShortcut = FallbackShortcut == Key ? INDEX_NONE : Key;
		return;
	}
	if (Action == ELxInputActionID::ShortcutSwitch)
	{
		if (FMath::IsNearlyZero(Value.m_nVector1D)) return;
		const int32 Step = Value.m_nVector1D > 0.00f ? -1 : 1;
		int32 Pos = FallbackShortcut == INDEX_NONE ? 0 : (FallbackShortcut == 0 ? Count : FallbackShortcut);
		for (int32 I = 0; I <= Count; ++I)
		{
			Pos = (Pos + Step + Count + 1) % (Count + 1);
			const int32 Index = Pos ? Pos % Count : INDEX_NONE;
			auto* Slot = Pos ? GetShortcutSlot(Index) : nullptr;
			if (Pos && (!Slot || !Slot->IsValid())) continue;
			FinishShortcut(true);
			FallbackShortcut = Index;
			break;
		}
		return;
	}
	if (!Value.m_blValue || bShortcutAttack || bShortcutCast) return;
	if (FallbackShortcut == INDEX_NONE) { bShortcutAttack = BeginBasicAttack(); return; }
	auto* Slot = GetShortcutSlot(FallbackShortcut);
	if (!Slot || !Slot->IsValid()) return;
	auto* Item = Slot->GetItem();
	if (auto* Skill = Cast<ULxSkillItem>(Item))
	{
		if (IsBasicAttackSkill(Skill->ItemIDTag())) { bShortcutAttack = BeginBasicAttack(Skill->ItemIDTag()); return; }
		const auto Context = MakeAimSkillCastContext(Skill);
		if (Skill->GetRuneSkillId().IsValid()) { ReleaseSkillItemDirectly(Skill, Context); return; }
		const auto& Flow = Skill->GetSkillItemInformation().SkillFlow;
		const bool bToggle = Flow && Flow->ReleaseType == ELxSkillReleaseType::Toggle;
		bShortcutCast = StartHeldSkillItem(Skill, Context) && !bToggle;
	}
	else if (HasBow() && Item->ItemIDTag().MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢"), false)))
	{
		SelectBowAmmo(Item->ItemIDTag());
		bShortcutAttack = BeginBasicAttack();
	}
	else Slot->ItemUse();
}

void ULxCharacterDataTransactionComponent::RefreshInteractionOptions(bool bCancel)
{
	auto* Probe = GetOwner()->FindComponentByClass<ULxPlayerInteractionProbeComponent>();
	if (!Probe || !Probe->InteractionModule) return;
	if (bCancel && !Probe->InteractionModule->CanSelectEntranceOption()) Probe->InteractionModule->CancelInteraction();
	Probe->InteractionModule->RefreshEntranceOptions();
}

ULxPlayerInteractionModule* ULxCharacterDataTransactionComponent::InteractionContext(const ALxPlayerCharacter* Player)
{
	return Player ? Player->GetPlayerInteractionComponent() : nullptr;
}

ULxManagedManufacturingModule* ULxCharacterDataTransactionComponent::CraftContext(const ALxPlayerCharacter* Player)
{
	return Player ? Player->GetItemManufacturingComponent() : nullptr;
}

bool ULxCharacterDataTransactionComponent::IsInteractionInRange(ULxInteractableComponent* Target) const
{
	auto* Session = InteractionContext(Cast<ALxPlayerCharacter>(GetOwner()));
	return Session && Session->IsInteractableComponentInRange(Target);
}

bool ULxCharacterDataTransactionComponent::CanRequestInteraction(const ULxInteractionNode* Node) const
{
	auto* Session = InteractionContext(Cast<ALxPlayerCharacter>(GetOwner()));
	return Node && Session && Node->CanProcessActiveInteractionRequest(Session);
}

void ULxCharacterDataTransactionComponent::CancelInteraction()
{
	if (auto* Session = InteractionContext(Cast<ALxPlayerCharacter>(GetOwner()))) Session->CancelInteraction();
}

TArray<ULxInteractableComponent*> ULxCharacterDataTransactionComponent::GetInteractableQueue() const
{
	const auto* Session = InteractionContext(Cast<ALxPlayerCharacter>(GetOwner()));
	return Session ? Session->GetInteractableQueue() : TArray<ULxInteractableComponent*>();
}
