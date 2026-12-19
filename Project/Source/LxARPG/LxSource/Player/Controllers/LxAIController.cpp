#include "LxAIController.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Systems/NavigationSystem/LxNpcPathSubsystem.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxTacticalSmoke.h"
#include "LxSource/World/AINavigation/LxAIPointActor.h"
#include "LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/Skill/Logic/Skill/LxRuneSkillCompiler.h"
#include "LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

#include "LxARPG/LxSource/Model/AI/Logic/LxInstantCombatRuntime.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

#include "Perception/AIPerceptionComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxStraightProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousRaySkillUnitActor.h"
#include "Perception/AISense.h"
#include "Perception/AISense_Damage.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Sight.h"
#include "TimerManager.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "Engine/GameInstance.h"
#include "LxARPG/LxSource/Model/AI/Logic/LxAIBehaviorTreeExecutor.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

namespace { constexpr float MetersToCentimeters = 100.0f; }

ALxAIController::ALxAIController()
{
	AIPerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComponent"));
	SetPerceptionComponent(*AIPerceptionComponent);
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	AIPerceptionComponent->ConfigureSense(*SightConfig);
	AIPerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	AIPerceptionComponent->ConfigureSense(*HearingConfig);
	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	AIPerceptionComponent->ConfigureSense(*DamageConfig);
	AIPerceptionComponent->OnTargetPerceptionUpdated.AddDynamic(this, &ALxAIController::HandleTargetPerceptionUpdated);
}

void ALxAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (InPawn) PlacedHome = InPawn->GetActorLocation();
	ReloadCharacterBehavior();
}

void ALxAIController::ReloadCharacterBehavior()
{
	TGuardValue<bool> Updating(bUpdatingCharacterBehavior, true);
	ResetCharacterBehavior();
	ResetPerceptionForPawnChange();
	ALxAICharacter* AICharacter = GetAICharacter();
	if (!AICharacter) return;
	LastAnalysisTime = GetWorld()->GetTimeSeconds();
	ULxAIBehaviorTreeAsset* Asset = AICharacter->GetAIBehaviorTreeAsset();
	const ULxEventBehaviorTree* EventTree = AICharacter->GetCharacterBehaviorTree();
	FText Error;
	const bool bUseInstant = EventTree && EventTree->ValidateConfiguration(Error);
	const bool bNpc = bUseInstant && AICharacter->UsesNpcBehaviorTree();
	if (bNpc && AICharacter->HasActorBegunPlay())
	{
		if (auto* Crowd = GetWorld()->GetSubsystem<ULxNpcPathSubsystem>())
			Crowd->RegisterNpc(*AICharacter);
	}
	if (EventTree && !bUseInstant)
		UE_LOG(LogTemp, Error, TEXT("角色事件行为树无效：%s"), *Error.ToString());
	if (!bUseInstant && !Asset) return;
	if (!bUseInstant && !Asset->ValidateConfiguration(Error))
	{
		UE_LOG(LogTemp, Error, TEXT("AI行为树无效，已禁用自动控制：%s：%s"), *GetNameSafe(AICharacter), *Error.ToString());
		return;
	}
	bCompanionBehavior = bUseInstant && EventTree->IsA<ULxCompanionBehaviorTree>();
	if (!bNpc && !bCompanionBehavior)
	{
		AnalysisSession = NewObject<ULxAIControlAnalysis>(this);
		AnalysisSession->Initialize(Asset);
	}
	if (bUseInstant)
	{
		InstantCombat = NewObject<ULxInstantCombatRuntime>(this);
		bInstantSuspended = true;
	}
	ApplyPerceptionConfiguration();
	if (AnalysisSession && (InstantCombat || AICharacter->GetCombatInteractionTree()))
	{
		AnalysisSession->OnHostileMotionUpdated.AddUObject(this, &ALxAIController::QueueCombatReaction);
		AICharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>()->OnActionMotionNative.AddUObject(this, &ALxAIController::HandleOwnActionChanged);
	}
	if (!InstantCombat)
	{
		BehaviorTreeExecutor = NewObject<ULxAIBehaviorTreeExecutor>(this);
		BehaviorTreeExecutor->Initialize(AICharacter);
		BehaviorTreeExecutor->OnLeafChanged.BindUObject(this, &ALxAIController::HandleLeafChanged);
	}
	if (AICharacter->IsAIAutomaticControlEnabled())
	{
		bDecisionEnabled = true;
		if (!bNpc && !bCompanionBehavior) RunAnalysisDecision();
		RefreshDecisionSchedule();
		if ((bSceneBehaviorPaused || bNpcDistancePaused) && !bCompanionBehavior)
			ApplyScenePause(true);
	}
}

void ALxAIController::ResetCharacterBehavior()
{
	SuspendInstantCombat();
	bCompanionBehavior = bReturningToLeader = false;
	NextAssistSearch = 0.00;
	bReturningHome = false;
	NextHomeRequest = 0.00;
	RecoveryItem = nullptr;
	StopMovement();
	InstantCombat = nullptr;
	if (ALxAICharacter* Self = GetAICharacter())
		Self->FindComponentByClass<ULxCharacterDataTransactionComponent>()->OnActionMotionNative.RemoveAll(this);
	UpdateCombatEngagement(false);
	ClearCombatReaction();
	DisengagedEnemy.Reset();
	StopDecisionSchedule();
	if (BehaviorTreeExecutor) BehaviorTreeExecutor->ResetExecution();
	BehaviorTreeExecutor = nullptr;
	AnalysisSession = nullptr;
	TargetMemory.Reset();
	DynamicHostileTargets.Reset();
	PendingNpcInteractor.Reset();
	LastAnalysisTime = 0.00;
}

void ALxAIController::OnUnPossess()
{
	ResetCharacterBehavior();
	bSceneBehaviorPaused = false;
	bNpcDistancePaused = false;
	DrivePauseStart.Reset();
	Super::OnUnPossess();
	ResetPerceptionForPawnChange();
}

void ALxAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetCharacterBehavior();
	ResetPerceptionForPawnChange();
	Super::EndPlay(EndPlayReason);
}

void ALxAIController::NotifyReceivedAttack()
{
	if (!AnalysisSession || DrivePauseStart.IsSet()) return;
	if (bSceneBehaviorPaused) SetSceneBehaviorPaused(false);
	WakeDecisions();
	if (InstantCombat)
	{
		bInstantAttacked = true;
		QueueCombatReaction();
		return;
	}
	LastAnalysisTime = GetWorld() ? GetWorld()->GetTimeSeconds() : LastAnalysisTime;
	AnalysisSession->NotifyAttacked();
	RunAnalysisDecision();
}

void ALxAIController::CompleteAttackedResponse()
{
	if (!AnalysisSession) return;
	AnalysisSession->CompleteAttackedResponse();
	RunAnalysisDecision();
}

FLxAIAnalysisDecision ALxAIController::GetCurrentAnalysisDecision() const
{
	return AnalysisSession ? AnalysisSession->GetCurrentDecision() : FLxAIAnalysisDecision();
}

ELxAIBehaviorAction ALxAIController::GetCurrentBehaviorAction() const
{
	return BehaviorTreeExecutor ? BehaviorTreeExecutor->GetCurrentAction() : ELxAIBehaviorAction::Wait;
}

FGuid ALxAIController::GetCurrentBehaviorActionNodeId() const
{
	return BehaviorTreeExecutor ? BehaviorTreeExecutor->GetCurrentActionNodeId() : FGuid();
}

void ALxAIController::SuspendForMainMenu()
{
	SuspendInstantCombat();
	UpdateCombatEngagement(false);
	ClearCombatReaction();
	DisengagedEnemy.Reset();
	if (BehaviorTreeExecutor) BehaviorTreeExecutor->ResetExecution();
	StopMovement();
	TargetMemory.Reset();
	DynamicHostileTargets.Reset();
	LastAnalysisTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void ALxAIController::SetSceneBehaviorPaused(bool bPaused)
{
	if (!HasAuthority() || bSceneBehaviorPaused == bPaused) return;
	bSceneBehaviorPaused = bPaused;
	if (!bNpcDistancePaused) ApplyScenePause(bPaused);
}

void ALxAIController::SetNpcDistancePaused(bool bPaused)
{
	if (!HasAuthority() || bNpcDistancePaused == bPaused) return;
	bNpcDistancePaused = bPaused;
	if (!bSceneBehaviorPaused) ApplyScenePause(bPaused);
}

void ALxAIController::ApplyScenePause(bool bPaused)
{
	if (bCompanionBehavior) return;
	LastAnalysisTime = GetWorld()->GetTimeSeconds();
	if (bPaused)
	{
		SuspendInstantCombat();
		UpdateCombatEngagement(false);
		ClearCombatReaction();
		RefreshDecisionSchedule();
		if (BehaviorTreeExecutor) BehaviorTreeExecutor->ResetExecution();
		StopMovement();
		AIPerceptionComponent->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		AIPerceptionComponent->SetSenseEnabled(UAISense_Hearing::StaticClass(), false);
	}
	else
	{
		ApplyPerceptionConfiguration();
		if (!DrivePauseStart.IsSet()) RefreshDecisionSchedule();
	}
}

void ALxAIController::SetDriveBehaviorPaused(bool bPaused)
{
	if (!HasAuthority() || DrivePauseStart.IsSet() == bPaused) return;
	LastAnalysisTime = GetWorld()->GetTimeSeconds();
	if (bPaused)
	{
		DrivePauseStart = LastAnalysisTime;
		RefreshDecisionSchedule();
		ClearCombatReaction();
		if (BehaviorTreeExecutor) BehaviorTreeExecutor->PauseForDriving();
		if (InstantCombat) InstantCombat->PauseForDriving();
		// 技能和闪避动作可能在发起它们的叶节点结束后仍占用移动或朝向。
		if (ALxAICharacter* Self = GetAICharacter())
		{
			if (auto* Transaction = Self->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				Transaction->CancelInstantAction(Transaction->GetCurrentActionMotionSignal().CastId);
				if (IsValid(Transaction)) Transaction->CancelManagedCast();
			}
		}
	}
	else
	{
		const double Seconds = LastAnalysisTime - DrivePauseStart.GetValue();
		DrivePauseStart.Reset();
		if (BehaviorTreeExecutor) BehaviorTreeExecutor->ResumeAfterDriving(Seconds);
		if (InstantCombat) InstantCombat->ResumeAfterDriving(Seconds);
		if (!IsBehaviorPaused()) RefreshDecisionSchedule();
		// 休眠中的角色不会再推进死亡节点，生命耗尽时走通用生命周期，保持休眠状态。
		else if (ALxAICharacter* Self = GetAICharacter(); Self && Self->GetCurrentHealthRatio() <= 0.00f)
		{
			if (auto* Transaction = Self->FindComponentByClass<ULxCharacterDataTransactionComponent>(); Transaction && Transaction->IsCharacterAlive())
				Transaction->SetCharacterDead();
		}
	}
}

void ALxAIController::StopDecisionSchedule()
{
	bDecisionEnabled = false;
	bDecisionWakeRequested = false;
	RefreshDecisionSchedule();
}

void ALxAIController::RefreshDecisionSchedule()
{
	if (auto* Previous = DecisionPoint.Get()) Previous->TrackDecision(this, false);
	DecisionPoint.Reset();
	auto* Queue = GetWorld() ? GetWorld()->GetSubsystem<ULxWorldScheduler>() : nullptr;
	if (!Queue) return;
	Queue->Subscribe(ELxPulse::IndependentAI, this);
	Queue->Cancel(PendingDecision);
	PendingDecision = 0;
	auto* Self = GetAICharacter();
	if (!bDecisionEnabled || IsBehaviorPaused() || !IsValid(Self) || !HasAuthority()) return;
	if (auto* Point = Self->GetSpawnPoint(); IsValid(Point) && !bCompanionBehavior)
	{
		DecisionPoint = Point;
		Point->TrackDecision(this, true);
		return;
	}
	// 无固定刷怪点的角色保留原决策周期，原有居民管理器仍负责距离休眠。
	Queue->Subscribe(ELxPulse::IndependentAI, this, FSimpleDelegate::CreateUObject(this, &ThisClass::ScheduleIndependentDecision));
}

void ALxAIController::ScheduleIndependentDecision()
{
	if (DecisionPoint.IsExplicitlyNull()) DispatchDecision(NeedsFastDecision());
}

void ALxAIController::WakeDecisions()
{
	if (!bDecisionEnabled || IsBehaviorPaused()) return;
	bDecisionWakeRequested = true;
	if (auto* Point = DecisionPoint.Get()) Point->SetDecisionPeriod(ULxWorldScheduler::Slice);
}

bool ALxAIController::NeedsFastDecision() const
{
	const auto* Self = GetAICharacter();
	return !Self || Self->GetCurrentHealthRatio() <= 0.00f || bCompanionBehavior || bCombatEngaged ||
		bReturningHome || bInstantAttacked || InstantEnemy.IsValid() || bDecisionWakeRequested ||
		(InstantCombat && (InstantCombat->GetState() == ELxInstantState::Combat || InstantCombat->GetState() == ELxInstantState::Flee)) ||
		(AnalysisSession && AnalysisSession->IsReturningFromChase()) ||
		GetCurrentAnalysisDecision().Entry != ELxAIBehaviorEntry::Calm;
}

void ALxAIController::DispatchDecision(bool bUrgent)
{
	if (!bDecisionEnabled || IsBehaviorPaused()) return;
	auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>();
	if (bUrgent)
	{
		Queue->Cancel(PendingDecision);
		PendingDecision = 0;
		RunAnalysisDecision();
	}
	else if (!PendingDecision)
	{
		PendingDecision = Queue->Enqueue(this, FSimpleDelegate::CreateUObject(this, &ThisClass::ExecuteQueuedDecision),
			ELxWork::Gameplay);
	}
}

void ALxAIController::ExecuteQueuedDecision()
{
	PendingDecision = 0;
	if (!bDecisionEnabled || IsBehaviorPaused()) return;
	if (!DecisionPoint.IsExplicitlyNull() && (!DecisionPoint.IsValid() || !DecisionPoint->DecisionMembers.Contains(this))) return;
	RunAnalysisDecision();
	if (NeedsFastDecision()) WakeDecisions();
}

void ALxAIController::RunAnalysisDecision()
{
	if (IsBehaviorPaused()) return;
	bDecisionWakeRequested = false;
	TGuardValue<bool> Updating(bUpdatingCharacterBehavior, true);
	const ALxARPGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALxARPGGameMode>() : nullptr;
	const ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if ((Mode && Mode->IsShowingMainMenu()) || (Menu && Menu->IsEnteringGame()))
	{
		LastAnalysisTime = GetWorld()->GetTimeSeconds();
		return;
	}
	ALxAICharacter* AICharacter = GetAICharacter();
	if (!AICharacter || !AICharacter->HasAuthority() || !AICharacter->IsAIAutomaticControlEnabled()) return;
	if (bCompanionBehavior)
	{
		AdvanceCompanionBehavior(*AICharacter);
		return;
	}
	if (InstantCombat && AICharacter->UsesNpcBehaviorTree())
	{
		AdvanceNpcBehavior(*AICharacter);
		return;
	}
	if (!AnalysisSession || (!BehaviorTreeExecutor && !InstantCombat)) return;
	RefreshActivePerceptionMemory();
	PruneTargetMemory();
	AActor* NearestEnemy = nullptr;
	FVector NearestEnemyLocation = FVector::ZeroVector;
	const FVector SelfLocation = AICharacter->GetActorLocation();
	AActor* WeakEnemy = nullptr;
	float WeakRatio = 1.00f;
	const auto* Performance = Cast<ULxPerformanceTree>(AICharacter->GetCharacterBehaviorTree());
	const bool bLeashed = Performance && Performance->ChaseRadiusMeters > 0.00f;
	const FVector Home = bLeashed ? GetPerformanceHome(*AICharacter) : SelfLocation;
	const double RadiusSquared = bLeashed ? FMath::Square(Performance->ChaseRadiusMeters * MetersToCentimeters) : 0.00;
	if (bLeashed && AICharacter->GetCurrentHealthRatio() > 0.00f)
	{
		const AActor* Previous = InstantEnemy.Get();
		if (!bReturningHome && Previous && (FVector::DistSquared2D(Home, Previous->GetActorLocation()) > RadiusSquared ||
			FVector::DistSquared2D(Home, SelfLocation) > RadiusSquared))
		{
			SuspendInstantCombat();
			StopMovement();
			bReturningHome = true;
			NextHomeRequest = 0.00;
		}
		if (bReturningHome)
		{
			AdvanceHomeRecovery(*AICharacter, *Performance, Home);
			return;
		}
	}
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (const TPair<TWeakObjectPtr<AActor>, FLxAITargetMemoryRecord>& Pair : TargetMemory)
	{
		const ALxBaseCharacter* Target = Pair.Value.TargetCharacter.Get();
		if (Pair.Key == DisengagedEnemy || !Target) continue;
		const auto* Attributes = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (!Attributes || !Attributes->IsCharacterAlive() ||
			ResolveTargetRelation(Target) != ELxAITargetRelation::Hostile) continue;
		if (bLeashed && FVector::DistSquared2D(Home, Target->GetActorLocation()) > RadiusSquared) continue;
		if (Performance)
		{
			FLxResourceAttributeData Health;
			if (Attributes->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health) && Health.ValueLimit > 0.00f)
			{
				const float Ratio = Health.Value / Health.ValueLimit;
				if (!WeakEnemy || Ratio < WeakRatio) { WeakEnemy = Pair.Key.Get(); WeakRatio = Ratio; }
			}
		}
		const FVector Location = GetLatestRememberedLocation(Pair.Value);
		const double DistanceSquared = FVector::DistSquared(SelfLocation, Location);
		if (DistanceSquared < NearestDistanceSquared)
		{
			NearestEnemy = Pair.Key.Get();
			NearestEnemyLocation = Location;
			NearestDistanceSquared = DistanceSquared;
		}
	}
	if (InstantCombat)
	{
		if (Performance)
		{
			if (bInstantSuspended)
			{
				bInstantSuspended = false;
				InstantCombat->Initialize(*AICharacter, *Performance);
			}
			if (AICharacter->GetCurrentHealthRatio() <= 0.00f)
			{
				InstantCombat->Dispatch(ELxInstantEvent::Death);
				return;
			}
			InstantCombat->SetEnemy(NearestEnemy, NearestEnemyLocation);
			InstantCombat->SetWeakEnemy(WeakEnemy, WeakRatio);
			if (NearestEnemy && !InstantEnemy.IsValid())
				InstantCombat->Dispatch(ELxInstantEvent::EnemyFound, {NearestEnemy, NearestEnemyLocation});
			if (!NearestEnemy && !InstantEnemy.IsExplicitlyNull())
			{
				SuspendInstantCombat();
				bReturningHome = bLeashed;
				NextHomeRequest = 0.00;
				return;
			}
			InstantEnemy = NearestEnemy;
			InstantCombat->Advance();
			return;
		}
		AdvanceInstantCombat(*AICharacter, NearestEnemy, NearestEnemyLocation);
		return;
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : LastAnalysisTime;
	const FLxAIAnalysisDecision OldDecision = AnalysisSession->GetCurrentDecision();
	AnalysisSession->SetSelfLocation(SelfLocation);
	const bool bWasReturning = AnalysisSession->IsReturningFromChase();
	FLxAIAnalysisDecision NewDecision = AnalysisSession->Evaluate(NearestEnemy,
		NearestEnemy ? static_cast<float>(FMath::Sqrt(NearestDistanceSquared) / MetersToCentimeters) : 0.0f,
		AICharacter->GetCurrentHealthRatio(),
		FMath::Max(0.0f, static_cast<float>(Now - LastAnalysisTime)), BehaviorTreeExecutor->CanInterruptCurrentAction());
	LastAnalysisTime = Now;
	const bool bReturning = AnalysisSession->IsReturningFromChase();
	if (bReturning && !bWasReturning && NearestEnemy)
	{
		DisengagedEnemy = NearestEnemy;
		AnalysisSession->ForgetHostileMotion(DisengagedEnemy);
	}
	const bool bEngaged = NewDecision.bHasBranch && !bReturning &&
		NewDecision.Entry != ELxAIBehaviorEntry::Calm && NewDecision.Entry != ELxAIBehaviorEntry::CharacterDeath;
	UpdateCombatEngagement(bEngaged);
	const bool bDecisionChanged = NewDecision.bStartNewBehavior || OldDecision.bHasBranch != NewDecision.bHasBranch ||
		OldDecision.EntryId != NewDecision.EntryId || OldDecision.StateId != NewDecision.StateId ||
		OldDecision.PhaseId != NewDecision.PhaseId;
	if (AICharacter->GetCombatInteractionTree() && UpdateCombatReaction())
	{
		bRestartExecutionAfterReaction |= NewDecision.bStartNewBehavior;
		if (bDecisionChanged) OnAIAnalysisDecisionChanged.Broadcast(NewDecision);
		return;
	}
	NewDecision.bStartNewBehavior |= bRestartExecutionAfterReaction;
	bRestartExecutionAfterReaction = false;
	if (BehaviorTreeExecutor->TickExecution(AICharacter->GetAIBehaviorTreeAsset(), NewDecision,
		bEngaged ? NearestEnemy : nullptr, bEngaged ? NearestEnemyLocation : FVector::ZeroVector, 0.1f))
	{
		AnalysisSession->CompleteAttackedResponse();
	}
	if (AnalysisSession->IsReturningFromChase() && BehaviorTreeExecutor->HasReachedPatrolDestinationThisTick())
		AnalysisSession->CompleteChaseReturn();
	if (NewDecision.Entry == ELxAIBehaviorEntry::CharacterDeath && AICharacter->GetCurrentHealthRatio() <= 0.0f)
	{
		if (const auto* Transaction = AICharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>(); Transaction && !Transaction->IsCharacterAlive())
		{
			AnalysisSession->CompleteCharacterDeath();
			ClearCombatReaction();
			StopDecisionSchedule();
		}
	}
	if (bDecisionChanged) OnAIAnalysisDecisionChanged.Broadcast(NewDecision);
}

FVector ALxAIController::GetPerformanceHome(const ALxAICharacter& Self) const
{
	if (IsValid(Self.PerformanceHomePoint)) return Self.PerformanceHomePoint->GetWorldCenter();
	if (const auto* Spawn = Self.GetSpawnPoint()) return Spawn->GetWorldCenter();
	return PlacedHome;
}

void ALxAIController::AdvanceHomeRecovery(ALxAICharacter& Self, const ULxPerformanceTree& Configuration, const FVector& Home)
{
	auto* Transaction = Self.FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Transaction) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Tolerance = Configuration.HomeToleranceMeters * MetersToCentimeters;
	if (FVector::DistSquared2D(Home, Self.GetActorLocation()) > FMath::Square(Tolerance))
	{
		if (!Transaction->IsNavigationMoving() && Now >= NextHomeRequest)
		{
			Transaction->RequestMoveToLocation(Home * 0.01, Tolerance * 0.008f);
			NextHomeRequest = Now + 0.50;
		}
		return;
	}
	if (Transaction->IsNavigationMoving()) Transaction->StopActiveMovement();
	if (!Transaction->IsSkillCastIdle()) return;
	if (Self.GetCurrentHealthRatio() >= 1.00f)
	{
		bReturningHome = false;
		return;
	}
	if (Now < NextHomeRequest) return;
	NextHomeRequest = Now + Configuration.RecoverySeconds;
	if (!RecoveryItem)
	{
		FLxRuneSkillRecipe Recipe;
		Recipe.Name = TEXT("归位复苏");
		Recipe.Id = FGuid::NewGuid();
		Recipe.Stages.Add(Configuration.RecoveryRune);
		auto* Item = NewObject<ULxSkillItem>(this);
		FText Description, Error;
		auto* Flow = LxRuneSkill::Compile(Item, Recipe, Description, Error);
		if (!Flow) return;
		Item->SetRuneSkill(Recipe.Id, FText::FromString(Recipe.Name), Description, nullptr, Flow);
		RecoveryItem = Item;
	}
	const auto Context = Transaction->MakeSkillCastContext(&Self, &Self, Self.GetActorLocation(), true);
	Transaction->ReleaseSkillItemDirectly(RecoveryItem, Context);
}

void ALxAIController::SuspendInstantCombat()
{
	if (!InstantCombat) return;
	InstantCombat->Reset();
	InstantEnemy.Reset();
	InstantAttacker.Reset();
	InstantAreaEscape.Reset();
	bInstantAttacked = bInstantLowHealth = bInstantLowMana = false;
	bInstantSuspended = true;
}

void ALxAIController::NotifyNpcInteraction(AActor* Player)
{
	if (HasAuthority() && IsValid(Player)) PendingNpcInteractor = Player;
}

void ALxAIController::AdvanceNpcBehavior(ALxAICharacter& Npc)
{
	const auto* Interaction = Npc.FindComponentByClass<ULxInteractableComponent>();
	AActor* Player = Interaction ? Interaction->GetNpcConversationTarget() : nullptr;
	if (bInstantSuspended)
	{
		bInstantSuspended = false;
		InstantCombat->Initialize(Npc, *Npc.GetCharacterBehaviorTree());
		if (!PendingNpcInteractor.IsValid()) PendingNpcInteractor = Player;
	}
	if (!Npc.FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive())
	{
		InstantCombat->Dispatch(ELxInstantEvent::Death);
		return;
	}
	if (AActor* Interactor = PendingNpcInteractor.Get(); Interactor && InstantCombat->CanInterrupt())
	{
		PendingNpcInteractor.Reset();
		InstantCombat->Dispatch(ELxInstantEvent::InteractionTriggered, {Interactor, Interactor->GetActorLocation()});
		return;
	}
	if (InstantCombat->GetCommand() == ELxInstantCommand::Interact) PendingNpcInteractor.Reset();
	InstantCombat->Advance();
}

void ALxAIController::AdvanceInstantCombat(ALxAICharacter& Self, AActor* NearestEnemy, const FVector& Location)
{
	const auto* Tree = Self.GetInstantCombatTree();
	if (bInstantSuspended)
	{
		bInstantSuspended = false;
		InstantCombat->Initialize(Self, *Tree);
	}
	if (Self.GetCurrentHealthRatio() <= 0.00f)
	{
		InstantCombat->Dispatch(ELxInstantEvent::Death);
		return;
	}
	if (InstantCombat->GetState() == ELxInstantState::Dead) return;

	FLxInstantStimulus Input;
	Input.Target = NearestEnemy;
	Input.Location = Location;
	const bool bNewEnemy = NearestEnemy && InstantEnemy.Get() != NearestEnemy;
	const bool bLostEnemy = !NearestEnemy && !InstantEnemy.IsExplicitlyNull();
	InstantEnemy = NearestEnemy;
	InstantCombat->SetEnemy(NearestEnemy, Location);
	if (InstantCombat->GetState() == ELxInstantState::Combat && NearestEnemy && Tree->ChaseLimitMeters > 0.00f &&
		FVector::Dist2D(Self.GetActorLocation(), InstantCombat->GetStateOrigin()) > Tree->ChaseLimitMeters * MetersToCentimeters)
	{
		DisengagedEnemy = NearestEnemy;
		AnalysisSession->ForgetHostileMotion(DisengagedEnemy);
		InstantEnemy.Reset();
		InstantCombat->SetEnemy(nullptr, FVector::ZeroVector);
		InstantCombat->Dispatch(ELxInstantEvent::ChaseExceeded, Input);
	}
	else if (bNewEnemy)
	{
		if (Self.UsesMonsterDeath()) ULxGameplayAudioComponent::Emit(&Self, ELxGameplaySound::MonsterAlert);
		InstantCombat->Dispatch(ELxInstantEvent::EnemyFound, Input);
	}
	else if (bLostEnemy) InstantCombat->Dispatch(ELxInstantEvent::EnemyLost);

	// 恢复到略高于进入阈值时重新允许发送一次低资源事件。
	const float HealthRatio = Self.GetCurrentHealthRatio();
	if (!bInstantLowHealth && HealthRatio <= Tree->LowHealthRatio)
	{
		bInstantLowHealth = true;
		InstantCombat->Dispatch(ELxInstantEvent::LowHealth, Input);
	}
	else if (HealthRatio > FMath::Min(1.00f, Tree->LowHealthRatio + 0.05f)) bInstantLowHealth = false;
	FLxResourceAttributeData Mana;
	const auto* Attributes = Self.FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (Attributes && Attributes->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana) && Mana.ValueLimit > 0.00f)
	{
		const float Ratio = Mana.Value / Mana.ValueLimit;
		if (!bInstantLowMana && Ratio <= Tree->LowManaRatio)
		{
			bInstantLowMana = true;
			InstantCombat->Dispatch(ELxInstantEvent::LowMana, Input);
		}
		else if (Ratio > FMath::Min(1.00f, Tree->LowManaRatio + 0.05f)) bInstantLowMana = false;
	}
	DeliverInstantStimuli();
	InstantCombat->Advance();
}

void ALxAIController::DeliverInstantStimuli()
{
	if (!InstantCombat || bInstantSuspended || IsBehaviorPaused() || !AnalysisSession || !GetAICharacter() ||
		!GetAICharacter()->IsAIAutomaticControlEnabled() || GetAICharacter()->GetCurrentHealthRatio() <= 0.00f) return;
	if (bInstantAttacked)
	{
		bInstantAttacked = false;
		FLxInstantStimulus Hit;
		Hit.Target = InstantAttacker;
		if (const auto* Memory = TargetMemory.Find(InstantAttacker)) Hit.Location = GetLatestRememberedLocation(*Memory);
		if (InstantAreaEscape.IsSet())
		{
			Hit.Escape = InstantAreaEscape.GetValue();
			Hit.bEscapeIsPoint = true;
			InstantAreaEscape.Reset();
			InstantCombat->Dispatch(ELxInstantEvent::AreaDamage, Hit);
		}
		InstantCombat->Dispatch(ELxInstantEvent::Attacked, Hit);
	}
	if (auto* Effect = PendingVisualSkill.Get())
	{
		PendingVisualSkill.Reset();
		if (GetWorld()->GetTimeSeconds() <= PendingVisualExpiresAt && Effect->IsSkillUnitActive())
		{
			FLxInstantStimulus Danger;
			Danger.Target = Effect->GetOwner();
			Danger.Location = PendingVisualLocation;
			if (const auto* Memory = TargetMemory.Find(Danger.Target)) Danger.FacingLocation = GetLatestRememberedLocation(*Memory);
			Danger.Escape = PendingVisualEscape;
			Danger.bEscapeIsPoint = Effect->IsA<ALxAreaSkillUnitActor>();
			InstantCombat->Dispatch(ELxInstantEvent::SkillEffectObserved, Danger);
		}
	}
	// 只消费仇恨记录中的动作变化，保持控制层对决策层的事实输入。
	const auto* Tree = GetAICharacter()->GetInstantCombatTree();
	const bool bRoutesSkillCast = Tree && Tree->Events.ContainsByPredicate(
		[](const auto& Route) { return Route.Event == ELxInstantEvent::SkillCastObserved; });
	for (const auto& Pair : TargetMemory)
	{
		const auto* Motion = AnalysisSession->FindUnhandledMotion(Pair.Key);
		if (!Motion || !Pair.Key.IsValid()) continue;
		const bool bConsumable = Motion->MotionType == ELxCharacterMotionType::UseConsumable;
		if (!bConsumable && !LxCharacterMotion::IsAttack(Motion->MotionType) && Motion->MotionType != ELxCharacterMotionType::Skill) continue;
		FLxInstantStimulus Input;
		Input.Target = Pair.Key;
		Input.Location = GetLatestRememberedLocation(Pair.Value);
		ELxInstantEvent Event = bConsumable ? ELxInstantEvent::ConsumableObserved : ELxInstantEvent::AttackObserved;
		if (bRoutesSkillCast && !bConsumable &&
			(Motion->MotionType == ELxCharacterMotionType::Skill || Motion->SkillId.IsValid()))
		{
			const auto* Equipment = Pair.Key->FindComponentByClass<ULxCharacterDataTransactionComponent>();
			if (!Equipment || !Equipment->IsBasicAttackSkill(Motion->SkillId)) Event = ELxInstantEvent::SkillCastObserved;
		}
		AnalysisSession->MarkMotionHandled(Pair.Key, Motion->CastId);
		InstantCombat->Dispatch(Event, Input);
	}
}

void ALxAIController::UpdateCombatEngagement(bool bEngaged)
{
	if (bCombatEngaged == bEngaged) return;
	if (!bEngaged)
	{
		ClearCombatReaction(false);
		if (BehaviorTreeExecutor) BehaviorTreeExecutor->ResetExecution();
	}
	auto* Self = GetAICharacter();
	auto* Transaction = Self ? Self->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!bEngaged && Transaction) Transaction->StopActiveMovement();
	bCombatEngaged = bEngaged;
	if (IsValid(Transaction)) Transaction->SetAICombatEngaged(bEngaged);
	if (bEngaged && IsValid(Self) && Self->UsesMonsterDeath()) ULxGameplayAudioComponent::Emit(Self, ELxGameplaySound::MonsterAlert);
}

void ALxAIController::SyncHostileMotion(const TWeakObjectPtr<AActor>& Key, ALxBaseCharacter* Target)
{
	const ALxAICharacter* Self = GetAICharacter();
	if (!AnalysisSession || !Self || !Self->HasAuthority()) return;
	auto* Transaction = IsValid(Target) ? Target->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (Key != DisengagedEnemy && !IsBehaviorPaused() && Self->IsAIAutomaticControlEnabled() && Transaction &&
		Transaction->IsCharacterAlive() && ResolveTargetRelation(Target) == ELxAITargetRelation::Hostile)
		AnalysisSession->TrackHostileMotion(Target, Transaction);
	else
		AnalysisSession->ForgetHostileMotion(Key);
}

void ALxAIController::QueueCombatReaction()
{
	if (!IsBehaviorPaused() && !CombatReactionTimer.IsValid())
		CombatReactionTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ALxAIController::UpdateCombatReactionFromSignal);
}

void ALxAIController::HandleOwnActionChanged(const FLxCharacterMotionSignal& Signal)
{
	if (!Signal.CastId.IsValid() && (PendingVisualSkill.IsValid() || DamageRetreatExpiresAt > 0.00)) QueueCombatReaction();
}

void ALxAIController::NotifyAreaDamage(const ALxAreaSkillUnitActor& Area)
{
	if (DrivePauseStart.IsSet() || bCompanionBehavior) return;
	const ALxAICharacter* Self = GetAICharacter();
	if (!Self || !Self->HasAuthority() || (!Self->GetCombatInteractionTree() && !InstantCombat) || AreaRetreatUntil > 0.00) return;
	if (Area.FindVisualRetreat(*Self->GetCapsuleComponent(), DamageRetreatDestination, true))
	{
		if (InstantCombat) InstantAreaEscape = DamageRetreatDestination;
		else DamageRetreatExpiresAt = GetWorld()->GetTimeSeconds() + 0.80;
	}
}

void ALxAIController::UpdateCombatReactionFromSignal()
{
	CombatReactionTimer.Invalidate();
	if (InstantCombat) DeliverInstantStimuli();
	else UpdateCombatReaction();
}

bool ALxAIController::UpdateCombatReaction()
{
	ALxAICharacter* Self = GetAICharacter();
	if (!Self || !AnalysisSession || !Self->HasAuthority() || !Self->IsAIAutomaticControlEnabled() ||
		IsBehaviorPaused() || Self->GetCurrentHealthRatio() <= 0.0f)
	{
		ClearCombatReaction();
		return false;
	}
	const ULxCombatInteractionTree* Tree = Self->GetCombatInteractionTree();
	auto* Transaction = Self->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Tree || !Transaction) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (DamageRetreatExpiresAt > 0.00 && Now > DamageRetreatExpiresAt) DamageRetreatExpiresAt = 0.00;
	if (DamageRetreatExpiresAt > 0.00 && !Transaction->IsDodging())
	{
		if (Transaction->IsHoldingShield()) Transaction->SetBlocking(false);
		if (StartAreaRetreat(*Self, *Transaction, DamageRetreatDestination, Now))
		{
			DamageRetreatExpiresAt = 0.00;
			PendingVisualSkill.Reset();
			UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 受到范围技能伤害，开始撤离"), *GetNameSafe(Self));
			return true;
		}
	}
	if (ConsumableAttackCast.IsValid())
	{
		if (Transaction->GetCurrentActionMotionSignal().CastId == ConsumableAttackCast)
			return true;
		FinishConsumableReaction();
	}
	if (ActiveReaction == ELxCombatReaction::Backstep && Transaction->IsDodging()) return true;

	if (AreaRetreatUntil > 0.00)
	{
		if (Now < AreaRetreatUntil && GetMoveStatus() != EPathFollowingStatus::Idle && !PendingVisualSkill.IsValid()) return true;
		FinishAreaRetreat();
	}
	if (ActiveReaction == ELxCombatReaction::Block)
	{
		const bool bProjectileStillVisible = BlockingProjectile.IsValid();
		const bool bAttackStillActive = ReactionCast.IsValid() && ReactionTarget.IsValid() &&
			AnalysisSession->GetHostileMotion(ReactionTarget.Get()).CastId == ReactionCast;
		const bool bMustLeaveArea = PendingVisualSkill.IsValid() && PendingVisualSkill->IsA<ALxAreaSkillUnitActor>();
		if (!bMustLeaveArea && Transaction->IsHoldingShield() && Now < BlockUntil && (bProjectileStillVisible || bAttackStillActive))
			return true;
		Transaction->SetBlocking(false);
	}
	ActiveReaction = ELxCombatReaction::None;
	ReactionTarget.Reset();
	ReactionCast.Invalidate();
	BlockingProjectile.Reset();
	if (!BehaviorTreeExecutor || !BehaviorTreeExecutor->CanInterruptCurrentAction() ||
		!Transaction->IsSkillCastIdle() || Transaction->IsBodyActionBusy())
	{
		FinishConsumableReaction();
		return false;
	}

	if (PendingVisualSkill.IsValid() && TryVisualSkillReaction(*Self, *Transaction, *Tree, Now)) return true;

	AActor* Target = nullptr;
	FGuid TargetCast;
	const FVector SelfLocation = Self->GetActorLocation();
	const FVector Forward = Self->GetActorForwardVector();
	double BestDistanceSquared = FMath::Square(Tree->ReactionDistanceMeters * MetersToCentimeters);
	for (const auto& Pair : TargetMemory)
	{
		const FLxCharacterMotionSignal* Motion = AnalysisSession->FindUnhandledMotion(Pair.Key);
		if (!Pair.Key.IsValid() || Pair.Key == DisengagedEnemy || !Motion || Tree->RaySkillIds.HasTagExact(Motion->SkillId) ||
			(!bCombatEngaged && !Tree->FlyingSkillIds.HasTagExact(Motion->SkillId)) ||
			(!LxCharacterMotion::IsAttack(Motion->MotionType) && Motion->MotionType != ELxCharacterMotionType::Skill)) continue;
		const FVector Offset = GetLatestRememberedLocation(Pair.Value) - SelfLocation;
		const double DistanceSquared = Offset.SizeSquared2D();
		if (DistanceSquared > BestDistanceSquared || FVector::DotProduct(Forward, Offset) <= 0.0) continue;
		BestDistanceSquared = DistanceSquared;
		Target = Pair.Key.Get();
		TargetCast = Motion->CastId;
	}
	if (!Target) return UpdateConsumableReaction(*Self, *Transaction, *Tree, Now);

	for (const ELxCombatReaction Reaction : Tree->AttackReactions)
	{
		if (Reaction == ELxCombatReaction::Block && Transaction->HasShield() && !Transaction->IsHoldingShield())
		{
			Transaction->SetBlocking(true);
			if (!Transaction->IsHoldingShield()) continue;
			BlockUntil = Now + Tree->MaxBlockSeconds;
		}
		else if (Reaction == ELxCombatReaction::Backstep)
		{
			Transaction->Dodge();
			if (!Transaction->IsDodging()) continue;
		}
		else continue;

		ReactionTarget = Target;
		ReactionCast = TargetCast;
		AnalysisSession->MarkMotionHandled(ReactionTarget, ReactionCast);
		ActiveReaction = Reaction;
		FinishConsumableReaction();
		Transaction->StopActiveMovement();
		UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 对 %s 执行%s"), *GetNameSafe(Self),
			*GetNameSafe(Target), Reaction == ELxCombatReaction::Block ? TEXT("持盾格挡") : TEXT("后撤闪避"));
		return true;
	}
	return UpdateConsumableReaction(*Self, *Transaction, *Tree, Now);
}

void ALxAIController::HandleSkillEffectSight(ALxSkillUnitActor& Effect, const FAIStimulus& Stimulus)
{
	const ALxAICharacter* Self = GetAICharacter();
	const ULxCombatInteractionTree* Tree = Self ? Self->GetCombatInteractionTree() : nullptr;
	if (!Self || !Self->HasAuthority() || !Self->IsAIAutomaticControlEnabled() || IsBehaviorPaused() || (!Tree && !InstantCombat)) return;

	if (!Stimulus.WasSuccessfullySensed())
	{
		if (auto* Ray = Cast<ALxContinuousRaySkillUnitActor>(&Effect)) ForgetContinuousRay(Ray);
		if (auto* Area = Cast<ALxAreaSkillUnitActor>(&Effect)) ForgetObservedArea(Area);
		if (PendingVisualSkill.Get() == &Effect) PendingVisualSkill.Reset();
		if (BlockingProjectile.Get() == &Effect)
		{
			BlockingProjectile.Reset();
			QueueCombatReaction();
		}
		return;
	}
	const auto* Projectile = Cast<ALxStraightProjectileSkillUnitActor>(&Effect);
	auto* Area = Cast<ALxAreaSkillUnitActor>(&Effect);
	const auto* Ray = Cast<ALxRaySkillUnitActor>(&Effect);
	const FGameplayTag SkillId = Effect.GetSourceSkillId();
	const bool bCheckProjectile = Projectile && (InstantCombat ||
		(Tree && !Tree->FlyingSkillReactions.IsEmpty() && Tree->FlyingSkillIds.HasTagExact(SkillId)));
	const bool bCheckArea = Area && (InstantCombat || (Tree && Tree->AreaSkillIds.HasTagExact(SkillId)));
	const bool bCheckRay = Ray && (InstantCombat || (Tree && Tree->RaySkillIds.HasTagExact(SkillId)));
	if (!bCheckProjectile && !bCheckArea && !bCheckRay) return;

	const ALxBaseCharacter* Caster = Cast<ALxBaseCharacter>(Effect.GetOwner());
	if (!Caster || Caster == Self || ResolveTargetRelation(Caster) != ELxAITargetRelation::Hostile) return;
	if (bCheckRay)
	{
		if (auto* ContinuousRay = Cast<ALxContinuousRaySkillUnitActor>(&Effect))
		{
			ObserveContinuousRay(*ContinuousRay, *Self, Stimulus.StimulusLocation);
			return;
		}
	}

	if (bCheckArea && !ObservedAreas.Contains(Area))
	{
		for (auto It = ObservedAreas.CreateIterator(); It; ++It)
			if (!It->IsValid()) It.RemoveCurrent();
		ObservedAreas.Add(Area);
		Area->OnTargetEnterArea.AddUObject(this, &ALxAIController::HandleObservedAreaEnter);
		Area->OnSkillUnitFinished.AddUObject(this, &ALxAIController::HandleObservedAreaFinished);
	}

	for (auto It = SeenSkillEffects.CreateIterator(); It; ++It)
		if (!It->IsValid()) It.RemoveCurrent();
	if (SeenSkillEffects.Contains(&Effect)) return;
	SeenSkillEffects.Add(&Effect);

	FVector Escape;
	const UCapsuleComponent& Capsule = *Self->GetCapsuleComponent();
	if (bCheckProjectile && !Projectile->FindVisualThreat(Capsule, Escape)) return;
	if (bCheckArea && !Area->FindVisualRetreat(Capsule, Escape)) return;
	if (bCheckRay && !Ray->FindVisualThreat(Capsule, Escape)) return;
	QueueVisualSkillReaction(*Self, Effect, Stimulus.StimulusLocation, Escape);
}

void ALxAIController::HandleObservedAreaEnter(ALxSkillUnitActor* Effect, const FLxSkillDetectionResult& Result)
{
	auto* Area = Cast<ALxAreaSkillUnitActor>(Effect);
	ALxAICharacter* Self = GetAICharacter();
	if (!Area || !Self || !ObservedAreas.Contains(Area) ||
		(Result.HitActor != Self && !Result.CandidateTargets.Contains(Self))) return;
	if (!AIPerceptionComponent->HasActiveStimulus(*Area, UAISense::GetSenseID<UAISense_Sight>()))
	{
		ForgetObservedArea(Area);
		return;
	}

	FVector Destination;
	if (Area->FindVisualRetreat(*Self->GetCapsuleComponent(), Destination))
		QueueVisualSkillReaction(*Self, *Area, Area->GetActorLocation(), Destination);
}

void ALxAIController::HandleObservedAreaFinished(ALxSkillUnitActor* Effect, const FLxSkillUnitResult& Result)
{
	if (auto* Area = Cast<ALxAreaSkillUnitActor>(Effect)) ForgetObservedArea(Area);
}

void ALxAIController::ForgetObservedArea(ALxAreaSkillUnitActor* Area)
{
	if (ObservedAreas.Remove(Area) == 0) return;
	Area->OnTargetEnterArea.RemoveAll(this);
	Area->OnSkillUnitFinished.RemoveAll(this);
	if (PendingVisualSkill.Get() == Area) PendingVisualSkill.Reset();
}

void ALxAIController::ObserveContinuousRay(ALxContinuousRaySkillUnitActor& Ray, const ALxAICharacter& Self,
	const FVector& StimulusLocation)
{
	if (!Ray.IsSkillUnitActive() || ObservedContinuousRays.Contains(&Ray)) return;
	for (auto It = ObservedContinuousRays.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();

	FObservedContinuousRay& Observation = ObservedContinuousRays.Add(&Ray);
	Observation.Detection = Ray.OnRayDetectionCompleted.AddUObject(this, &ALxAIController::HandleContinuousRayDetection);
	Observation.Finished = Ray.OnSkillUnitFinished.AddUObject(this, &ALxAIController::HandleContinuousRayFinished);
	FVector Escape;
	Observation.bCovered = Ray.FindVisualThreat(*Self.GetCapsuleComponent(), Escape);
	if (Observation.bCovered) QueueVisualSkillReaction(Self, Ray, StimulusLocation, Escape);
}

void ALxAIController::HandleContinuousRayDetection(ALxRaySkillUnitActor* Ray, const FLxSkillDetectionResult& Result)
{
	FObservedContinuousRay* Observation = ObservedContinuousRays.Find(Ray);
	ALxAICharacter* Self = GetAICharacter();
	if (!Observation || !Self || !IsValid(Ray)) return;
	// 只读取视觉缓存和技能本次已经生成的候选列表。
	if (!AIPerceptionComponent->HasActiveStimulus(*Ray, UAISense::GetSenseID<UAISense_Sight>()))
	{
		ForgetContinuousRay(Ray);
		return;
	}

	const bool bWasCovered = Observation->bCovered;
	Observation->bCovered = Result.CandidateTargets.Contains(Self);
	if (!Observation->bCovered)
	{
		if (PendingVisualSkill.Get() == Ray) PendingVisualSkill.Reset();
		return;
	}
	if (bWasCovered) return;

	const FVector Escape = Ray->GetVisualDodgeDirection(Self->GetActorLocation());
	if (!Escape.IsNearlyZero()) QueueVisualSkillReaction(*Self, *Ray, Ray->GetActorLocation(), Escape);
}

void ALxAIController::HandleContinuousRayFinished(ALxSkillUnitActor* Effect, const FLxSkillUnitResult& Result)
{
	if (auto* Ray = Cast<ALxRaySkillUnitActor>(Effect)) ForgetContinuousRay(Ray);
}

void ALxAIController::ForgetContinuousRay(ALxRaySkillUnitActor* Ray)
{
	FObservedContinuousRay Observation;
	if (!ObservedContinuousRays.RemoveAndCopyValue(Ray, Observation)) return;
	Ray->OnRayDetectionCompleted.Remove(Observation.Detection);
	Ray->OnSkillUnitFinished.Remove(Observation.Finished);
	if (PendingVisualSkill.Get() == Ray) PendingVisualSkill.Reset();
}

void ALxAIController::QueueVisualSkillReaction(const ALxAICharacter& Self, ALxSkillUnitActor& Effect,
	const FVector& StimulusLocation, const FVector& Escape)
{
	// 只让通过分析的危险进入队列，同帧优先处理更近的危险。
	const FVector SelfLocation = Self.GetActorLocation();
	if (PendingVisualSkill.IsValid() &&
		FVector::DistSquared(SelfLocation, PendingVisualLocation) <= FVector::DistSquared(SelfLocation, StimulusLocation)) return;
	PendingVisualSkill = &Effect;
	PendingVisualLocation = StimulusLocation;
	PendingVisualEscape = Escape;
	PendingVisualExpiresAt = GetWorld()->GetTimeSeconds() + (Effect.IsA<ALxAreaSkillUnitActor>() ? 0.60 : 0.20);
	// 火球视觉事件已确认轨迹，直接消费，省去等到下一次计时器的延迟。
	if (!InstantCombat && Effect.IsA<ALxStraightProjectileSkillUnitActor>() && UpdateCombatReaction()) return;
	QueueCombatReaction();
}

bool ALxAIController::TryVisualSkillReaction(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
	const ULxCombatInteractionTree& Tree, double Now)
{
	ALxSkillUnitActor* Effect = PendingVisualSkill.Get();
	if (!Effect || !Effect->IsSkillUnitActive() || Now > PendingVisualExpiresAt)
	{
		PendingVisualSkill.Reset();
		return false;
	}

	ULxCharacterDataTransactionComponent* Behavior = Self.FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (Effect->IsA<ALxAreaSkillUnitActor>())
	{
		if (!StartAreaRetreat(Self, Equipment, PendingVisualEscape, Now)) return false;
		PendingVisualSkill.Reset();
		UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 发现技能 %s 的范围将覆盖自己，开始后退"),
			*GetNameSafe(&Self), *Effect->GetSourceSkillId().ToString());
		return true;
	}

	const auto* SourceMemory = TargetMemory.Find(Effect->GetOwner());
	const FVector EnemyFacing = SourceMemory ? GetLatestRememberedLocation(*SourceMemory) - Self.GetActorLocation()
		: PendingVisualLocation - Self.GetActorLocation();
	if (Effect->IsA<ALxRaySkillUnitActor>())
	{
		if (!Equipment.TrySideHop(EnemyFacing, PendingVisualEscape, 0.32f)) return false;
		PendingVisualSkill.Reset();
		ActiveReaction = ELxCombatReaction::Backstep;
		FinishConsumableReaction();
		Behavior->StopActiveMovement();
		UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 发现射线 %s 会扫中自己，执行侧向闪避"),
			*GetNameSafe(&Self), *Effect->GetSourceSkillId().ToString());
		return true;
	}

	const FVector ToStimulus = (PendingVisualLocation - Self.GetActorLocation()).GetSafeNormal2D();
	for (const ELxCombatReaction Reaction : Tree.FlyingSkillReactions)
	{
		if (Reaction == ELxCombatReaction::SideDodge)
		{
			// 快速投射物只留下很短的反应时间，侧闪使用较短的位移窗口。
			if (!Equipment.TrySideHop(EnemyFacing, PendingVisualEscape, 0.30f)) continue;
			ActiveReaction = ELxCombatReaction::Backstep;
		}
		else if (Reaction == ELxCombatReaction::Block)
		{
			if (!Equipment.HasShield() || Equipment.IsHoldingShield() ||
				FVector::DotProduct(Self.GetActorForwardVector(), ToStimulus) <= 0.50) continue;
			Equipment.SetBlocking(true);
			if (!Equipment.IsHoldingShield()) continue;
			ActiveReaction = ELxCombatReaction::Block;
			BlockingProjectile = Effect;
			BlockUntil = Now + Tree.MaxBlockSeconds;
		}
		else continue;

		FinishConsumableReaction();
		Behavior->StopActiveMovement();
		PendingVisualSkill.Reset();
		UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 发现投射物 %s 预计命中，执行%s"), *GetNameSafe(&Self),
			*Effect->GetSourceSkillId().ToString(), Reaction == ELxCombatReaction::SideDodge ? TEXT("侧向闪避") : TEXT("持盾格挡"));
		return true;
	}
	return false;
}

bool ALxAIController::StartAreaRetreat(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
	const FVector& Destination, double Now)
{
	FinishConsumableReaction();
	ULxCharacterDataTransactionComponent* Behavior = Self.FindComponentByClass<ULxCharacterDataTransactionComponent>();
	constexpr double MaxAreaRetreatSeconds = 2.50;
	constexpr float AcceptanceRadiusCm = 25.00f;
	if (Behavior->RequestMoveToLocation(Destination * 0.01, AcceptanceRadiusCm * 0.01f) &&
		GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		AreaRetreatUntil = Now + MaxAreaRetreatSeconds;
		return true;
	}
	const FVector Away = Destination - Self.GetActorLocation();
	if (!Equipment.TryDodgeInDirection(Away, 0.64f, true)) return false;
	ActiveReaction = ELxCombatReaction::Backstep;
	Behavior->StopActiveMovement();
	return true;
}

void ALxAIController::FinishAreaRetreat()
{
	if (AreaRetreatUntil <= 0.00) return;
	AreaRetreatUntil = 0.00;
	StopMovement();
}

bool ALxAIController::UpdateConsumableReaction(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
	const ULxCombatInteractionTree& Tree, double Now)
{
	if (!bCombatEngaged || !Tree.bReactToConsumableUse || AnalysisSession->IsReturningFromChase())
	{
		FinishConsumableReaction();
		return false;
	}

	ULxCharacterDataTransactionComponent* Behavior = Self.FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const FVector SelfLocation = Self.GetActorLocation();
	const double ReactionDistance = Tree.ConsumableReactionDistanceMeters * MetersToCentimeters;
	const double AttackDistance = FMath::Min(ReactionDistance, static_cast<double>(Tree.ConsumableAttackDistanceMeters) * MetersToCentimeters);

	if (!bHasConsumableFacingRequest)
	{
		FGuid SelectedCast;
		double BestDistanceSquared = FMath::Square(ReactionDistance);
		for (const auto& Pair : TargetMemory)
		{
			const FLxCharacterMotionSignal* Motion = AnalysisSession->FindUnhandledMotion(Pair.Key);
			if (!Pair.Key.IsValid() || !Motion || Motion->MotionType != ELxCharacterMotionType::UseConsumable) continue;
			const double DistanceSquared = FVector::DistSquared2D(SelfLocation, GetLatestRememberedLocation(Pair.Value));
			if (DistanceSquared > FMath::Square(ReactionDistance))
			{
				// 距离不合适时保留警戒，同一次用药不会在常规移动后重新触发。
				AnalysisSession->MarkMotionHandled(Pair.Key, Motion->CastId);
				continue;
			}
			if (DistanceSquared > BestDistanceSquared) continue;
			BestDistanceSquared = DistanceSquared;
			ConsumableTarget = Pair.Key;
			SelectedCast = Motion->CastId;
		}
		if (!ConsumableTarget.IsValid()) return false;
		AnalysisSession->MarkMotionHandled(ConsumableTarget, SelectedCast);
		ConsumableApproachUntil = Now + Tree.MaxConsumableApproachSeconds;
		Behavior->AddFacingControlRequest();
		bHasConsumableFacingRequest = true;
		UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 发现 %s 使用消耗品，开始趁机进攻（%.2f 米）"),
			*GetNameSafe(&Self), *GetNameSafe(ConsumableTarget.Get()), FMath::Sqrt(BestDistanceSquared) / MetersToCentimeters);
	}

	const FLxAITargetMemoryRecord* Memory = TargetMemory.Find(ConsumableTarget);
	const ALxBaseCharacter* Target = Memory ? Memory->TargetCharacter.Get() : nullptr;
	const FVector Destination = Target ? GetLatestRememberedLocation(*Memory) : SelfLocation;
	const FVector Offset = Destination - SelfLocation;
	const double DistanceSquared = Offset.SizeSquared2D();
	if (!Target || !Target->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive() ||
		ResolveTargetRelation(Target) != ELxAITargetRelation::Hostile || Now >= ConsumableApproachUntil ||
		DistanceSquared > FMath::Square(ReactionDistance))
	{
		FinishConsumableReaction();
		return false;
	}

	Behavior->SetDesiredFacingDirection(Offset);
	if (DistanceSquared > FMath::Square(AttackDistance))
	{
		if (!bIssuedConsumableMove)
			bIssuedConsumableMove = Behavior->RequestMoveToLocation(Destination * 0.01, AttackDistance * 0.008);
		if (bIssuedConsumableMove && GetMoveStatus() != EPathFollowingStatus::Idle) return true;
		FinishConsumableReaction();
		return false;
	}

	if (bIssuedConsumableMove || Behavior->IsNavigationMoving()) Behavior->StopActiveMovement();
	bIssuedConsumableMove = false;
	// 等待正常的朝向控制转到正面，再启动使用当前武器的一招普攻。
	constexpr double MinimumFacingDot = 0.90;
	if (FVector::DotProduct(Self.GetActorForwardVector(), Offset.GetSafeNormal2D()) < MinimumFacingDot) return true;
	if (!Equipment.Attack(FGameplayTag()))
	{
		FinishConsumableReaction();
		return false;
	}
	ConsumableAttackCast = Behavior->GetCurrentActionMotionSignal().CastId;
	UE_LOG(LogTemp, Log, TEXT("战斗交互树：%s 趁 %s 使用消耗品发动普攻（%.2f 米）"),
		*GetNameSafe(&Self), *GetNameSafe(Target), FMath::Sqrt(DistanceSquared) / MetersToCentimeters);
	return true;
}

void ALxAIController::FinishConsumableReaction()
{
	if (bHasConsumableFacingRequest)
	{
		if (ALxAICharacter* Self = GetAICharacter())
		{
			ULxCharacterDataTransactionComponent* Behavior = Self->FindComponentByClass<ULxCharacterDataTransactionComponent>();
			if (bIssuedConsumableMove) Behavior->StopActiveMovement();
			Behavior->RemoveFacingControlRequest(0.00f);
		}
	}
	ConsumableTarget.Reset();
	ConsumableAttackCast.Invalidate();
	bHasConsumableFacingRequest = false;
	bIssuedConsumableMove = false;
}

void ALxAIController::ClearCombatReaction(bool bClearObservations)
{
	bRestartExecutionAfterReaction = false;
	FinishConsumableReaction();
	FinishAreaRetreat();
	BlockingProjectile.Reset();
	if (bClearObservations)
	{
		DamageRetreatExpiresAt = 0.00;
		PendingVisualSkill.Reset();
		SeenSkillEffects.Reset();
		for (const auto& Pair : ObservedContinuousRays)
		{
			if (ALxRaySkillUnitActor* Ray = Pair.Key.Get())
			{
				Ray->OnRayDetectionCompleted.Remove(Pair.Value.Detection);
				Ray->OnSkillUnitFinished.Remove(Pair.Value.Finished);
			}
		}
		ObservedContinuousRays.Reset();
		for (const auto& Area : ObservedAreas)
		{
			if (!Area.IsValid()) continue;
			Area->OnTargetEnterArea.RemoveAll(this);
			Area->OnSkillUnitFinished.RemoveAll(this);
		}
		ObservedAreas.Reset();
		if (AnalysisSession) AnalysisSession->ClearHostileMotion();
	}
	GetWorldTimerManager().ClearTimer(CombatReactionTimer);
	ReactionTarget.Reset();
	ReactionCast.Invalidate();
	if (ActiveReaction == ELxCombatReaction::Block)
		if (ALxAICharacter* Self = GetAICharacter())
			if (ULxCharacterDataTransactionComponent* Equipment = Self->FindComponentByClass<ULxCharacterDataTransactionComponent>())
				Equipment->SetBlocking(false);
	ActiveReaction = ELxCombatReaction::None;
}

void ALxAIController::HandleLeafChanged(const ELxAIBehaviorAction InAction)
{
	if (ALxAICharacter* AICharacter = GetAICharacter()) AICharacter->SetMonsterBehaviorAction(InAction);
	OnAIBehaviorActionChanged.Broadcast(InAction);
}

void ALxAIController::ResetPerceptionForPawnChange()
{
	if (!AIPerceptionComponent) return;
	AIPerceptionComponent->OnTargetPerceptionUpdated.RemoveDynamic(this, &ALxAIController::HandleTargetPerceptionUpdated);
	AIPerceptionComponent->ProcessStimuli();
	AIPerceptionComponent->ForgetAll();
	AIPerceptionComponent->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ALxAIController::HandleTargetPerceptionUpdated);
}

void ALxAIController::ReportPerceivedTarget(AActor* InTargetActor, const ELxAIPerceptionSource InSource, const bool bHostile)
{
	StorePerceivedTarget(InTargetActor, InSource, IsValid(InTargetActor) ? InTargetActor->GetActorLocation() : FVector::ZeroVector, bHostile);
}

void ALxAIController::StorePerceivedTarget(AActor* InActor, const ELxAIPerceptionSource InSource,
	const FVector& InLocation, const bool bHostile)
{
	ALxBaseCharacter* Target = Cast<ALxBaseCharacter>(InActor);
	const ALxAICharacter* Self = GetAICharacter();
	if (!IsValid(Target) || !Self || Target == Self || !AnalysisSession) return;
	// 烟雾阻断视线，仍允许受击及声音留下短时线索。
	if (InSource == ELxAIPerceptionSource::Sight && ALxTacticalSmoke::Obscures(*Self, *Target)) return;
	float DamageSeconds = 0.00f;
	const auto* Settings = GetPerceptionSettings(DamageSeconds);
	if (!Settings) return;
	const FLxAIPerceptionConfig& Config = *Settings;
	if (InstantCombat && InSource == ELxAIPerceptionSource::Damage) InstantAttacker = InActor;
	if (InSource == ELxAIPerceptionSource::Sight || InSource == ELxAIPerceptionSource::Hearing)
	{
		if ((InSource == ELxAIPerceptionSource::Sight && !Config.bEnableSight) ||
			(InSource == ELxAIPerceptionSource::Hearing && !Config.bEnableHearing)) return;
		const ELxAITargetRelation Relation = ResolveTargetRelation(Target);
		if ((Relation == ELxAITargetRelation::Hostile && !Config.bDetectEnemies) ||
			(Relation == ELxAITargetRelation::Assist && !Config.bDetectFriendlies) ||
			(Relation == ELxAITargetRelation::Ignore && !Config.bDetectNeutrals)) return;
	}
	FLxAITargetMemoryRecord& Record = TargetMemory.FindOrAdd(InActor);
	Record.TargetCharacter = Target;
	const double SensedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (bHostile)
	{
		DynamicHostileTargets.Add(InActor);
		if (DisengagedEnemy.Get() == InActor) DisengagedEnemy.Reset();
	}
	if (InSource == ELxAIPerceptionSource::Sight) { Record.SightLocation = InLocation; Record.SightTime = SensedTime; Record.bHasSight = true; }
	else if (InSource == ELxAIPerceptionSource::Hearing) { Record.HearingLocation = InLocation; Record.HearingTime = SensedTime; Record.bHasHearing = true; }
	else { Record.OtherLocation = InLocation; Record.OtherTime = SensedTime; Record.bHasOther = true; }
	if (!bUpdatingCharacterBehavior && (bHostile || ResolveTargetRelation(Target) == ELxAITargetRelation::Hostile)) WakeDecisions();
	SyncHostileMotion(InActor, Target);
}

void ALxAIController::HandleTargetPerceptionUpdated(AActor* InActor, FAIStimulus InStimulus)
{
	if (bCompanionBehavior) return;
	if (InStimulus.Type == UAISense::GetSenseID<UAISense_Sight>())
	{
		if (auto* Effect = Cast<ALxSkillUnitActor>(InActor))
		{
			HandleSkillEffectSight(*Effect, InStimulus);
			return;
		}
	}
	if (!InStimulus.WasSuccessfullySensed()) return;
	ELxAIPerceptionSource Source = ELxAIPerceptionSource::Unknown;
	bool bHostile = false;
	if (InStimulus.Type == UAISense::GetSenseID<UAISense_Damage>()) { Source = ELxAIPerceptionSource::Damage; bHostile = true; }
	else if (InStimulus.Type == UAISense::GetSenseID<UAISense_Sight>()) Source = ELxAIPerceptionSource::Sight;
	else if (InStimulus.Type == UAISense::GetSenseID<UAISense_Hearing>()) Source = ELxAIPerceptionSource::Hearing;
	StorePerceivedTarget(InActor, Source, InStimulus.StimulusLocation, bHostile);
}

const FLxAIPerceptionConfig* ALxAIController::GetPerceptionSettings(float& DamageSeconds) const
{
	const ALxAICharacter* Self = GetAICharacter();
	if (!Self) return nullptr;
	if (InstantCombat)
	{
		if (const auto* Performance = Cast<ULxPerformanceTree>(Self->GetCharacterBehaviorTree()))
		{
			DamageSeconds = 4.00f;
			return &Performance->Perception;
		}
		const auto* Tree = Self->GetInstantCombatTree();
		if (!Tree) return nullptr;
		DamageSeconds = Tree->DamageMemorySeconds;
		return &Tree->Perception;
	}
	const auto* Tree = Self->GetAIBehaviorTreeAsset();
	if (!Tree) return nullptr;
	DamageSeconds = Tree->Analysis.AttackedAlertSeconds;
	return &Tree->Perception;
}

void ALxAIController::ApplyPerceptionConfiguration()
{
	float DamageSeconds = 0.00f;
	const auto* Settings = GetPerceptionSettings(DamageSeconds);
	if (!Settings)
	{
		AIPerceptionComponent->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		AIPerceptionComponent->SetSenseEnabled(UAISense_Hearing::StaticClass(), false);
		AIPerceptionComponent->SetSenseEnabled(UAISense_Damage::StaticClass(), false);
		return;
	}
	const FLxAIPerceptionConfig& Config = *Settings;
	SightConfig->SightRadius = Config.SightRadiusMeters * MetersToCentimeters;
	SightConfig->LoseSightRadius = Config.LoseSightRadiusMeters * MetersToCentimeters;
	SightConfig->PeripheralVisionAngleDegrees = Config.SightHalfAngleDegrees;
	SightConfig->SetMaxAge(Config.SightMemorySeconds);
	HearingConfig->HearingRange = Config.HearingRadiusMeters * MetersToCentimeters;
	HearingConfig->SetMaxAge(Config.HearingMemorySeconds);
	DamageConfig->SetMaxAge(DamageSeconds);
	AIPerceptionComponent->ConfigureSense(*SightConfig);
	AIPerceptionComponent->ConfigureSense(*HearingConfig);
	AIPerceptionComponent->ConfigureSense(*DamageConfig);
	AIPerceptionComponent->SetSenseEnabled(UAISense_Sight::StaticClass(), Config.bEnableSight);
	AIPerceptionComponent->SetSenseEnabled(UAISense_Hearing::StaticClass(), Config.bEnableHearing);
	AIPerceptionComponent->SetSenseEnabled(UAISense_Damage::StaticClass(), true);
	AIPerceptionComponent->RequestStimuliListenerUpdate();
}

void ALxAIController::RefreshActivePerceptionMemory()
{
	TArray<AActor*> Actors;
	AIPerceptionComponent->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), Actors);
	for (AActor* Actor : Actors) ReportPerceivedTarget(Actor, ELxAIPerceptionSource::Sight);
	Actors.Reset();
	AIPerceptionComponent->GetCurrentlyPerceivedActors(UAISense_Hearing::StaticClass(), Actors);
	for (AActor* Actor : Actors) ReportPerceivedTarget(Actor, ELxAIPerceptionSource::Hearing);
}

void ALxAIController::PruneTargetMemory()
{
	float DamageSeconds = 0.00f;
	const auto* Settings = GetPerceptionSettings(DamageSeconds);
	if (!Settings) return;
	const FLxAIPerceptionConfig& Config = *Settings;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (auto It = TargetMemory.CreateIterator(); It; ++It)
	{
		FLxAITargetMemoryRecord& Record = It.Value();
		Record.bHasSight &= Config.bEnableSight && (Config.SightMemorySeconds == 0.0f || Now - Record.SightTime <= Config.SightMemorySeconds);
		Record.bHasHearing &= Config.bEnableHearing && (Config.HearingMemorySeconds == 0.0f || Now - Record.HearingTime <= Config.HearingMemorySeconds);
		Record.bHasOther &= Now - Record.OtherTime <= DamageSeconds;
		const auto* Self = GetAICharacter();
		const auto* Target = Record.TargetCharacter.Get();
		if (Self && Target && ALxTacticalSmoke::Obscures(*Self, *Target))
		{
			Record.bHasSight = false;
			Record.bHasHearing &= Now - Record.HearingTime <= 1.00;
			Record.bHasOther &= Now - Record.OtherTime <= 1.00;
		}
		if (!Record.TargetCharacter.IsValid() || (!Record.bHasSight && !Record.bHasHearing && !Record.bHasOther))
		{
			AnalysisSession->ForgetHostileMotion(It.Key());
			DynamicHostileTargets.Remove(It.Key());
			if (DisengagedEnemy == It.Key()) DisengagedEnemy.Reset();
			It.RemoveCurrent();
		}
		else
		{
			SyncHostileMotion(It.Key(), Record.TargetCharacter.Get());
		}
	}
}

ELxAITargetRelation ALxAIController::ResolveTargetRelation(const ALxBaseCharacter* InTarget) const
{
	if (!InTarget) return ELxAITargetRelation::Ignore;
	const ALxAICharacter* Self = GetAICharacter();
	const ELxAITargetRelation Relation = Self ? Self->ResolveBaseTargetRelation(InTarget) : ELxAITargetRelation::Ignore;
	const auto* TargetAI = Cast<ALxAICharacter>(InTarget);
	if (Relation == ELxAITargetRelation::Assist &&
		((Self && Self->GetPartyLeader()) || (TargetAI && TargetAI->GetPartyLeader()))) return Relation;
	return DynamicHostileTargets.Contains(InTarget) ? ELxAITargetRelation::Hostile : Relation;
}

FVector ALxAIController::GetLatestRememberedLocation(const FLxAITargetMemoryRecord& Record) const
{
	if (Record.bHasSight && (!Record.bHasHearing || Record.SightTime >= Record.HearingTime) && (!Record.bHasOther || Record.SightTime >= Record.OtherTime)) return Record.SightLocation;
	if (Record.bHasHearing && (!Record.bHasOther || Record.HearingTime >= Record.OtherTime)) return Record.HearingLocation;
	return Record.OtherLocation;
}

ALxAICharacter* ALxAIController::GetAICharacter() const
{
	return Cast<ALxAICharacter>(GetPawn());
}
