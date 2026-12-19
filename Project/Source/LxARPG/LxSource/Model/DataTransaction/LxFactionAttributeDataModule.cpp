#include "LxCharacterDataModules.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxDefenseTowerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxTrainingDummyCharacter.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

#include "Net/UnrealNetwork.h"

void ULxFactionAttributeDataModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxFactionAttributeDataModule, CharacterFaction);
}

ELxCharacterFactionRelation ULxFactionAttributeDataModule::GetFactionRelation(const FGameplayTagContainer& InTargetFactionTags) const
{
	const auto& Faction = GetEffectiveFaction();
	if (Faction.FriendlyTags.HasAny(InTargetFactionTags)) return ELxCharacterFactionRelation::Friendly;
	if (Faction.HostileTags.HasAny(InTargetFactionTags)) return ELxCharacterFactionRelation::Hostile;
	return ELxCharacterFactionRelation::Neutral;
}

FLxCharacterFactionData ULxFactionAttributeDataModule::GetEffectiveFaction() const
{
	const auto* AI = Cast<ALxAICharacter>(GetCharacterOwner());
	const auto* Leader = AI ? AI->GetPartyLeader() : nullptr;
	const auto* Data = IsValid(Leader) ? Leader->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data && Data->HasFeature(ELxCharacterFeature::DataManagement) ? Data->GetNativeFaction() : CharacterFaction;
}

void ULxFactionAttributeDataModule::SetCharacterFactionData(
	const FLxCharacterFactionData& InCharacterFaction)
{
	CharacterFaction = InCharacterFaction;
}

void ULxFactionAttributeDataModule::InitializeFaction()
{
	const auto* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || !IsFactionConfigurationEmpty()) return;

	const bool bCitizen = Character->IsA<ALxPlayerCharacter>() || Character->IsA<ALxDefenseTowerCharacter>();
	if (!bCitizen && !Character->IsA<ALxTrainingDummyCharacter>()) return;
	const auto Citizen = FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.市民"), false);
	const auto Monster = FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.怪物"), false);
	if (Citizen.IsValid() && Monster.IsValid())
	{
		CharacterFaction.FriendlyTags.AddTag(bCitizen ? Citizen : Monster);
		CharacterFaction.HostileTags.AddTag(bCitizen ? Monster : Citizen);
	}
}

ELxCharacterFactionRelation ULxFactionAttributeDataModule::GetCharacterFactionRelation(const ALxBaseCharacter* TargetCharacter) const
{
	if (!IsValid(TargetCharacter) || TargetCharacter == GetCharacterOwner()) return ELxCharacterFactionRelation::Friendly;
	const auto* Leader = FLxCompanionCombat::GetPartyOwner(GetCharacterOwner());
	if (Leader && Leader == FLxCompanionCombat::GetPartyOwner(TargetCharacter)) return ELxCharacterFactionRelation::Friendly;

	const auto* Target = TargetCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	return Target && Target->HasFeature(ELxCharacterFeature::DataManagement)
		? GetFactionRelation(Target->GetFriendlyTags())
		: ELxCharacterFactionRelation::Neutral;
}
