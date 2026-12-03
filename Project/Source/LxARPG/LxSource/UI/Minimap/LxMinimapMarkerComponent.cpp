#include "LxMinimapMarkerComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LxMinimapSubsystem.h"

ULxMinimapMarkerComponent::ULxMinimapMarkerComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    bAutoActivate = true;
}

void ULxMinimapMarkerComponent::BeginPlay()
{
    Super::BeginPlay();
    if (ULxMinimapSubsystem* Subsystem = GetWorld()->GetSubsystem<ULxMinimapSubsystem>()) Subsystem->RegisterMarkerComponent(this);
}

void ULxMinimapMarkerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (ULxMinimapSubsystem* Subsystem = GetWorld()->GetSubsystem<ULxMinimapSubsystem>()) Subsystem->UnregisterMarkerComponent(this);
    Super::EndPlay(EndPlayReason);
}

FLxMinimapMarker ULxMinimapMarkerComponent::GetMarker() const
{
    FLxMinimapMarker Result = Marker;
    if (Result.MarkerId.IsNone()) Result.MarkerId = FName(*GetPathName());
    if (const AActor* Owner = GetOwner()) Result.LocationMeters = Owner->GetActorLocation() / 100.0;
    return Result;
}
