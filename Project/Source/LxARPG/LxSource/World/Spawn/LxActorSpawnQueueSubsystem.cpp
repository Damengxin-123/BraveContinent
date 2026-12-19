#include "LxActorSpawnQueueSubsystem.h"

#include "Engine/World.h"

bool ULxActorSpawnQueueSubsystem::Enqueue(TUniqueFunction<void(UWorld&)> Request)
{
	check(IsInGameThread());
	return IsInitialized() && Request && PendingRequests.Enqueue(MoveTemp(Request));
}

void ULxActorSpawnQueueSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TUniqueFunction<void(UWorld&)> Request;
	if (PendingRequests.Dequeue(Request)) Request(*GetWorld());
}

bool ULxActorSpawnQueueSubsystem::IsTickable() const
{
	return IsInitialized() && !PendingRequests.IsEmpty();
}

TStatId ULxActorSpawnQueueSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULxActorSpawnQueueSubsystem, STATGROUP_Tickables);
}

void ULxActorSpawnQueueSubsystem::Deinitialize()
{
	Super::Deinitialize();
	PendingRequests.Empty();
}

bool ULxActorSpawnQueueSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE
		|| WorldType == EWorldType::GamePreview || WorldType == EWorldType::GameRPC;
}
