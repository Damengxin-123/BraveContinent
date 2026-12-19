#include "LxSceneMonsterManager.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"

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
		SceneUpdateTimer = GetWorld()->GetSubsystem<ULxWorldScheduler>()->Add(this, FSimpleDelegate::CreateUObject(this, &ThisClass::UpdateScene),
			FMath::Max(0.05f, UpdateIntervalSeconds), ELxWork::Gameplay);
	}
}

void ALxSceneMonsterManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Queue->Cancel(SceneUpdateTimer);
	Super::EndPlay(EndPlayReason);
}

void ALxSceneMonsterManager::UpdateScene()
{
	TArray<const APawn*, TInlineAllocator<4>> Players;
	GetWorld()->GetSubsystem<ULxWorldScheduler>()->CollectPlayers(Players);
	UpdateManagedActors(Players);
}
