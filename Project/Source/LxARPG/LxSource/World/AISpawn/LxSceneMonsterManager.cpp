#include "LxSceneMonsterManager.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "TimerManager.h"

ALxSceneMonsterManager::ALxSceneMonsterManager()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("场景根")));
}

void ALxSceneMonsterManager::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() != NM_Client)
	{
		GetWorldTimerManager().SetTimer(SceneUpdateTimer, this, &ThisClass::UpdateScene,
			FMath::Max(0.05f, UpdateIntervalSeconds), FTimerManagerTimerParameters{.bLoop = true, .bMaxOncePerFrame = true});
	}
}

void ALxSceneMonsterManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SceneUpdateTimer);
	Super::EndPlay(EndPlayReason);
}

void ALxSceneMonsterManager::UpdateScene()
{
	TArray<const APawn*, TInlineAllocator<4>> Players;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (IsValid(Pawn) && !Pawn->IsA<ASpectatorPawn>()) Players.Add(Pawn);
	}
	UpdateManagedActors(Players);
}
