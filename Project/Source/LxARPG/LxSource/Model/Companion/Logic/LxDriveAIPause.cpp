#include "LxDriveAIPause.h"

#include "BrainComponent.h"
#include "GameFramework/Pawn.h"
#include "Navigation/PathFollowingComponent.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"

void FLxDriveAIPause::Pause(AActor* DrivenActor)
{
	APawn* Pawn = Cast<APawn>(DrivenActor);
	AAIController* AI = IsValid(Pawn) && Pawn->HasAuthority() ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	if (Controller.Get() != AI || DrivenPawn.Get() != Pawn)
	{
		Resume();
		if (!IsValid(AI)) return;
		Controller = AI;
		DrivenPawn = Pawn;
		// 控制器仍持有角色，但不能用原来的注视目标覆盖驾驶朝向。
		bRestoreControllerTick = AI->IsActorTickEnabled();
		if (bRestoreControllerTick) AI->SetActorTickEnabled(false);
	}
	if (!IsValid(AI)) return;
	if (auto* LxAI = Cast<ALxAIController>(AI)) LxAI->SetDriveBehaviorPaused(true);
	if (UBrainComponent* Current = AI->GetBrainComponent(); Current && Current->IsRunning() && !Current->IsPaused())
	{
		Brain = Current;
		Current->PauseLogic(TEXT("驾驶"));
	}
	if (UPathFollowingComponent* Current = AI->GetPathFollowingComponent();
		Current && Current->GetStatus() != EPathFollowingStatus::Idle && Current->GetStatus() != EPathFollowingStatus::Paused)
	{
		Path = Current;
		MoveId = Current->GetCurrentRequestId();
		Current->PauseMove(MoveId);
	}
}

void FLxDriveAIPause::Resume()
{
	if (AAIController* AI = Controller.Get())
	{
		if (bRestoreControllerTick) AI->SetActorTickEnabled(true);
		if (DrivenPawn.IsValid() && AI->GetPawn() == DrivenPawn.Get())
		{
			if (Path.IsValid() && Path.Get() == AI->GetPathFollowingComponent() &&
				Path->GetStatus() == EPathFollowingStatus::Paused && MoveId.IsEquivalent(Path->GetCurrentRequestId()))
				Path->ResumeMove(MoveId);
			if (Brain.IsValid() && Brain.Get() == AI->GetBrainComponent() && Brain->IsPaused())
				Brain->ResumeLogic(TEXT("结束驾驶"));
			if (auto* LxAI = Cast<ALxAIController>(AI)) LxAI->SetDriveBehaviorPaused(false);
		}
	}
	*this = FLxDriveAIPause{};
}
