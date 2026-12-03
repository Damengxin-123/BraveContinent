#include "CharacterSystem/BCAttributeSet.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "Character/BCCharacterDefinition.h"

void UBCAttributeSet::AdvanceResources(float DeltaSeconds, bool bSprinting)
{
	if (Content) if (auto* Effects = Content->GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>()) Effects->AdvanceResources(DeltaSeconds, bSprinting);
}

bool UBCAttributeSet::TrySpendStamina(float Amount)
{
	if (!Content || !FMath::IsFinite(Amount) || Amount < 0.00f) return false;
	UBCCharacterEffectComponent* Effects = Content->GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>();
	if (!Effects) return false;
	FBCGameplayEntry Entry;
	Entry.Type = EBCEntryType::Resource;
	Entry.Resource = EBCResource::Stamina;
	Entry.Magnitude = -Amount;
	return Effects->ApplyEntry(Entry, Effects->MakeSource(EBCSourceKind::Other, TEXT("运动消耗"), Content->GetOwner()), EBCApplyPolicy::Instant).bSuccess;
}

float UBCAttributeSet::GetStamina() const { return Content ? Content->GetResource(EBCResource::Stamina) : 0.00f; }

float UBCAttributeSet::GetStaminaRatio() const
{
	return Content ? GetStamina() / FMath::Max(1.00f, Content->GetAttribute(EBCAttribute::MaxStamina)) : 0.00f;
}

void UBCAttributeSet::FillSnapshot(FBCCharacterSnapshot& Snapshot) const
{
	if (!Content || !Content->GetDefinition()) return;
	Snapshot.CharacterName = Content->GetDefinition()->CharacterName;
	Snapshot.Health = Content->GetResource(EBCResource::Health);
	Snapshot.MaxHealth = Content->GetAttribute(EBCAttribute::MaxHealth);
	Snapshot.Mana = Content->GetResource(EBCResource::Mana);
	Snapshot.MaxMana = Content->GetAttribute(EBCAttribute::MaxMana);
	Snapshot.Stamina = GetStamina();
	Snapshot.MaxStamina = Content->GetAttribute(EBCAttribute::MaxStamina);
}

void UBCAttributeSet::ResetResources()
{
	if (Content) if (auto* Effects = Content->GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>()) Effects->ResetResources();
}
