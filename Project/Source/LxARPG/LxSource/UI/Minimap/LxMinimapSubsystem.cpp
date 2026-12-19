#include "LxMinimapSubsystem.h"

#include "LxMinimapMapData.h"
#include "LxMinimapMarkerComponent.h"
#include "LxWorldMapWidget.h"
#include "Engine/World.h"

void ULxMinimapSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (InWorld.GetNetMode() == NM_DedicatedServer) return;
    const FString LevelPath = UWorld::RemovePIEPrefix(InWorld.GetOutermost()->GetName());
    if (const FSoftObjectPath* Path = LevelMaps.Find(LevelPath))
        LevelMapData = Cast<ULxMinimapMapData>(Path->TryLoad());
}

UClass* ULxMinimapSubsystem::LoadWorldMapWidgetClass() const
{
    UClass* Class = WorldMapWidgetClass.LoadSynchronous();
    return Class ? Class : ULxWorldMapWidget::StaticClass();
}

bool ULxMinimapSubsystem::SetMarker(const FLxMinimapMarker& Marker)
{
    if (Marker.MarkerId.IsNone() || Marker.LocationMeters.ContainsNaN()) return false;
    RuntimeMarkers.Add(Marker.MarkerId, Marker);
    return true;
}

bool ULxMinimapSubsystem::RemoveMarker(FName MarkerId)
{
    return RuntimeMarkers.Remove(MarkerId) > 0;
}

TArray<FLxMinimapMarker> ULxMinimapSubsystem::GetMarkers() const
{
    TArray<FLxMinimapMarker> Result;
    RuntimeMarkers.GenerateValueArray(Result);
    for (const TWeakObjectPtr<ULxMinimapMarkerComponent>& Component : MarkerComponents)
    {
        if (Component.IsValid() && Component->IsActive()) Result.Add(Component->GetMarker());
    }
    Result.StableSort([](const FLxMinimapMarker& A, const FLxMinimapMarker& B)
    {
        return A.MarkerId.LexicalLess(B.MarkerId);
    });
    return Result;
}

void ULxMinimapSubsystem::RegisterMarkerComponent(ULxMinimapMarkerComponent* Component)
{
    if (IsValid(Component)) MarkerComponents.Add(Component);
}

void ULxMinimapSubsystem::UnregisterMarkerComponent(ULxMinimapMarkerComponent* Component)
{
    MarkerComponents.Remove(Component);
}

void ULxMinimapSubsystem::SetFieldTitle(FName SpawnId, const FVector& CenterMeters, const FText& Title)
{
    if (SpawnId.IsNone()) return;
    if (Title.IsEmpty()) FieldTitles.Remove(SpawnId);
    else FieldTitles.Add(SpawnId, TPair<FVector, FText>(CenterMeters, Title));
}

FText ULxMinimapSubsystem::FindFieldTitle(const FVector& ObserverMeters) const
{
    // 接近怪群前可先查看推荐等级，不把相邻的城内或海面标为狩猎区。
    double NearestSquared = FMath::Square(27.00);
    const FText* Title = nullptr;
    for (const auto& Field : FieldTitles)
    {
        const double Distance = FVector::DistSquared(ObserverMeters, Field.Value.Key);
        if (Distance < NearestSquared)
        {
            NearestSquared = Distance;
            Title = &Field.Value.Value;
        }
    }
    return Title ? *Title : FText::GetEmpty();
}

void ULxMinimapSubsystem::Deinitialize()
{
    FieldTitles.Reset();
    MarkerComponents.Reset();
    RuntimeMarkers.Reset();
    MapData = nullptr;
    LevelMapData = nullptr;
    Super::Deinitialize();
}
