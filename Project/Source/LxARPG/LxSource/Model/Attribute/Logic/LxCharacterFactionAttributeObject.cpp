#include "LxCharacterFactionAttributeObject.h"
#include "LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

#include "Net/UnrealNetwork.h"

void ULxCharacterFactionAttributeObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterFactionAttributeObject, CharacterFaction);
}

ELxCharacterFactionRelation ULxCharacterFactionAttributeObject::GetFactionRelation(const FGameplayTagContainer& InTargetFactionTags) const
{
	const auto& Faction = GetEffectiveFaction();
	if (Faction.FriendlyTags.HasAny(InTargetFactionTags)) return ELxCharacterFactionRelation::Friendly;
	if (Faction.HostileTags.HasAny(InTargetFactionTags)) return ELxCharacterFactionRelation::Hostile;
	return ELxCharacterFactionRelation::Neutral;
}

const FLxCharacterFactionData& ULxCharacterFactionAttributeObject::GetEffectiveFaction() const
{
	const auto* AI = Cast<ALxAICharacter>(GetCharacterOwner());
	const auto* Leader = AI ? AI->GetPartyLeader() : nullptr;
	const auto* Attributes = IsValid(Leader) ? Leader->GetCharacterAttributeComponent() : nullptr;
	const auto* PartyFaction = Attributes ? Attributes->GetFactionAttributeObject() : nullptr;
	return PartyFaction ? PartyFaction->CharacterFaction : CharacterFaction;
}

void ULxCharacterFactionAttributeObject::SetCharacterFactionData(
	const FLxCharacterFactionData& InCharacterFaction)
{
	CharacterFaction = InCharacterFaction;
}
