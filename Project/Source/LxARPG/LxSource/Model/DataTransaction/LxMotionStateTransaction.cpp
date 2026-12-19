#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedMovementModules.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxMotionStateModule.h"

FGuid ULxCharacterDataTransactionComponent::RequestMotionState(const FLxMotionStateRequest& Request)
{
	auto* M = ResolveMovement();
	if (!M) return {};
	M->BaseComponentInitialize();
	return M->bInitialized ? M->States->Request(Request) : FGuid();
}

bool ULxCharacterDataTransactionComponent::EndMotionState(FGuid Id)
{
	auto* M = ResolveMovement();
	return M && M->States->Remove(Id, NAME_None, false) > 0;
}

bool ULxCharacterDataTransactionComponent::InterruptMotionState(FGuid Id)
{
	auto* M = ResolveMovement();
	return M && M->States->Remove(Id, NAME_None, true) > 0;
}

int32 ULxCharacterDataTransactionComponent::RemoveMotionStatesFromSource(FName Source)
{
	auto* M = ResolveMovement();
	return M ? M->States->Remove({}, Source, false) : 0;
}

bool ULxCharacterDataTransactionComponent::SetMotionPhase(FGuid Id, ELxMotionPhase Phase)
{
	auto* M = ResolveMovement();
	return M && M->States->SetPhase(Id, Phase);
}

TArray<FLxMotionState> ULxCharacterDataTransactionComponent::GetMotionStates(bool bIncludeSuppressed) const
{
	TArray<FLxMotionState> Results;
	if (const auto* M = ResolveMovement()) M->States->Snapshot(Results, bIncludeSuppressed);
	return Results;
}

bool ULxCharacterDataTransactionComponent::HasMotionState(FGameplayTag Tag) const
{
	const auto* M = ResolveMovement();
	return M && Tag.IsValid() && M->States->Tags().HasTag(Tag);
}

FGameplayTag ULxCharacterDataTransactionComponent::GetMotionTag(ELxCharacterMotionType Motion) const
{
	return LxMotionRules::Tag(Motion);
}

bool ULxCharacterDataTransactionComponent::GetBaseMotionState(FLxMotionState& OutState) const
{
	const auto* M = ResolveMovement();
	const auto* Current = M ? M->States->Current(false) : nullptr;
	OutState = Current ? *Current : FLxMotionState();
	return Current != nullptr;
}

bool ULxCharacterDataTransactionComponent::GetActionMotionState(FLxMotionState& OutState) const
{
	const auto* M = ResolveMovement();
	const auto* Current = M ? M->States->Current(true) : nullptr;
	OutState = Current ? *Current : FLxMotionState();
	return Current != nullptr;
}

float ULxCharacterDataTransactionComponent::GetMotionElapsed(FGuid Id) const
{
	const auto* M = ResolveMovement();
	return M ? M->States->Elapsed(Id) : 0.00f;
}

FLxMotionPlayback ULxCharacterDataTransactionComponent::GetBasePlayback() const
{
	const auto* M = ResolveMovement();
	return M ? M->Animation->Plan(false) : FLxMotionPlayback();
}

FLxMotionPlayback ULxCharacterDataTransactionComponent::GetActionPlayback() const
{
	const auto* M = ResolveMovement();
	return M ? M->Animation->Plan(true) : FLxMotionPlayback();
}

bool ULxCharacterDataTransactionComponent::SetMotionRateScale(FGuid Id, float Scale)
{
	auto* M = ResolveMovement();
	return M && M->States->SetPlayback(Id, Scale, false);
}

bool ULxCharacterDataTransactionComponent::SetMotionProgress(FGuid Id, float Progress)
{
	auto* M = ResolveMovement();
	return M && M->States->SetPlayback(Id, Progress, true);
}

FLxMotionPlayback ULxCharacterDataTransactionComponent::GetPosturePlayback() const
{
	const auto* M = ResolveMovement();
	return M ? M->Animation->Posture() : FLxMotionPlayback();
}

float ULxCharacterDataTransactionComponent::GetActionProgress() const
{
	const auto* Motion = ResolveMovement();
	return Motion ? Motion->Events->Progress() : 0.00f;
}
