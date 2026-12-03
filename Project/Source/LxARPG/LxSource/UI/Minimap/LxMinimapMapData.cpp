#include "LxMinimapMapData.h"

FVector2D ULxMinimapMapData::WorldToMapUV(FVector2D WorldLocationMeters) const
{
    const FVector2D Delta = WorldLocationMeters - WorldCenterMeters;
    const double Angle = FMath::DegreesToRadians(NorthYawDegrees);
    const FVector2D North(FMath::Cos(Angle), FMath::Sin(Angle));
    const FVector2D East(-North.Y, North.X);
    return FVector2D(0.5 + FVector2D::DotProduct(Delta, East) / FMath::Max(0.01, WorldSizeMeters.X),
        0.5 - FVector2D::DotProduct(Delta, North) / FMath::Max(0.01, WorldSizeMeters.Y));
}
