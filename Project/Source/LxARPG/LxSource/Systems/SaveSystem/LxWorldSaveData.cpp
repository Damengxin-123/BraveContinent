#include "LxWorldSaveData.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace LxWorldSave
{
	/** 持久化数值统一保留小数点后两位。 */
	double RoundValue(double Value) { return FMath::RoundToDouble(Value * 100.00) / 100.00; }
}

APlayerController* LxWorldSave::GetHostController(const UWorld* World)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* Controller = It->Get(); Controller && Controller->IsLocalController()) return Controller;
	return nullptr;
}

bool LxWorldSave::IsHostController(const AController* Controller)
{
	return Controller && Controller == GetHostController(Controller->GetWorld());
}

bool FLxPlayerLogoutLocation::Capture(const FTransform& Transform, const FSoftObjectPath& InLevelPath)
{
	if (Transform.ContainsNaN() || InLevelPath.IsNull()) return false;
	const FVector Position = Transform.GetLocation() / 100.00;
	const FRotator Facing = Transform.Rotator().GetNormalized();
	LocationMeters = FVector(LxWorldSave::RoundValue(Position.X), LxWorldSave::RoundValue(Position.Y), LxWorldSave::RoundValue(Position.Z));
	Rotation = FRotator(LxWorldSave::RoundValue(Facing.Pitch), LxWorldSave::RoundValue(Facing.Yaw), LxWorldSave::RoundValue(Facing.Roll));
	LevelPath = InLevelPath; bHasLocation = true; return IsValid();
}

bool FLxPlayerLogoutLocation::IsValid() const
{
	return bHasLocation && !LevelPath.IsNull() && !LocationMeters.ContainsNaN() && !Rotation.ContainsNaN();
}

FTransform FLxPlayerLogoutLocation::ToEngineTransform() const
{
	return FTransform(Rotation, LocationMeters * 100.00);
}

bool FLxWorldSaveState::RecordPlayerLocation(const FGuid& CharacterIndex, bool bHost, const FLxPlayerLogoutLocation& Location)
{
	if (!Location.IsValid() || (!bHost && !CharacterIndex.IsValid())) return false;
	if (bHost) HostLocation = Location;
	else ClientLocations.Add(CharacterIndex, Location);
	return true;
}

const FLxPlayerLogoutLocation* FLxWorldSaveState::FindPlayerLocation(const FGuid& CharacterIndex, bool bHost) const
{
	if (!bHost) if (const FLxPlayerLogoutLocation* Own = ClientLocations.Find(CharacterIndex); Own && Own->IsValid()) return Own;
	return HostLocation.IsValid() ? &HostLocation : nullptr;
}
