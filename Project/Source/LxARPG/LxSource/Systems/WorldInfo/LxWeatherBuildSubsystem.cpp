#include "LxWeatherBuildSubsystem.h"

#include "Engine/World.h"
#include "LxWeatherView.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "ProfilingDebugging/CsvProfiler.h"

CSV_DEFINE_CATEGORY(WeatherBuild, false);

bool ULxWeatherBuildSubsystem::Enqueue(ULxWeatherView& View, ELxWeatherBuildJob Job)
{
	check(IsInGameThread());
	return IsInitialized() && GetWorld()->GetNetMode() != NM_DedicatedServer
		&& PendingJobs.Enqueue({TWeakObjectPtr<ULxWeatherView>(&View), Job});
}

void ULxWeatherBuildSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TPair<TWeakObjectPtr<ULxWeatherView>, ELxWeatherBuildJob> Request;
	if (!PendingJobs.Dequeue(Request)) return;
	auto* View = Request.Key.Get();
	if (!View || !View->HasBegunPlay() || !IsValid(View->GetOwner()) || View->GetOwner()->IsActorBeingDestroyed()) return;

	TRACE_CPUPROFILER_EVENT_SCOPE(LxWeatherBuild);
	CSV_SCOPED_TIMING_STAT(WeatherBuild, ProcessJob);
	CSV_CUSTOM_STAT(WeatherBuild, Jobs, 1, ECsvCustomStatOp::Accumulate);
	View->RunBuildJob(Request.Value);
}

bool ULxWeatherBuildSubsystem::IsTickable() const
{
	return IsInitialized() && !PendingJobs.IsEmpty();
}

TStatId ULxWeatherBuildSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULxWeatherBuildSubsystem, STATGROUP_Tickables);
}

bool ULxWeatherBuildSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void ULxWeatherBuildSubsystem::Deinitialize()
{
	Super::Deinitialize();
	PendingJobs.Empty();
}
