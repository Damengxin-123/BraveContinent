#include "LxWaterSurfaceProvider.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "Components/PrimitiveComponent.h"

bool LxWaterSurface::Supports(const AActor* Actor)
{
    return IsValid(Actor) && (Actor->Implements<ULxWaterSurfaceProvider>() || Actor->IsA<AWaterBody>());
}

bool LxWaterSurface::Sample(AActor* Actor, const FVector& PositionMeters, FLxOceanSurfaceSample& OutSample)
{
    if (!IsValid(Actor)) return false;
    if (Actor->Implements<ULxWaterSurfaceProvider>())
        return ILxWaterSurfaceProvider::Execute_SampleSurfaceMeters(Actor, PositionMeters, OutSample);

    const AWaterBody* Body = Cast<AWaterBody>(Actor);
    const UWaterBodyComponent* Water = Body ? Body->GetWaterBodyComponent() : nullptr;
    if (!Water) return false;
    const FVector Position = PositionMeters * 100.00;
    for (const UPrimitiveComponent* Collision : Water->GetCollisionComponents())
    {
        if (!Collision || !Collision->Bounds.GetBox().IsInsideOrOnXY(Position)) continue;
        // 在碰撞体的垂直范围内检查实际轮廓，排除海岛孔洞和弯曲河段之外的位置。
        FVector Closest;
        const FBox Bounds = Collision->Bounds.GetBox();
        const FVector Probe(Position.X, Position.Y, FMath::Clamp(Position.Z, Bounds.Min.Z, Bounds.Max.Z));
        const float Distance = Collision->GetClosestPointOnCollision(Probe, Closest);
        if (Distance < 0.00f || (Distance > 0.00f && FVector::DistSquared2D(Probe, Closest) > 1.00)) continue;
        const auto Flags = EWaterBodyQueryFlags::ComputeLocation | EWaterBodyQueryFlags::ComputeNormal
            | EWaterBodyQueryFlags::ComputeVelocity | EWaterBodyQueryFlags::IncludeWaves;
        const auto Result = Water->TryQueryWaterInfoClosestToWorldLocation(Position, Flags);
        if (!Result.HasValue() || Result.GetValue().IsInExclusionVolume()) return false;
        OutSample.HeightMeters = Result.GetValue().GetWaterSurfaceLocation().Z / 100.00;
        OutSample.Normal = Result.GetValue().GetWaterSurfaceNormal();
        OutSample.VerticalSpeedMeters = Result.GetValue().GetVelocity().Z / 100.00;
        return true;
    }
    return false;
}
