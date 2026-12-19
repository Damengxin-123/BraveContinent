#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedAttackModules.h"
#include "LxMotionStateModule.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxManagedControlModules.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedMovementModules.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "Engine/World.h"

void ULxCharacterDataTransactionComponent::BeginPlay()
{
	Super::BeginPlay();
	BindPresentationEvents();
}

void ULxCharacterDataTransactionComponent::SetBehaviorMotion(ELxCharacterMotionType InMotionType)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->SetBehaviorMotion(InMotionType);
}

ELxCharacterMotionType ULxCharacterDataTransactionComponent::GetCurrentMotionType() const
{
	auto* M = ResolveMovement();
	return M ? M->Behavior->GetCurrentMotionType() : ELxCharacterMotionType::None;
}

ELxCharacterMotionType ULxCharacterDataTransactionComponent::GetRequestedBehaviorMotionType() const
{
	auto* M = ResolveMovement();
	return M ? M->Behavior->GetRequestedBehaviorMotionType() : ELxCharacterMotionType::None;
}

void ULxCharacterDataTransactionComponent::HandleMoveInput(const FVector2D& InMoveValue)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Locomotion->HandleMoveInput(InMoveValue);
}

void ULxCharacterDataTransactionComponent::HandleJumpInput(bool bPressed)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Air->HandleJumpInput(bPressed);
}

void ULxCharacterDataTransactionComponent::HandleLookInput(const FVector2D& InLookValue)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->HandleLookInput(InLookValue);
}

bool ULxCharacterDataTransactionComponent::RequestMoveToActor(AActor* InTargetActor, float InAcceptanceRadius, bool bIncludeCollisionRadii)
{
	auto* M = ResolveMovementControl();
	if (!M) return false;
	M->BaseComponentInitialize();
	return M->Navigation->RequestMoveToActor(InTargetActor, InAcceptanceRadius, bIncludeCollisionRadii);
}

bool ULxCharacterDataTransactionComponent::RequestMoveToLocation(FVector InTargetLocation, float InAcceptanceRadius)
{
	auto* M = ResolveMovementControl();
	if (!M) return false;
	M->BaseComponentInitialize();
	return M->Navigation->RequestMoveToLocation(InTargetLocation, InAcceptanceRadius);
}

bool ULxCharacterDataTransactionComponent::RequestMoveToLocationDirect(FVector InTargetLocation, float InAcceptanceRadius)
{
	auto* M = ResolveMovementControl();
	if (!M) return false;
	M->BaseComponentInitialize();
	return M->Navigation->RequestMoveToLocationDirect(InTargetLocation, InAcceptanceRadius);
}

void ULxCharacterDataTransactionComponent::StopActiveMovement()
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Navigation->StopActiveMovement();
}

bool ULxCharacterDataTransactionComponent::IsNavigationMoving() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Navigation->IsNavigationMoving() : false;
}

void ULxCharacterDataTransactionComponent::AddBehaviorState(FGameplayTag InBehaviorStateTag)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->AddBehaviorState(InBehaviorStateTag);
}

void ULxCharacterDataTransactionComponent::RemoveBehaviorState(FGameplayTag InBehaviorStateTag)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->RemoveBehaviorState(InBehaviorStateTag);
}

bool ULxCharacterDataTransactionComponent::HasBehaviorState(FGameplayTag InBehaviorStateTag) const
{
	auto* M = ResolveMovement();
	return M ? M->Behavior->HasBehaviorState(InBehaviorStateTag) : false;
}

FGameplayTagContainer ULxCharacterDataTransactionComponent::GetActiveBehaviorStateTags() const
{
	auto* M = ResolveMovement();
	return M ? M->Behavior->GetActiveBehaviorStateTags() : FGameplayTagContainer();
}

bool ULxCharacterDataTransactionComponent::IsCombatStanceActive() const
{
	auto* M = ResolveMovement();
	return M ? M->Behavior->IsCombatStanceActive() : false;
}

void ULxCharacterDataTransactionComponent::SetAICombatEngaged(bool bEngaged)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->SetAICombatEngaged(bEngaged);
}

void ULxCharacterDataTransactionComponent::SetInstantWeaponStance(bool bOverride, bool bActive)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->SetInstantWeaponStance(bOverride ? TOptional<bool>(bActive) : TOptional<bool>());
}

void ULxCharacterDataTransactionComponent::AddFacingControlRequest()
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->AddFacingControlRequest();
}

void ULxCharacterDataTransactionComponent::RemoveFacingControlRequest(float InHoldDuration)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->RemoveFacingControlRequest(InHoldDuration);
}

void ULxCharacterDataTransactionComponent::RefreshFacingControl(float InHoldDuration)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->RefreshFacingControl(InHoldDuration);
}

void ULxCharacterDataTransactionComponent::SetDesiredFacingDirection(FVector InWorldDirection)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->SetDesiredFacingDirection(InWorldDirection);
}

FVector ULxCharacterDataTransactionComponent::GetAttackFacingDirection() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Facing->GetAttackFacingDirection() : FVector::ZeroVector;
}

bool ULxCharacterDataTransactionComponent::IsFacingControlActive() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Facing->IsFacingControlActive() : false;
}

void ULxCharacterDataTransactionComponent::AddMoveRotationLock()
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->AddMoveRotationLock();
}

void ULxCharacterDataTransactionComponent::RemoveMoveRotationLock()
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Facing->RemoveMoveRotationLock();
}

bool ULxCharacterDataTransactionComponent::CanRotateByMoveInput() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Facing->CanRotateByMoveInput() : false;
}

void ULxCharacterDataTransactionComponent::RefreshBaseBehaviorState()
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->RefreshBaseBehaviorState();
}

void ULxCharacterDataTransactionComponent::SendBaseAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->SendBaseAnimationMotionSignal(InMotionSignal);
}

void ULxCharacterDataTransactionComponent::SendActionAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	if (M->ManagedMotionId.IsValid()) return;
	M->Behavior->SendActionAnimationMotionSignal(InMotionSignal);
}

void ULxCharacterDataTransactionComponent::ResendCurrentBaseAnimationMotionSignal()
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->ResendCurrentBaseAnimationMotionSignal();
}

FLxCharacterMotionSignal ULxCharacterDataTransactionComponent::GetCurrentBaseMotionSignal() const
{
	auto* M = ResolveMovement();
	const auto* S = M ? M->States->Current(false) : nullptr;
	return S ? S->Signal : FLxCharacterMotionSignal();
}

FLxCharacterMotionSignal ULxCharacterDataTransactionComponent::GetCurrentActionMotionSignal() const
{
	auto* M = ResolveMovement();
	const auto* S = M ? M->States->Current(true) : nullptr;
	return S ? S->Signal : FLxCharacterMotionSignal();
}

bool ULxCharacterDataTransactionComponent::SetMovementConfig(const FLxAIMovementConfig& InConfig)
{
	auto* M = ResolveMovementControl();
	if (!M) return false;
	M->BaseComponentInitialize();
	return M->Locomotion->SetMovementConfig(InConfig);
}

FLxAIMovementConfig ULxCharacterDataTransactionComponent::GetMovementConfig() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->MovementConfig : FLxAIMovementConfig();
}

float ULxCharacterDataTransactionComponent::GetMovementSpeedMultiplier() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->GetMovementSpeedMultiplier() : 1.00f;
}

float ULxCharacterDataTransactionComponent::GetHighSpeedThreshold() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->GetHighSpeedThreshold() : 0.00f;
}

void ULxCharacterDataTransactionComponent::SetSprintRequested(bool bRequested)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Locomotion->SetSprintRequested(bRequested);
}

bool ULxCharacterDataTransactionComponent::IsSprintRequested() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->IsSprintRequested() : false;
}

void ULxCharacterDataTransactionComponent::RefreshRuntimeBodyNavigation()
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Locomotion->RefreshRuntimeBodyNavigation();
}

FVector ULxCharacterDataTransactionComponent::GetRuntimeMeshBoundsSize() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->GetRuntimeMeshBoundsSize() : FVector::ZeroVector;
}

float ULxCharacterDataTransactionComponent::GetRuntimeNavigationAgentRadius() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->GetRuntimeNavigationAgentRadius() : 0.00f;
}

float ULxCharacterDataTransactionComponent::GetRuntimeNavigationAgentHeight() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Locomotion->GetRuntimeNavigationAgentHeight() : 0.00f;
}

bool ULxCharacterDataTransactionComponent::TryStartFlight(const FLxCharacterFlightConfig& Config, UObject* Source)
{
	auto* M = ResolveMovementControl();
	if (!M) return false;
	M->BaseComponentInitialize();
	return M->Flight->StartFlight(Config, Source);
}

void ULxCharacterDataTransactionComponent::StopFlight(UObject* Source)
{
	auto* M = ResolveMovementControl();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Flight->StopFlight(Source);
}

bool ULxCharacterDataTransactionComponent::IsFlying() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Flight->IsFlying() : false;
}

bool ULxCharacterDataTransactionComponent::IsFlightOwnedBy(UObject* Source) const
{
	auto* M = ResolveMovementControl();
	return M ? M->Flight->IsOwnedBy(Source) : false;
}

FLxCharacterFlightState ULxCharacterDataTransactionComponent::GetFlightState() const
{
	auto* M = ResolveMovementControl();
	return M ? M->Flight->FlightState : FLxCharacterFlightState();
}

void ULxCharacterDataTransactionComponent::ReceiveBaseMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Behavior->SendBaseAnimationMotionSignal(InMotionSignal);
}

void ULxCharacterDataTransactionComponent::ReceiveActionMotionSignal(const FLxCharacterMotionSignal& InMotionSignal)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	if (M->ManagedMotionId.IsValid()) return;
	M->Behavior->SendActionAnimationMotionSignal(InMotionSignal);
}

void ULxCharacterDataTransactionComponent::SetSkillActionPoseHeld(bool bHeld)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	if (M->ManagedMotionId.IsValid())
	{
		if (GetOwner()->HasAuthority()) M->HoldManagedMotion(M->ManagedMotionId, bHeld);
		return;
	}
	M->States->Hold(bHeld);
}

FLxCharacterAnimationSignal ULxCharacterDataTransactionComponent::GetCurrentBaseAnimationSignal() const
{
	auto* M = ResolveMovement();
	return M ? M->Animation->GetCurrentBaseAnimationSignal() : FLxCharacterAnimationSignal();
}

FLxCharacterAnimationSignal ULxCharacterDataTransactionComponent::GetCurrentActionAnimationSignal() const
{
	auto* M = ResolveMovement();
	return M ? M->Animation->GetCurrentActionAnimationSignal() : FLxCharacterAnimationSignal();
}

FGameplayTagContainer ULxCharacterDataTransactionComponent::GetCurrentBehaviorStateTags() const
{
	auto* M = ResolveMovement();
	return M ? M->Animation->GetCurrentBehaviorStateTags() : FGameplayTagContainer();
}

ULxMotionSet* ULxCharacterDataTransactionComponent::GetActiveMotionSet() const
{
	auto* M = ResolveMovement();
	return M ? M->Animation->GetActiveMotionSet() : nullptr;
}

FLxCharacterAnimationSignal ULxCharacterDataTransactionComponent::ConvertMotionSignalToAnimationSignal(const FLxCharacterMotionSignal& InMotionSignal) const
{
	auto* M = ResolveMovement();
	return M ? M->Animation->ConvertMotionSignalToAnimationSignal(InMotionSignal) : FLxCharacterAnimationSignal();
}

void ULxCharacterDataTransactionComponent::NotifyAnimationEvent(const FLxCharacterAnimationEvent& Event)
{
	auto* M = ResolveMovement();
	if (!M) return;
	M->BaseComponentInitialize();
	M->Animation->HandleAnimationEvent(Event);
}

void ULxCharacterDataTransactionComponent::ApplyLifeMovement(bool bAlive)
{
	if (auto* M = ResolveMovementControl()) M->ApplyLifeMovement(bAlive);
}

ULxCharacterMovementControlComponent* ULxCharacterDataTransactionComponent::ResolveMovementControl() const
{
	const auto* Entry = Features.Find(ELxCharacterFeature::MovementControl);
	return Entry ? Cast<ULxCharacterMovementControlComponent>(Entry->Get()) : nullptr;
}

float ULxCharacterDataTransactionComponent::GetActionMovementFactor() const
{
	auto* Visual = ResolveMovement();
	return Visual ? Visual->Behavior->GetMovementSpeedMultiplier() : 1.00f;
}

ELxCharacterMotionType ULxCharacterDataTransactionComponent::ResolveGait(float Speed) const
{
	if (auto* Control = ResolveMovementControl()) return Control->Locomotion->ResolveGroundMotionType(Speed);
	return ELxCharacterMotionType::Move;
}

bool ULxCharacterDataTransactionComponent::ConsumeJumpStart()
{
	auto* Control = ResolveMovementControl();
	return Control && Control->Air->ConsumeJump();
}

void ULxCharacterDataTransactionComponent::RefreshPhysicalSpeed()
{
	if (auto* Control = ResolveMovementControl()) Control->RefreshSpeed();
}

void ULxCharacterDataTransactionComponent::ReportAttackFacing(bool bActive)
{
	if (auto* Control = ResolveMovementControl()) Control->Facing->OnAttackChanged(bActive);
}

void ULxCharacterDataTransactionComponent::ReportControlState(FGameplayTag Tag, bool bActive)
{
	if (auto* Visual = ResolveMovement(); Visual && Visual->bInitialized)
		Visual->Behavior->SetBehaviorStateActive(Tag, bActive);
}

bool ULxCharacterDataTransactionComponent::LaunchByVelocity(FVector VelocityMetersPerSecond, bool bOverrideXY, bool bOverrideZ)
{
	auto* Control = ResolveMovementControl();
	return Control && Control->Displacement->Launch(VelocityMetersPerSecond, bOverrideXY, bOverrideZ);
}

bool ULxCharacterDataTransactionComponent::PerformDodge(FVector Direction, FVector Facing, float Seconds, float Meters, bool bSide)
{
	auto* Control = ResolveMovementControl();
	if (!Control || !ResolveMovement()) return false;
	Control->BaseComponentInitialize();
	return Control->Displacement->Move(Direction, Facing, Seconds, Meters, bSide);
}

void ULxCharacterDataTransactionComponent::StopDodge()
{
	if (auto* Control = ResolveMovementControl()) Control->Displacement->Stop();
}

bool ULxCharacterDataTransactionComponent::AllowsAnimationRootMotion() const
{
	const auto* Control = ResolveMovementControl();
	return Control && Control->bInitialized && Control->Displacement->AllowsAnimationRoot();
}

void ULxCharacterDataTransactionComponent::PresentCombatAction(const FLxCombatActionSnapshot& Snapshot)
{
	if (auto* M = ResolveMovement())
	{
		M->RefreshPostures();
		M->CombatMotion->Present(Snapshot);
	}
	RefreshPhysicalSpeed();
}
