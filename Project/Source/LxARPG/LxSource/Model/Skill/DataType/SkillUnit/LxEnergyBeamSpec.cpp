#include "LxEnergyBeamSpec.h"

bool FLxEnergyBeamSpec::IsValid() const
{
    /** 防止非法颜色被送入动态材质。 */
    const auto IsFiniteColor = [](const FLinearColor& C)
    {
        return FMath::IsFinite(C.R) && FMath::IsFinite(C.G) && FMath::IsFinite(C.B) && FMath::IsFinite(C.A);
    };
    if (Direction.ContainsNaN() || Direction.IsNearlyZero() || !IsFiniteColor(Color) ||
        !FMath::IsFinite(LengthMeters) || LengthMeters <= 0 || !FMath::IsFinite(CloudHeightMeters) ||
        !FMath::IsFinite(RadiusMeters) || RadiusMeters <= 0 || !FMath::IsFinite(TravelSeconds) || TravelSeconds < 0 ||
        !FMath::IsFinite(HoldSeconds) || HoldSeconds <= 0 || !FMath::IsFinite(HitIntervalSeconds) ||
        HitIntervalSeconds < 0 || (HitIntervalSeconds > 0 && HitIntervalSeconds < 0.01f) ||
        (bUseCloudHeight && FMath::IsNearlyZero(Direction.GetSafeNormal().Z)) ||
        (bTrackTarget && (Anchor != ELxEnergyBeamAnchor::Caster || bAnchorAtEnd || bUseCloudHeight))) return false;
    for (const FLxEnergyBeamLayer& Layer : Layers)
        if (!FMath::IsFinite(Layer.Position) || Layer.Position < 0 || Layer.Position > 1 ||
            !FMath::IsFinite(Layer.RadiusMeters) || Layer.RadiusMeters <= 0 || !FMath::IsFinite(Layer.AngleDegrees) ||
            !FMath::IsFinite(Layer.DegreesPerSecond) || !IsFiniteColor(Layer.Color)) return false;
    return true;
}
