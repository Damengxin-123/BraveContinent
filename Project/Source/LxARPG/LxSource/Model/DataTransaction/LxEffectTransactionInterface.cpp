#include "LxCharacterDataTransactionComponent.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCombatOutputModule.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxManagedEffectModules.h"
#include "LxEntryEffectDataModule.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

void ULxCharacterDataTransactionComponent::ProcessSkillHitEffects(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets, bool bPersistentEffect, ALxSkillUnitActor* PersistentSourceSkillUnit)
{
	auto* Combat = ResolveCombat();
	if (!Combat || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Combat->Output->ProcessSkillHitEffects(SourceSkill, InSkillEntryPackages, HitTargets, bPersistentEffect, PersistentSourceSkillUnit);
}

void ULxCharacterDataTransactionComponent::RemovePersistentSkillEffects(ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& EffectTargets)
{
	auto* Combat = ResolveCombat();
	if (!Combat || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Combat->Output->RemovePersistentSkillEffects(SourceSkillUnit, EffectTargets);
}

bool ULxCharacterDataTransactionComponent::BuildOutgoingEffectPackage(const FLxEffectPackage& InSourceEffectPackage, AActor* TargetActor, FLxEffectPackage& OutEffectPackage)
{
	auto* Combat = ResolveCombat();
	if (!Combat)
	{
		OutEffectPackage = {};
		return false;
	}
	return Combat->Output->BuildOutgoingEffectPackage(InSourceEffectPackage, TargetActor, OutEffectPackage);
}

bool ULxCharacterDataTransactionComponent::ReceiveIncomingEffectPackage(const FLxEffectPackage& InEffectPackage, FLxDamageReceiveResult& OutDamageReceiveResult, bool bApplyResult)
{
	auto* Data = ResolveDataManagement();
	if (!Data || (bApplyResult && (!GetOwner() || !GetOwner()->HasAuthority())))
	{
		OutDamageReceiveResult = {};
		return false;
	}
	return Data->EffectProcess->ReceiveIncomingEffectPackage(InEffectPackage, OutDamageReceiveResult, bApplyResult);
}

bool ULxCharacterDataTransactionComponent::ApplyOrUpdateCachedEffectPackage(FName EffectCacheHandle, const FLxEffectPackage& InEffectPackage)
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	return Data->EffectCache->ApplyOrUpdateCachedEffectPackage(EffectCacheHandle, InEffectPackage);
}

bool ULxCharacterDataTransactionComponent::RemoveCachedEffectPackage(FName EffectCacheHandle)
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	return Data->EffectCache->RemoveCachedEffectPackage(EffectCacheHandle);
}

void ULxCharacterDataTransactionComponent::ClearCachedEffectPackages()
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Data->EffectCache->ClearCachedEffectPackages();
}

int32 ULxCharacterDataTransactionComponent::GetCachedEffectPackageCount() const
{
	auto* Data = ResolveDataManagement();
	if (!Data)
	{
		return 0;
	}
	return Data->EffectCache->GetCachedEffectPackageCount();
}

bool ULxCharacterDataTransactionComponent::SendEffectPackageToTarget(const FLxEffectPackage& InEffectPackage, AActor* TargetActor)
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	return Data->EffectTransfer->SendEffectPackageToTarget(InEffectPackage, TargetActor);
}

void ULxCharacterDataTransactionComponent::SendEffectPackageToTargets(const FLxEffectPackage& InEffectPackage, const TArray<AActor*>& TargetActors)
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Data->EffectTransfer->SendEffectPackageToTargets(InEffectPackage, TargetActors);
}

bool ULxCharacterDataTransactionComponent::ReceiveEffectPackage(const FLxEffectPackage& InEffectPackage)
{
	auto* Data = ResolveDataManagement();
	if (!Data || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	return Data->EffectTransfer->ReceiveEffectPackage(InEffectPackage);
}

FName ULxCharacterDataTransactionComponent::MakeEffectCacheHandle(const FLxEffectSourceContext& SourceContext)
{
	return SourceContext.MakeSourceKey();
}

bool ULxCharacterDataTransactionComponent::HasRecentCombatActivity() const
{
	const auto* Data = ResolveDataManagement();
	return Data && Data->EntryEffects->RecentlyInCombat();
}

bool ULxCharacterDataTransactionComponent::ApplyEffectPackage(const FLxEffectPackage& Package)
{
	return ReceiveEffectPackage(Package);
}

void ULxCharacterDataTransactionComponent::ClearMonsterPoison()
{
	if (auto* Entries = ResolveEntryEffects()) Entries->ClearPoison();
}

void ULxCharacterDataTransactionComponent::DispatchResolvedEntries(const FLxEffectPackage& Package)
{
	if (auto* Entries = ResolveEntryEffects()) Entries->ApplyResolvedEffects(Package);
}

void ULxCharacterDataTransactionComponent::ReplacePersistentSource(const FLxEffectPackage& Package)
{
	if (auto* Data = ResolveDataManagement())
		Data->EffectCache->ReplaceSource(MakeEffectCacheHandle(Package.SourceContext), Package);
}

ALxBaseCharacter* ULxCharacterDataTransactionComponent::GetRecentPartyContact(bool bThreat) const
{
	const auto* Data = ResolveDataManagement();
	if (!Data || !GetWorld()) return nullptr;
	const auto& Memory = *Data->EffectProcess;
	const double When = bThreat ? Memory.LastPartyThreatSeconds : Memory.LastPartyHitSeconds;
	if (GetWorld()->GetTimeSeconds() - When > 8.00) return nullptr;
	return bThreat ? Memory.LastPartyThreat.Get() : Memory.LastPartyTarget.Get();
}

ULxManagedDamageCalculationFlow* ULxCharacterDataTransactionComponent::GetDamageCalculationFlow() const
{
	auto* Data = ResolveDataManagement();
	if (!Data) return nullptr;
	Data->EffectProcess->EnsureDamageCalculationFlow();
	return Data->EffectProcess->DamageCalculationFlow;
}
