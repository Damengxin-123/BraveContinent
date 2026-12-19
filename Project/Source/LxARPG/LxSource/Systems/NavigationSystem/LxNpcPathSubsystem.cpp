#include "LxNpcPathSubsystem.h"

#include "AIController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LxARPG/LxSource/World/AISpawn/LxSceneNpcManager.h"
#include "HAL/IConsoleManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"

namespace
{
	/** 每帧最多消费的请求数，取消项和失败项也计入以限制最坏情况下的遍历量。 */
	TAutoConsoleVariable<int32> NpcPathsPerFrame(TEXT("lx.NPC.PathsPerFrame"), 2,
		TEXT("每个世界每帧最多调度的 NPC 寻路数，最小为 1。"));

	/** 防止导航线程繁忙时积压过多异步查询。 */
	TAutoConsoleVariable<int32> NpcPathsInFlight(TEXT("lx.NPC.MaxPathsInFlight"), 8,
		TEXT("每个世界同时等待导航结果的 NPC 请求上限，最小为 1。"));

	/** 延用路人原有的 0.30 米抵达半径，在导航接口处换算为厘米。 */
	constexpr float NpcArrivalRadiusCm = 0.30f * 100.00f;

	/** 路径查询与实际跟随使用相同的目标、过滤器和抵达标准。 */
	FAIMoveRequest MakeNpcMove(const AAIController& Controller, const FVector& Goal)
	{
		FAIMoveRequest Move(Goal);
		Move.SetUsePathfinding(true);
		Move.SetAllowPartialPath(true);
		Move.SetProjectGoalLocation(false);
		Move.SetNavigationFilter(Controller.GetDefaultNavigationFilterClass());
		Move.SetAcceptanceRadius(NpcArrivalRadiusCm);
		Move.SetReachTestIncludesAgentRadius(false);
		Move.SetCanStrafe(true);
		return Move;
	}
}

ELxNpcPathState FLxNpcPathRequest::Update()
{
	AAIController* AI = Controller.Get();
	ALxAICharacter* Npc = Actor.Get();
	if (!Npc || !AI || Npc->IsSceneNpcDormant() || AI->GetPawn() != Npc) return ELxNpcPathState::Failed;
	if (!bResolved) return ELxNpcPathState::Waiting;
	if (FVector::Dist2D(Npc->GetActorLocation(), Goal) <= NpcArrivalRadiusCm)
		return ELxNpcPathState::Arrived;

	if (!MoveId.IsValid())
	{
		// 不在异步回调中启动移动，只有仍在执行的行为才有权接收结果。
		if (!Path || !Path->IsValid() || AI->GetMoveStatus() != EPathFollowingStatus::Idle)
			return ELxNpcPathState::Failed;
		const FAIMoveRequest Move = MakeNpcMove(*AI, Path->GetDestinationLocation());
		MoveId = AI->RequestMove(Move, Path);
		Path.Reset();
		if (!MoveId.IsValid()) return ELxNpcPathState::Failed;
		AI->bAllowStrafe = Move.CanStrafe();
	}
	return AI->GetCurrentMoveRequestID() == MoveId && AI->GetMoveStatus() != EPathFollowingStatus::Idle
		? ELxNpcPathState::Moving : ELxNpcPathState::Failed;
}

void FLxNpcPathRequest::Stop()
{
	AAIController* AI = Controller.Get();
	if (MoveId.IsValid() && AI && AI->GetPawn() == Actor.Get() && AI->GetCurrentMoveRequestID() == MoveId)
		AI->StopMovement();
}

void ULxNpcPathSubsystem::RegisterNpc(ALxAICharacter& Actor)
{
	UWorld* World = GetWorld();
	if (!IsInitialized() || !World || !World->GetGameInstance() || World->GetNetMode() == NM_Client ||
		Actor.GetWorld() != World || !Actor.HasAuthority() || !Actor.UsesNpcBehaviorTree()) return;

	if (!DistanceManager.IsValid())
	{
		for (TActorIterator<ALxSceneNpcManager> It(World); It; ++It)
		{
			DistanceManager = *It;
			break;
		}
		if (!DistanceManager.IsValid())
		{
			// 只在本局的常驻关卡中创建一个，不依赖任意一个流送单元的寿命。
			FActorSpawnParameters Params;
			Params.OverrideLevel = World->PersistentLevel;
			Params.ObjectFlags |= RF_Transient;
			DistanceManager = World->SpawnActor<ALxSceneNpcManager>(Params);
			if (!DistanceManager.IsValid()) return;
			DistanceManager->bRegisteredOnly = true;
		}
	}
	DistanceManager->RegisterNpc(Actor);
}

TSharedPtr<FLxNpcPathRequest> ULxNpcPathSubsystem::Enqueue(ALxAICharacter& Actor, const FVector& Goal, double RandomRadiusMeters)
{
	check(IsInGameThread());
	AAIController* AI = Cast<AAIController>(Actor.GetController());
	if (!IsInitialized() || !Actor.HasAuthority() || Actor.IsSceneNpcDormant() || Actor.GetWorld() != GetWorld() || !AI ||
		!FAISystem::IsValidLocation(Goal) || !FMath::IsFinite(RandomRadiusMeters) || RandomRadiusMeters < 0.00)
		return nullptr;

	auto Request = MakeShared<FLxNpcPathRequest>();
	Request->Actor = &Actor;
	Request->Controller = AI;
	Request->Goal = Goal;
	Request->RandomRadiusMeters = RandomRadiusMeters;
	Pending.Enqueue(Request);
	return Request;
}

void ULxNpcPathSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const int32 Budget = FMath::Max(1, NpcPathsPerFrame.GetValueOnGameThread());
	const int32 Limit = FMath::Max(1, NpcPathsInFlight.GetValueOnGameThread());
	int32 Submitted = 0;
	TWeakPtr<FLxNpcPathRequest> Entry;
	for (int32 Index = 0; Index < Budget && InFlight.Num() < Limit && Pending.Dequeue(Entry); ++Index)
	{
		if (auto Request = Entry.Pin())
		{
			if (Submit(Request.ToSharedRef())) ++Submitted;
			else Request->bResolved = true;
		}
	}
	PeakSubmissions = FMath::Max(PeakSubmissions, Submitted);
}

bool ULxNpcPathSubsystem::Submit(const TSharedRef<FLxNpcPathRequest>& Request)
{
	auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	auto* AI = Request->Controller.Get();
	auto* Npc = Request->Actor.Get();
	if (!Nav || !AI || !Npc || Npc->IsSceneNpcDormant() || AI->GetPawn() != Npc || !AI->GetPathFollowingComponent()) return false;

	const FNavAgentProperties& Agent = AI->GetNavAgentPropertiesRef();
	FNavLocation Projected;
	if (Request->RandomRadiusMeters > 0.00)
	{
		if (!Nav->GetRandomReachablePointInRadius(Request->Goal, Request->RandomRadiusMeters * 100.00,
			Projected, Nav->GetNavDataForProps(Agent, AI->GetNavAgentLocation()))) return false;
		Request->Goal = Projected.Location;
	}
	else if (!Nav->ProjectPointToNavigation(Request->Goal, Projected, INVALID_NAVEXTENT, &Agent))
		return false;

	FPathFindingQuery Query;
	if (!AI->BuildPathfindingQuery(MakeNpcMove(*AI, Projected.Location), Query)) return false;
	const uint32 Id = Nav->FindPathAsync(Agent, Query,
		FNavPathQueryDelegate::CreateUObject(this, &ULxNpcPathSubsystem::Finish));
	if (Id == INVALID_NAVQUERYID) return false;
	InFlight.Add(Id, Request);
	return true;
}

void ULxNpcPathSubsystem::Finish(uint32 QueryId, ENavigationQueryResult::Type Result, FNavPathSharedPtr Path)
{
	check(IsInGameThread());
	TWeakPtr<FLxNpcPathRequest> Entry;
	if (!InFlight.RemoveAndCopyValue(QueryId, Entry)) return;
	if (auto Request = Entry.Pin())
	{
		if (Result == ENavigationQueryResult::Success && Path && Path->IsValid())
		{
			// 失效路径交回原行为的失败重试分支，避免大量路径绕开预算同步重算。
			Path->EnableRecalculationOnInvalidation(false);
			Request->Path = MoveTemp(Path);
		}
		Request->bResolved = true;
	}
}

bool ULxNpcPathSubsystem::IsTickable() const
{
	return IsInitialized() && !Pending.IsEmpty();
}

TStatId ULxNpcPathSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(ULxNpcPathSubsystem, STATGROUP_Tickables);
}

void ULxNpcPathSubsystem::Deinitialize()
{
	Pending.Empty();
	if (auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld()))
		for (const auto& Entry : InFlight) Nav->AbortAsyncFindPathRequest(Entry.Key);
	InFlight.Reset();
	Super::Deinitialize();
}

bool ULxNpcPathSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE ||
		WorldType == EWorldType::GamePreview || WorldType == EWorldType::GameRPC;
}
