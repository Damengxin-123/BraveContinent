#include "LxWorldInfoManager.h"
#include "Engine/GameInstance.h"
#if WITH_EDITOR
#include "Engine/GameViewportClient.h"
#endif
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"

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
	}
}

void ULxWorldInfoManager::Deinitialize()
{
	PublishedSeconds = -1.00;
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

bool ULxWorldInfoManager::CanPreviewUnsavedTime() const
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	const ULxSaveManager* Manager = SaveManager.Get();
	const UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	// 仅为编辑器的模拟视口推进内存时间，菜单的只读标记始终保留，正常游玩仍由存档控制。
	return World && World->WorldType == EWorldType::PIE && World->GetNetMode() == NM_Standalone
		&& Viewport && Viewport->IsSimulateInEditorViewport()
		&& TestTimeSpeedSource.IsValid() && TestTimeSpeedSource->GetWorld() == World
		&& Manager && !Manager->IsSaveLoaded() && !Manager->HasRestoreFailures();
#else
	return false;
#endif
}

bool ULxWorldInfoManager::IsTickable() const
{
	const UWorld* World = GetWorld();
	if (IsTemplate() || !World || !World->IsGameWorld() || !World->HasBegunPlay() || World->bIsTearingDown || World->IsPaused()) return false;
	if (World->GetNetMode() == NM_Client) return NetworkTimeWorld.Get() == World;
	if (World->GetNetMode() == NM_DedicatedServer && World->GetNumPlayerControllers() == 0) return false;
	return (CanModifyTime() || CanPreviewUnsavedTime()) && !bTimePaused && GetEffectiveTimeScale() > 0.00;
}

void ULxWorldInfoManager::PublishTime()
{
	const double Previous = PublishedSeconds;
	const double Now = WorldTime.TotalGameSeconds;
	PublishedSeconds = Now;
	// 保留太阳、界面及蓝图的高精度通知；允许监听方在事件内再次调时。
	OnTimeChanged.Broadcast(Now);
	if (PublishedSeconds != Now || FMath::FloorToDouble(Previous / 60.00) == FMath::FloorToDouble(Now / 60.00)) return;
	OnMinuteChanged.Broadcast(Now);
	if (PublishedSeconds != Now || FMath::FloorToDouble(Previous / 3600.00) == FMath::FloorToDouble(Now / 3600.00)) return;
	OnHourChanged.Broadcast(Now);
	if (PublishedSeconds != Now) return;
	const double OldHour = FMath::Fmod(Previous, 86400.00) / 3600.00;
	if (Previous < 0.00 || (OldHour >= 18.00 || OldHour < 6.00) != IsNightTime())
		OnDayNightChanged.Broadcast();
	if (PublishedSeconds == Now && FMath::FloorToDouble(Previous / 86400.00) != FMath::FloorToDouble(Now / 86400.00))
		OnDayChanged.Broadcast(Now);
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
	PublishTime();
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

void ULxWorldInfoManager::GetCalendarDate(int64& Year, int32& Month, int32& Day, ELxWorldSeason& Season) const
{
	const int64 DaysElapsed = GetDayNumber() - 1;
	const int32 DayOfYear = static_cast<int32>(DaysElapsed % 360);
	Year = DaysElapsed / 360 + 1;
	Month = DayOfYear / 30 + 1;
	Day = DayOfYear % 30 + 1;
	Season = static_cast<ELxWorldSeason>((Month - 1) / 3);
}

bool ULxWorldInfoManager::SetTotalGameSeconds(double InSeconds)
{
	const bool bPreview = CanPreviewUnsavedTime();
	if ((!bPreview && !CanModifyTime()) || !FMath::IsFinite(InSeconds) || InSeconds < 0.0) return false;
	if (WorldTime.TotalGameSeconds != InSeconds)
	{
		if (!bPreview && !WorldTime.WeatherSeed)
		{
			const ULxGameSaveData* Data = SaveManager->GetSaveData();
			WorldTime.WeatherSeed = GetTypeHash(Data->WorldState.WorldID) | 1;
			WorldTime.WeatherStart = WorldTime.TotalGameSeconds;
		}
		WorldTime.TotalGameSeconds = InSeconds;
		PublishTime();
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
	if (!WorldTime.WeatherSeed && !Manager->IsReadOnly())
	{
		WorldTime.WeatherSeed = GetTypeHash(Data->WorldState.WorldID) | 1;
		WorldTime.WeatherStart = WorldTime.TotalGameSeconds;
	}
	bTimePaused = false;
	PublishTime();
}

TArray<FLxWeatherFront> ULxWorldInfoManager::GetWeatherFronts() const
{
	TArray<FLxWeatherFront> Fronts;
	LxWeather::Evaluate(WorldTime.WeatherSeed, WorldTime.WeatherStart, WorldTime.TotalGameSeconds, Fronts);
	return Fronts;
}

FLxLocalWeather ULxWorldInfoManager::GetLocalWeather(FVector2D LocationMeters) const
{
	return LxWeather::Sample(GetWeatherFronts(), LocationMeters);
}

void ULxWorldInfoManager::CaptureTime()
{
	if (CanModifyTime()) SaveManager->CacheWorldTime(WorldTime);
}
