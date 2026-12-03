#include "LxWorldInfoManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"

ULxWorldInfoManager::ULxWorldInfoManager() : FTickableGameObject(ETickableTickType::Never) {}

void ULxWorldInfoManager::Initialize(ULxSaveManager* InSaveManager)
{
	Deinitialize();
	SaveManager = InSaveManager;
	WorldTime = FLxWorldTimeSaveData();
	bTimePaused = false;
	if (InSaveManager)
	{
		InSaveManager->OnSaveDataReady.AddUObject(this, &ThisClass::RestoreTime);
		InSaveManager->OnCollectWorldInfo.AddUObject(this, &ThisClass::CaptureTime);
		RestoreTime();
		SetTickableTickType(ETickableTickType::Conditional);
	}
}

void ULxWorldInfoManager::Deinitialize()
{
	SetTickableTickType(ETickableTickType::Never);
	if (ULxSaveManager* Manager = SaveManager.Get())
	{
		Manager->OnSaveDataReady.RemoveAll(this);
		Manager->OnCollectWorldInfo.RemoveAll(this);
	}
	SaveManager.Reset();
	NetworkTimeWorld.Reset();
	NetworkTime = FLxWorldTimeSyncState();
	RestTimeSources.Reset();
}

void ULxWorldInfoManager::BeginDestroy()
{
	Deinitialize();
	Super::BeginDestroy();
}

UWorld* ULxWorldInfoManager::GetWorld() const
{
	const UGameInstance* Instance = GetTypedOuter<UGameInstance>();
	return Instance ? Instance->GetWorld() : nullptr;
}

bool ULxWorldInfoManager::CanModifyTime() const
{
	const ULxSaveManager* Manager = SaveManager.Get();
	return (!GetWorld() || GetWorld()->GetNetMode() != NM_Client)
		&& Manager && Manager->IsSaveLoaded() && !Manager->IsReadOnly() && !Manager->HasRestoreFailures();
}

bool ULxWorldInfoManager::IsTickable() const
{
	const UWorld* World = GetWorld();
	if (IsTemplate() || !World || !World->IsGameWorld() || !World->HasBegunPlay() || World->bIsTearingDown || World->IsPaused()) return false;
	if (World->GetNetMode() == NM_Client) return NetworkTimeWorld.Get() == World;
	return CanModifyTime() && !bTimePaused && GetEffectiveTimeScale() > 0.00;
}

UWorld* ULxWorldInfoManager::GetTickableGameObjectWorld() const { return GetWorld(); }
TStatId ULxWorldInfoManager::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULxWorldInfoManager, STATGROUP_Tickables);
}

void ULxWorldInfoManager::Tick(float DeltaTime)
{
	if (GetWorld() && GetWorld()->GetNetMode() == NM_Client)
	{
		if (IsTickable()) UpdateNetworkTime();
		return;
	}
	if (IsTickable() && FMath::IsFinite(DeltaTime) && DeltaTime > 0.0f)
		SetTotalGameSeconds(WorldTime.TotalGameSeconds + static_cast<double>(DeltaTime) * GetEffectiveTimeScale());
}

bool ULxWorldInfoManager::SetRestTimeAcceleration(UObject* Source, bool bAccelerated)
{
	if (!Source) return false;
	if (!bAccelerated)
	{
		RestTimeSources.Remove(Source);
		return true;
	}
	if (!CanModifyTime() || Source->GetWorld() != GetWorld()) return false;
	for (auto It = RestTimeSources.CreateIterator(); It; ++It)
		if (!It->IsValid() || It->Get()->GetWorld() != GetWorld()) It.RemoveCurrent();
	RestTimeSources.Add(Source);
	return true;
}

double ULxWorldInfoManager::GetEffectiveTimeScale() const
{
	double Scale = WorldTime.TimeScale * GetTestTimeSpeedMultiplier();
	for (const auto& Source : RestTimeSources)
		if (Source.IsValid() && Source->GetWorld() == GetWorld()) return Scale * 5.00;
	return Scale;
}

void ULxWorldInfoManager::SetTimePaused(bool bPaused)
{
	if (!GetWorld() || GetWorld()->GetNetMode() != NM_Client) bTimePaused = bPaused;
}

FLxWorldTimeSyncState ULxWorldInfoManager::CaptureNetworkTime() const
{
	FLxWorldTimeSyncState State;
	const UWorld* World = GetWorld();
	const auto* GameState = World ? World->GetGameState() : nullptr;
	if (!World || !GameState || World->GetNetMode() == NM_Client) return State;
	State.WorldTime = WorldTime;
	State.WorldTime.TotalGameSeconds = FMath::RoundToDouble(WorldTime.TotalGameSeconds * 100.00) / 100.00;
	State.WorldTime.TimeScale = FMath::RoundToDouble(WorldTime.TimeScale * 100.00) / 100.00;
	State.ServerWorldSeconds = FMath::RoundToDouble(GameState->GetServerWorldTimeSeconds() * 100.00) / 100.00;
	State.EffectiveTimeScale = IsTickable()
		? FMath::RoundToDouble(GetEffectiveTimeScale() * 100.00) / 100.00 : 0.00;
	State.bPaused = bTimePaused;
	return State;
}

void ULxWorldInfoManager::ApplyNetworkTime(const FLxWorldTimeSyncState& State)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Client || !State.WorldTime.IsValid()
		|| !FMath::IsFinite(State.ServerWorldSeconds) || State.ServerWorldSeconds < 0.00
		|| !FMath::IsFinite(State.EffectiveTimeScale) || State.EffectiveTimeScale < 0.00) return;
	NetworkTime = State;
	NetworkTimeWorld = World;
	WorldTime = State.WorldTime;
	bTimePaused = State.bPaused;
	UpdateNetworkTime();
}

void ULxWorldInfoManager::UpdateNetworkTime()
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Client || NetworkTimeWorld.Get() != World) return;
	const auto* GameState = World->GetGameState();
	const double Elapsed = GameState ? FMath::Max(0.00, GameState->GetServerWorldTimeSeconds() - NetworkTime.ServerWorldSeconds) : 0.00;
	WorldTime.TotalGameSeconds = FMath::RoundToDouble((NetworkTime.WorldTime.TotalGameSeconds + Elapsed * NetworkTime.EffectiveTimeScale) * 100.00) / 100.00;
	OnTimeChanged.Broadcast(WorldTime.TotalGameSeconds);
}

double ULxWorldInfoManager::GetTimeOfDayHours() const
{
	return FMath::Fmod(WorldTime.TotalGameSeconds, 86400.0) / 3600.0;
}

int64 ULxWorldInfoManager::GetDayNumber() const
{
	// 极端输入也保持整数转换有界，普通游戏存档不会达到该上限。
	return static_cast<int64>(FMath::Min(FMath::FloorToDouble(WorldTime.TotalGameSeconds / 86400.0), 1.0e15)) + 1;
}

bool ULxWorldInfoManager::SetTotalGameSeconds(double InSeconds)
{
	if (!CanModifyTime() || !FMath::IsFinite(InSeconds) || InSeconds < 0.0) return false;
	if (WorldTime.TotalGameSeconds != InSeconds)
	{
		WorldTime.TotalGameSeconds = InSeconds;
		OnTimeChanged.Broadcast(InSeconds);
	}
	return true;
}

bool ULxWorldInfoManager::SetTimeOfDayHours(double InHours)
{
	if (!FMath::IsFinite(InHours) || InHours < 0.0 || InHours >= 24.0) return false;
	return SetTotalGameSeconds(WorldTime.TotalGameSeconds - FMath::Fmod(WorldTime.TotalGameSeconds, 86400.0) + InHours * 3600.0);
}

bool ULxWorldInfoManager::SetTimeScale(double InScale)
{
	if (!CanModifyTime() || !FMath::IsFinite(InScale) || InScale < 0.0) return false;
	WorldTime.TimeScale = InScale;
	return true;
}

void ULxWorldInfoManager::SetTestTimeSpeedMultiplier(UObject* Source, double InMultiplier)
{
	if (!IsValid(Source) || Source->GetWorld() != GetWorld()) return;
	TestTimeSpeedSource = Source;
	TestTimeSpeedMultiplier = FMath::IsFinite(InMultiplier) ? FMath::Max(0.0, InMultiplier) : 1.0;
}

void ULxWorldInfoManager::ClearTestTimeSpeedMultiplier(const UObject* Source)
{
	if (TestTimeSpeedSource.Get() != Source) return;
	TestTimeSpeedSource.Reset();
	TestTimeSpeedMultiplier = 1.0;
}

double ULxWorldInfoManager::GetTestTimeSpeedMultiplier() const
{
	const UObject* Source = TestTimeSpeedSource.Get();
	return Source && Source->GetWorld() == GetWorld() ? TestTimeSpeedMultiplier : 1.0;
}

void ULxWorldInfoManager::RestoreTime()
{
	// 客户端本地的地图存档不能覆盖已连接主机的时钟。
	if (GetWorld() && GetWorld()->GetNetMode() == NM_Client) return;
	const ULxSaveManager* Manager = SaveManager.Get();
	const ULxGameSaveData* Data = Manager && Manager->IsSaveLoaded() ? Manager->GetSaveData() : nullptr;
	if (!Data) return;
	WorldTime = Data->WorldTime.IsValid() ? Data->WorldTime : FLxWorldTimeSaveData();
	bTimePaused = false;
	OnTimeChanged.Broadcast(WorldTime.TotalGameSeconds);
}

void ULxWorldInfoManager::CaptureTime()
{
	if (CanModifyTime()) SaveManager->CacheWorldTime(WorldTime);
}
