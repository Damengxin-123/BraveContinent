#include "LxAISpawnQueueSubsystem.h"

#include "LxAISpawnPointActor.h"

void ULxAISpawnQueueSubsystem::Enqueue(ALxAISpawnPointActor& SpawnPoint)
{
	if (SpawnPoint.bSpawnQueued) return;
	SpawnPoint.bSpawnQueued = true;
	PendingSpawnPoints.Enqueue(TWeakObjectPtr<ALxAISpawnPointActor>(&SpawnPoint));
}

void ULxAISpawnQueueSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TWeakObjectPtr<ALxAISpawnPointActor> QueuedPoint;
	if (PendingSpawnPoints.Dequeue(QueuedPoint))
	{
		if (ALxAISpawnPointActor* SpawnPoint = QueuedPoint.Get())
		{
			SpawnPoint->bSpawnQueued = false;
			SpawnPoint->ProcessQueuedSpawn();
		}
	}
}

bool ULxAISpawnQueueSubsystem::IsTickable() const
{
	return !PendingSpawnPoints.IsEmpty();
}

TStatId ULxAISpawnQueueSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULxAISpawnQueueSubsystem, STATGROUP_Tickables);
}

bool ULxAISpawnQueueSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE
		|| WorldType == EWorldType::GamePreview || WorldType == EWorldType::GameRPC;
}
