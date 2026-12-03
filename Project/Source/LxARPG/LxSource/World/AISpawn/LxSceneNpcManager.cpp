#include "LxSceneNpcManager.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxDefenseTowerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxTrainingDummyCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"

namespace
{
	/** 每次更新暂停的最大数量，分摊批量停用感知的开销。 */
	constexpr int32 MaxNpcSleepsPerUpdate = 8;
}

bool ALxSceneNpcManager::IsPlacedNpc(const ALxBaseCharacter& Character)
{
	if (!Character.IsNetStartupActor() || !Character.HasActorBegunPlay() || Character.IsPlayerControlled() ||
		Character.IsA<ALxPlayerCharacter>() || Character.IsA<ALxTrainingDummyCharacter>() || Character.IsA<ALxDefenseTowerCharacter>())
		return false;

	const ALxAICharacter* AICharacter = Cast<ALxAICharacter>(&Character);
	if (AICharacter && (AICharacter->GetPartyLeader() || AICharacter->UsesMonsterDeath())) return false;

	static const FGameplayTag NpcTag = FGameplayTag::RequestGameplayTag(TEXT("角色.非战斗NPC"), false);
	return Character.GetCharacterIDTag().MatchesTag(NpcTag) || Character.GetNpcNameplate() ||
		Character.FindComponentByClass<ULxInteractableComponent>() ||
		(AICharacter && (AICharacter->UsesNpcBehaviorTree() || AICharacter->GetAIBehaviorTreeAsset()));
}

void ALxSceneNpcManager::ApplyNpcDormancy(ALxBaseCharacter& Character, bool bDormant)
{
	if (Character.bSceneNpcDormant == bDormant) return;
	Character.SetSceneNpcDormant(bDormant);
	if (ALxAIController* Controller = Cast<ALxAIController>(Character.GetController()))
		Controller->SetSceneBehaviorPaused(bDormant);
}

void ALxSceneNpcManager::UpdateManagedActors(TConstArrayView<const APawn*> Players)
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const double WakeDistanceSquared = FMath::Square(WakeDistanceMeters * CentimetersPerMeter);
	const double SleepDistanceSquared = FMath::Square(FMath::Max(SleepDistanceMeters, WakeDistanceMeters) * CentimetersPerMeter);
	int32 RemainingSleeps = MaxNpcSleepsPerUpdate;

	for (auto It = LastActiveTimeByNpc.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	for (TActorIterator<ALxBaseCharacter> It(World); It; ++It)
	{
		ALxBaseCharacter& Character = **It;
		if (Character.SceneNpcManager.IsValid() && Character.SceneNpcManager.Get() != this) continue;
		if (!IsPlacedNpc(Character))
		{
			if (LastActiveTimeByNpc.Remove(&Character) > 0)
			{
				ApplyNpcDormancy(Character, false);
				Character.SceneNpcManager.Reset();
			}
			continue;
		}

		Character.SceneNpcManager = this;
		double& LastActiveTime = LastActiveTimeByNpc.FindOrAdd(&Character, Now);
		const FVector Location = Character.GetActorLocation();
		const bool bDormant = Character.bSceneNpcDormant;
		const double DistanceSquared = bDormant ? WakeDistanceSquared : SleepDistanceSquared;
		const ALxAIController* Controller = Cast<ALxAIController>(Character.GetController());
		const bool bKeepActive = Character.GetCurrentState() == ELxCharacterState::Dead ||
			(Controller && Controller->GetCurrentAnalysisDecision().Entry != ELxAIBehaviorEntry::Calm) ||
			Players.ContainsByPredicate([&](const APawn* Player)
			{
				return FVector::DistSquared(Player->GetActorLocation(), Location) <= DistanceSquared;
			});
		if (bKeepActive) LastActiveTime = Now;
		if (bDormant && bKeepActive) ApplyNpcDormancy(Character, false);
		if (!bDormant && !bKeepActive && RemainingSleeps > 0 && Now - LastActiveTime >= SleepGraceSeconds)
		{
			ApplyNpcDormancy(Character, true);
			--RemainingSleeps;
		}
	}
}

void ALxSceneNpcManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		for (const auto& Entry : LastActiveTimeByNpc)
		{
			if (ALxBaseCharacter* Character = Entry.Key.Get())
			{
				ApplyNpcDormancy(*Character, false);
				Character->SceneNpcManager.Reset();
			}
		}
	}
	LastActiveTimeByNpc.Reset();
	Super::EndPlay(EndPlayReason);
}
