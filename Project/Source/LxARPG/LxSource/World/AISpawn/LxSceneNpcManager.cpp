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

void ALxSceneNpcManager::RegisterNpc(ALxBaseCharacter& Character)
{
	if (Character.SceneNpcManager.IsValid() && Character.SceneNpcManager.Get() != this) return;
	Character.SceneNpcManager = this;
	LastActiveTimeByNpc.FindOrAdd(&Character, GetWorld()->GetTimeSeconds());
	// 控制器可能在休眠期间重新接管同一个角色。
	if (Character.bSceneNpcDormant)
		ApplyNpcDormancy(Character, true);
}

void ALxSceneNpcManager::ApplyNpcDormancy(ALxBaseCharacter& Character, bool bDormant)
{
	auto* Controller = Cast<ALxAIController>(Character.GetController());
	// 先撤销行为持有的移动，再关运动更新。唤醒时先恢复导航调用器。
	if (bDormant && Controller) Controller->SetNpcDistancePaused(true);
	Character.SetSceneNpcDormant(bDormant);
	if (!bDormant && Controller) Controller->SetNpcDistancePaused(false);
}

void ALxSceneNpcManager::UpdateManagedActors(TConstArrayView<const APawn*> Players)
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const double WakeDistanceSquared = FMath::Square(WakeDistanceMeters * CentimetersPerMeter);
	const double SleepDistanceSquared = FMath::Square(FMath::Max(SleepDistanceMeters, WakeDistanceMeters) * CentimetersPerMeter);
	int32 RemainingSleeps = MaxNpcSleepsPerUpdate;

	// 仅显式放置的管理器还负责旧版的无行为树居民。
	if (!bRegisteredOnly)
	{
		for (TActorIterator<ALxBaseCharacter> It(World); It; ++It)
		{
			if (!It->SceneNpcManager.IsValid() && IsPlacedNpc(**It)) RegisterNpc(**It);
		}
	}

	for (auto It = LastActiveTimeByNpc.CreateIterator(); It; ++It)
	{
		ALxBaseCharacter* Character = It.Key().Get();
		if (!Character)
		{
			It.RemoveCurrent();
			continue;
		}
		auto* Npc = Cast<ALxAICharacter>(Character);
		const bool bResident = Npc && Npc->UsesNpcBehaviorTree() && !Npc->UsesMonsterDeath() &&
			!Npc->IsSummonedCompanion() && !Npc->GetPartyLeader() && !Npc->IsPlayerControlled();
		if (!bResident && (bRegisteredOnly || !IsPlacedNpc(*Character)))
		{
			ApplyNpcDormancy(*Character, false);
			Character->SceneNpcManager.Reset();
			It.RemoveCurrent();
			continue;
		}

		const FVector Location = Character->GetActorLocation();
		const bool bDormant = Character->bSceneNpcDormant;
		const double DistanceSquared = bDormant ? WakeDistanceSquared : SleepDistanceSquared;
		const auto* Controller = Cast<ALxAIController>(Character->GetController());
		const auto* Interaction = Character->FindComponentByClass<ULxInteractableComponent>();
		const bool bKeepActive = Character->GetCurrentState() == ELxCharacterState::Dead ||
			(Interaction && Interaction->GetNpcConversationTarget()) ||
			(Controller && (Controller->IsDriveBehaviorPaused() ||
				Controller->GetCurrentAnalysisDecision().Entry != ELxAIBehaviorEntry::Calm)) ||
			Players.ContainsByPredicate([&](const APawn* Player)
			{
				return FVector::DistSquared(Player->GetActorLocation(), Location) <= DistanceSquared;
			});
		if (bKeepActive)
		{
			It.Value() = Now;
			if (bDormant) ApplyNpcDormancy(*Character, false);
		}
		else if (!bDormant && RemainingSleeps > 0 && Now - It.Value() >= SleepGraceSeconds)
		{
			ApplyNpcDormancy(*Character, true);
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
