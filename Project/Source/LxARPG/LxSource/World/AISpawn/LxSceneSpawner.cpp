#include "LxSceneSpawner.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "LxAISpawnPointActor.h"
#include "LxARPG/LxSource/World/Spawn/LxActorSpawnQueueSubsystem.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxChestInteractionActor.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 从 Actor 标签中读取刷怪岛屿；无岛屿标签的旧点位仍由原管理器处理。 */
	FName GetSpawnIsland(const AActor& Actor)
	{
		const FName* Island = Actor.Tags.FindByPredicate([](const FName& Tag)
		{
			return Tag.ToString().StartsWith(TEXT("刷怪岛屿."));
		});
		return Island ? *Island : NAME_None;
	}
}

ALxSceneSpawner::ALxSceneSpawner()
{
	bReplicates = true;
	bAlwaysRelevant = true;
}

void ALxSceneSpawner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALxSceneSpawner, bCityActive);
}

void ALxSceneSpawner::BeginPlay()
{
	Super::BeginPlay();
	for (AActor* Actor : CityAmbientActors)
	{
		if (IsValid(Actor) && Actor != this)
			CityAmbientStates.Add({Actor, Actor->IsHidden(), Actor->IsActorTickEnabled()});
	}
	ApplyCityActivity();
	if (GetNetMode() != NM_Client) SpawnedCityNpcs.SetNum(CityNpcPlacements.Num());
}

void ALxSceneSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		for (const FCityAmbientState& State : CityAmbientStates)
		{
			if (AActor* Actor = State.Actor.Get())
			{
				Actor->SetActorHiddenInGame(State.bWasHidden);
				Actor->SetActorTickEnabled(State.bWasTicking);
			}
		}
		for (const TWeakObjectPtr<APawn>& Entry : SpawnedCityNpcs)
		{
			if (APawn* Npc = Entry.Get())
			{
				if (AController* Controller = Npc->GetController()) Controller->Destroy();
				Npc->Destroy();
			}
		}
		for (const auto& Entry : LastClearTimeByMarker)
		{
			if (ALxAISpawnPointActor* Marker = Entry.Key.Get())
			{
				Marker->UpdateSceneSpawnPermission(false);
				for (ALxAICharacter* Monster : Marker->GetLivingMonsters())
				{
					if (ALxAIController* Controller = Cast<ALxAIController>(Monster->GetController()))
						Controller->SetSceneBehaviorPaused(false);
				}
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

bool ALxSceneSpawner::HasClearSight(const APawn& Player, const FVector& Target) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SceneSpawnerOcclusion), true, &Player);
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	return !GetWorld()->LineTraceTestByChannel(Player.GetPawnViewLocation(), Target, ECC_Visibility, Query, Response);
}

bool ALxSceneSpawner::IsInsideCity(const FVector& Location) const
{
	for (const ATriggerBox* Volume : CityVolumes)
	{
		const UBoxComponent* Box = IsValid(Volume) ? Cast<UBoxComponent>(Volume->GetCollisionComponent()) : nullptr;
		if (!Box) continue;
		const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Location);
		const FVector Extent = Box->GetUnscaledBoxExtent();
		if (FBox(-Extent, Extent).IsInsideOrOn(Local)) return true;
	}
	return false;
}

void ALxSceneSpawner::UpdateCity(bool bPlayerInside)
{
	if (bCityActive != bPlayerInside)
	{
		bCityActive = bPlayerInside;
		ApplyCityActivity();
		ForceNetUpdate();
	}
	if (!bCityActive || bCityNpcQueued) return;
	auto* Queue = GetWorld()->GetSubsystem<ULxActorSpawnQueueSubsystem>();
	if (!Queue) return;

	const int32 Count = CityNpcPlacements.Num();
	for (int32 Checked = 0; Checked < Count; ++Checked)
	{
		const int32 Index = NextCityNpcIndex;
		NextCityNpcIndex = (Index + 1) % Count;
		const FLxCityNpcPlacement& Placement = CityNpcPlacements[Index];
		if (SpawnedCityNpcs[Index].IsValid() || !Placement.NpcClass || Placement.NpcClass->HasAnyClassFlags(CLASS_Abstract))
			continue;

		bCityNpcQueued = Queue->Enqueue([Weak = TWeakObjectPtr<ALxSceneSpawner>(this), Index](UWorld&)
		{
			if (auto* Spawner = Weak.Get())
			{
				Spawner->bCityNpcQueued = false;
				Spawner->SpawnCityNpc(Index);
			}
		});
		break;
	}
}

void ALxSceneSpawner::SpawnCityNpc(int32 Index)
{
	if (!bCityActive || !HasActorBegunPlay() || IsActorBeingDestroyed()
		|| !CityNpcPlacements.IsValidIndex(Index) || !SpawnedCityNpcs.IsValidIndex(Index) || SpawnedCityNpcs[Index].IsValid())
		return;
	const FLxCityNpcPlacement& Placement = CityNpcPlacements[Index];
	if (!Placement.NpcClass || Placement.NpcClass->HasAnyClassFlags(CLASS_Abstract)) return;

	FVector SpawnLocation = Placement.GroundPositionMeters * CentimetersPerMeter;
	if (const ACharacter* Character = Placement.NpcClass->GetDefaultObject<ACharacter>())
		SpawnLocation.Z += Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.00;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	SpawnedCityNpcs[Index] = GetWorld()->SpawnActor<ACharacter>(
		Placement.NpcClass, SpawnLocation, FRotator(0.00, Placement.FacingDegrees, 0.00), Params);
}

void ALxSceneSpawner::ApplyCityActivity()
{
	for (const FCityAmbientState& State : CityAmbientStates)
	{
		if (AActor* Actor = State.Actor.Get())
		{
			Actor->SetActorHiddenInGame(State.bWasHidden || !bCityActive);
			Actor->SetActorTickEnabled(State.bWasTicking && bCityActive);
		}
	}
	for (const TWeakObjectPtr<APawn>& Entry : SpawnedCityNpcs)
	{
		if (APawn* Npc = Entry.Get())
		{
			if (ALxAIController* Controller = Cast<ALxAIController>(Npc->GetController()))
				Controller->SetSceneBehaviorPaused(!bCityActive);
		}
	}
}

bool ALxSceneSpawner::GetFieldCamp(ALxAISpawnPointActor* Point, AActor*& Building, ALxChestInteractionActor*& Chest, TArray<ALxAICharacter*>& Guards) const
{
	Building = nullptr;
	Chest = nullptr;
	Guards.Reset();
	if (!IsValid(Point) || Point->GetWorld() != GetWorld() || !Point->bManagedBySceneSpawner ||
		GetSpawnIsland(*Point) != GetSpawnIsland(*this)) return false;
	Building = Point->GetAttachParentActor();
	Chest = Point->BossChest;
	Guards = Point->GetLivingMonsters();
	return IsValid(Building) && IsValid(Chest);
}

void ALxSceneSpawner::UpdateManagedActors(TConstArrayView<const APawn*> Players)
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	const double ActivationDistanceSquared = FMath::Square(ActivationDistanceMeters * CentimetersPerMeter);
	const double NearbyProtectionSquared = FMath::Square(NearbyProtectionMeters * CentimetersPerMeter);
	UpdateCity(Players.ContainsByPredicate([this](const APawn* Player)
	{
		return IsInsideCity(Player->GetActorLocation());
	}));

	for (auto It = LastClearTimeByMarker.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	ALxAIController* ToPause = nullptr;
	ALxAIController* ToResume = nullptr;
	const FName SpawnIsland = GetSpawnIsland(*this);
	for (TActorIterator<ALxAISpawnPointActor> It(World); It; ++It)
	{
		ALxAISpawnPointActor* Marker = *It;
		if (!Marker->bManagedBySceneSpawner || !Marker->HasActorBegunPlay() || GetSpawnIsland(*Marker) != SpawnIsland) continue;
		// 目标稍高于放置点，避免地面本身阻挡射线末端。
		const FVector Target = Marker->GetWorldCenter() + FVector(0.00, 0.00, CentimetersPerMeter);
		const bool bClear = Players.ContainsByPredicate([&](const APawn* Player)
		{
			// 进入废墟或走近屋内宝箱也会唤醒守卫，墙体不会阻断整个营地。
			if (const AActor* Building = Marker->GetAttachParentActor(); Building && IsValid(Marker->BossChest))
			{
				const double Distance = FMath::Min(FVector::DistSquared(Player->GetActorLocation(), Building->GetActorLocation()),
					FVector::DistSquared(Player->GetActorLocation(), Marker->BossChest->GetActorLocation()));
				if (Distance <= NearbyProtectionSquared) return true;
			}
			return FVector::DistSquared(Player->GetActorLocation(), Target) <= ActivationDistanceSquared
				&& HasClearSight(*Player, Target);
		});
		double& LastClear = LastClearTimeByMarker.FindOrAdd(Marker, Now);
		if (bClear) LastClear = Now;
		const bool bGraceElapsed = Now - LastClear >= OcclusionGraceSeconds;
		Marker->UpdateSceneSpawnPermission(bClear);

		if (bDrawOcclusionDebug)
		{
			const FColor Color = bClear ? FColor::Green : bGraceElapsed ? FColor::Red : FColor::Yellow;
			DrawDebugSphere(World, Target, 45.00, 10, Color, false, UpdateIntervalSeconds + 0.05f);
		}
		if (!bClear && !bGraceElapsed) continue;
		for (ALxAICharacter* Monster : Marker->GetLivingMonsters())
		{
			ALxAIController* Controller = Cast<ALxAIController>(Monster->GetController());
			if (!Controller) continue;
			const bool bPaused = Controller->IsSceneBehaviorPaused();
			if ((bPaused && ToResume) || (!bPaused && (ToPause || bClear))) continue;
			const FVector Location = Monster->GetActorLocation();
			const bool bKeepActive = bClear || Players.ContainsByPredicate([&](const APawn* Player)
			{
				return FVector::DistSquared(Player->GetActorLocation(), Location) <= NearbyProtectionSquared
					&& HasClearSight(*Player, Location);
			});
			if (bPaused && bKeepActive) ToResume = Controller;
			if (!bPaused && !bKeepActive && !Controller->NeedsFastDecision())
				ToPause = Controller;
		}
	}
	// 每轮各调整至多一只，避免同时关闭或重新注册大量感知查询。
	if (IsValid(ToResume)) ToResume->SetSceneBehaviorPaused(false);
	if (IsValid(ToPause)) ToPause->SetSceneBehaviorPaused(true);
}
