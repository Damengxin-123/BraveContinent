#include "LxCharacterFlightTypes.h"

bool FLxCharacterFlightConfig::IsValid() const
{
	return FMath::IsFinite(Speed) && Speed >= 0.01f && Speed <= 10000.00f
		&& FMath::IsFinite(Acceleration) && Acceleration >= 0.01f && Acceleration <= 10000.00f
		&& FMath::IsFinite(Braking) && Braking >= 0.01f && Braking <= 10000.00f;
}

FLxCharacterFlightConfig FLxCharacterFlightConfig::Normalized() const
{
	FLxCharacterFlightConfig Result = *this;
	Result.Speed = FMath::RoundToFloat(Speed * 100.00f) / 100.00f;
	Result.Acceleration = FMath::RoundToFloat(Acceleration * 100.00f) / 100.00f;
	Result.Braking = FMath::RoundToFloat(Braking * 100.00f) / 100.00f;
	return Result;
}
