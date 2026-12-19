#include "LxManagedControlModules.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreferences.h"

#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"

void ULxManagedLocomotionModule::HandleMoveInput(const FVector2D& InMoveValue)
{
	auto* OwnerCharacter = GetCharacterOwner();
	if (!OwnerCharacter || !OwnerCharacter->GetController() || InMoveValue.ContainsNaN() || InMoveValue.IsNearlyZero())
	{
		return;
	}

	if (!Manager()->IsAlive())
	{
		return;
	}

	// 四个方向分开到达，驾驶组件合并同一帧的输入。驾驶者自身不移动或转身。
	if (const auto* Player = Cast<ALxPlayerCharacter>(OwnerCharacter); Player && Player->GetCompanionComponent()->IsDriving())
	{
		Player->GetCompanionComponent()->AddDriveInput(InMoveValue);
		return;
	}

	const FRotator ControlRotation = OwnerCharacter->GetController()->GetControlRotation();
	const FRotator YawRotation(0.0f, ControlRotation.Yaw, 0.0f);
	const bool bFlying = OwnerCharacter->GetCharacterMovement()->IsFlying();
	const FVector ForwardDirection = FRotationMatrix(bFlying ? ControlRotation : YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector MoveDirection = (ForwardDirection * InMoveValue.Y + RightDirection * InMoveValue.X).GetSafeNormal2D();

	OwnerCharacter->AddMovementInput(ForwardDirection, InMoveValue.Y);
	OwnerCharacter->AddMovementInput(RightDirection, InMoveValue.X);
	if (Manager()->Facing->CanRotateByMoveInput())
	{
		Manager()->Facing->UpdateMoveFacing(MoveDirection, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f);
	}
}

void ULxManagedAirControlModule::HandleJumpInput(const bool bPressed)
{
	auto* OwnerCharacter = GetCharacterOwner();
	if (!OwnerCharacter)
	{
		return;
	}

	if (!Manager()->IsAlive())
	{
		return;
	}

	if (const auto* Player = Cast<ALxPlayerCharacter>(OwnerCharacter); Player && Player->GetCompanionComponent()->IsDriving())
		return;
	if (OwnerCharacter->GetCharacterMovement()->IsFlying()) return;
	if (bPressed)
	{
		PendingJumpStartRemaining = OwnerCharacter->CanJump() ? JumpStartRecognitionDuration : 0.0f;
		OwnerCharacter->Jump();
	}
	else
	{
		OwnerCharacter->StopJumping();
	}
}

void ULxManagedAirControlModule::Advance(float Seconds)
{
	PendingJumpStartRemaining = FMath::Max(0.00f, PendingJumpStartRemaining - Seconds);
}

bool ULxManagedAirControlModule::ConsumeJump()
{
	const bool bStarted = PendingJumpStartRemaining > 0.00f;
	PendingJumpStartRemaining = 0.00f;
	return bStarted;
}

bool ULxManagedNavigationModule::RequestMoveToActor(
	AActor* InTargetActor, const float RadiusMeters, const bool bIncludeCollisionRadii)
{
	auto* OwnerCharacter = GetCharacterOwner();
	if (!Manager()->IsAlive() || !FMath::IsFinite(RadiusMeters) || RadiusMeters < 0.00f) return false;
	const float InAcceptanceRadius = FMath::RoundToFloat(RadiusMeters * 100.00f);
	AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	if (!AIController || !IsValid(InTargetActor))
	{
		return false;
	}
	if (bIncludeCollisionRadii)
	{
		return AIController->MoveToActor(InTargetActor, InAcceptanceRadius, true, true, true, nullptr, true)
			!= EPathFollowingRequestResult::Failed;
	}

	// 近战释放按中心距离判断，寻路也使用同一口径，避免在攻击范围外提前停下。
	FAIMoveRequest Request(InTargetActor);
	Request.SetAcceptanceRadius(InAcceptanceRadius);
	Request.SetReachTestIncludesAgentRadius(false);
	Request.SetReachTestIncludesGoalRadius(false);
	Request.SetCanStrafe(true);
	Request.SetNavigationFilter(AIController->GetDefaultNavigationFilterClass());
	return AIController->MoveTo(Request).Code != EPathFollowingRequestResult::Failed;
}

bool ULxManagedNavigationModule::RequestMoveToLocation(const FVector TargetMeters,
	const float RadiusMeters)
{
	if (TargetMeters.ContainsNaN()) return false;
	const FVector InTargetLocation = (TargetMeters * 100.00).GridSnap(1.00);
	auto* OwnerCharacter = GetCharacterOwner();
	if (!Manager()->IsAlive() || !FMath::IsFinite(RadiusMeters) || RadiusMeters < 0.00f) return false;
	const float InAcceptanceRadius = FMath::RoundToFloat(RadiusMeters * 100.00f);
	AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	if (!AIController)
	{
		return false;
	}
	// 路径点以配置半径判断抵达；不叠加胶囊半径，并将普通目标投射到导航网格。
	return AIController->MoveToLocation(InTargetLocation, InAcceptanceRadius, false, true, true, true, nullptr, true) !=
		EPathFollowingRequestResult::Failed;
}

bool ULxManagedNavigationModule::RequestMoveToLocationDirect(const FVector TargetMeters,
	const float RadiusMeters)
{
	if (TargetMeters.ContainsNaN()) return false;
	const FVector InTargetLocation = (TargetMeters * 100.00).GridSnap(1.00);
	auto* OwnerCharacter = GetCharacterOwner();
	if (!Manager()->IsAlive() || !FMath::IsFinite(RadiusMeters) || RadiusMeters < 0.00f) return false;
	const float InAcceptanceRadius = FMath::RoundToFloat(RadiusMeters * 100.00f);
	AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	if (!AIController) return false;
	return AIController->MoveToLocation(InTargetLocation, InAcceptanceRadius, false, false, false, true, nullptr, true) !=
		EPathFollowingRequestResult::Failed;
}

void ULxManagedNavigationModule::StopActiveMovement()
{
	auto* OwnerCharacter = GetCharacterOwner();
	if (AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr)
	{
		AIController->StopMovement();
	}
	if (OwnerCharacter && OwnerCharacter->GetCharacterMovement())
	{
		OwnerCharacter->GetCharacterMovement()->StopMovementImmediately();
	}
}

bool ULxManagedNavigationModule::IsNavigationMoving() const
{
	const auto* OwnerCharacter = GetCharacterOwner();
	const AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	return AIController && AIController->GetMoveStatus() == EPathFollowingStatus::Moving;
}

void ULxManagedFacingModule::HandleLookInput(const FVector2D& InLookValue)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || !OwnerCharacter->GetController() || InLookValue.ContainsNaN())
	{
		return;
	}
	const ULxMenuPreferences* Preferences = GetDefault<ULxMenuPreferences>();
	const float Sensitivity = OwnerCharacter->IsPlayerControlled() ? Preferences->LookSensitivity : 1.f;
	const float VerticalDirection = OwnerCharacter->IsPlayerControlled() && Preferences->bInvertLookY ? -1.f : 1.f;
	OwnerCharacter->AddControllerYawInput(InLookValue.X * Sensitivity);
	OwnerCharacter->AddControllerPitchInput(InLookValue.Y * Sensitivity * VerticalDirection);
}

void ULxManagedFacingModule::AddFacingControlRequest()
{
	FacingControlRequestCount = FMath::Max(0, FacingControlRequestCount) + 1;
	FacingControlHoldRemaining = 0.0f;
	SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, true);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		Manager()->ServerAddFacingControlRequest();
	}
}

void ULxManagedFacingModule::RemoveFacingControlRequest(const float InHoldDuration)
{
	if (!FMath::IsFinite(InHoldDuration)) return;
	FacingControlRequestCount = FMath::Max(0, FacingControlRequestCount - 1);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		Manager()->ServerRemoveFacingControlRequest(InHoldDuration);
	}
	if (FacingControlRequestCount > 0)
	{
		return;
	}
	FacingControlHoldRemaining = FMath::Max(0.0f,
		InHoldDuration >= 0.0f ? InHoldDuration : DefaultFacingControlHoldDuration);
	if (FacingControlHoldRemaining <= 0.0f)
	{
		SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, false);
	}
}

void ULxManagedFacingModule::RefreshFacingControl(const float InHoldDuration)
{
	if (!FMath::IsFinite(InHoldDuration)) return;
	const float HoldDuration = FMath::Max(0.0f,
		InHoldDuration >= 0.0f ? InHoldDuration : DefaultFacingControlHoldDuration);
	FacingControlHoldRemaining = FMath::Max(FacingControlHoldRemaining, HoldDuration);
	SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, true);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		Manager()->ServerRefreshFacingControl(InHoldDuration);
	}
}

void ULxManagedFacingModule::SetDesiredFacingDirection(FVector InWorldDirection)
{
	if (InWorldDirection.ContainsNaN()) return;
	InWorldDirection.Z = 0.00f;
	if (!InWorldDirection.IsNearlyZero())
	{
		DesiredFacingDirection = InWorldDirection.GetSafeNormal();
	}
}

FVector ULxManagedFacingModule::GetAttackFacingDirection() const
{
	const auto* Character = GetCharacterOwner();
	const auto* Player = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (Player) return FRotator(0.0, Player->GetControlRotation().Yaw, 0.0).Vector();
	return Character ? Character->GetActorForwardVector() : FVector::ForwardVector;
}

bool ULxManagedFacingModule::IsFacingControlActive() const
{
	return FacingControlRequestCount > 0 || FacingControlHoldRemaining > 0.0f ||
		HasBehaviorState(LxTag_CharacterState_Combat_CombatFacing);
}

void ULxManagedFacingModule::AddMoveRotationLock()
{
	MoveRotationLockCount = FMath::Max(0, MoveRotationLockCount) + 1;
}

void ULxManagedFacingModule::RemoveMoveRotationLock()
{
	MoveRotationLockCount = FMath::Max(0, MoveRotationLockCount - 1);
}

bool ULxManagedFacingModule::CanRotateByMoveInput() const
{
	const auto* Equipment = Transaction();
	return !(Equipment && Equipment->IsDrawingBow()) && !bAttackMotionActive && !HasBehaviorState(LxTag_CharacterState_Combat_Aiming)
		&& MoveRotationLockCount <= 0 && !IsFacingControlActive();
}

void ULxManagedFacingModule::Advance(float DeltaTime)
{
	CacheOwnerCharacter();
	const auto* AI = OwnerCharacter ? Cast<ALxAIController>(OwnerCharacter->GetController()) : nullptr;
	if (AI && AI->IsDriveBehaviorPaused()) return;
	UpdateAIRotationOwnership();
	UpdateFacingControl(DeltaTime);
	if (bOwnsAIRotation && CanRotateByMoveInput() && OwnerCharacter->GetVelocity().SizeSquared2D() > FMath::Square(5.00f))
		UpdateMoveFacing(OwnerCharacter->GetVelocity().GetSafeNormal2D(), DeltaTime);
}

void ULxManagedFacingModule::Shutdown()
{
	if (bOwnsAIRotation) UpdateAIRotationOwnership();
	MoveRotationLockCount = FacingControlRequestCount = 0;
	FacingControlHoldRemaining = 0.00f;
	DesiredFacingDirection = FVector::ZeroVector;
	bAttackMotionActive = false;
	SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, false);
	OwnerCharacter = nullptr;
}

void ULxManagedFacingModule::OnAttackChanged(bool bAttacking)
{
	bAttackMotionActive = bAttacking;
	CacheOwnerCharacter();
	if (!OwnerCharacter || !Cast<APlayerController>(OwnerCharacter->GetController())) return;
	if (bAttacking) UpdateFacingControl(0.00f);
	else DesiredFacingDirection = OwnerCharacter->GetActorForwardVector();
}

bool ULxManagedFacingModule::HasBehaviorState(FGameplayTag Tag) const
{
	const auto* Data = Transaction();
	return Data && Data->HasBehaviorState(Tag);
}

void ULxManagedFacingModule::SetBehaviorStateActive(FGameplayTag Tag, bool bActive)
{
	if (auto* Data = Transaction()) Data->ReportControlState(Tag, bActive);
}

void ULxManagedFacingModule::CacheOwnerCharacter()
{
	if (!OwnerCharacter)
	{
		OwnerCharacter = GetCharacterOwner();
	}
}

void ULxManagedFacingModule::UpdateAIRotationOwnership()
{
	CacheOwnerCharacter();
	if (!OwnerCharacter) return;
	UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement();
	if (!Movement) return;
	const bool bAIControlled = Manager()->bInitialized && OwnerCharacter->HasAuthority() && Cast<AAIController>(OwnerCharacter->GetController()) != nullptr;
	if (bAIControlled)
	{
		if (!bOwnsAIRotation)
		{
			bSavedUseControllerRotationYaw = OwnerCharacter->bUseControllerRotationYaw;
			bSavedOrientRotationToMovement = Movement->bOrientRotationToMovement;
			bSavedUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
			bOwnsAIRotation = true;
		}
		OwnerCharacter->bUseControllerRotationYaw = false;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
	}
	else if (bOwnsAIRotation)
	{
		OwnerCharacter->bUseControllerRotationYaw = bSavedUseControllerRotationYaw;
		Movement->bOrientRotationToMovement = bSavedOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
		bOwnsAIRotation = false;
	}
}

void ULxManagedFacingModule::UpdateFacingControl(const float DeltaTime)
{
	if (FacingControlRequestCount <= 0 && FacingControlHoldRemaining > 0.0f)
	{
		FacingControlHoldRemaining = FMath::Max(0.0f, FacingControlHoldRemaining - DeltaTime);
		if (FacingControlHoldRemaining <= 0.0f)
		{
			SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, false);
		}
	}

	CacheOwnerCharacter();
	if (!OwnerCharacter || (!OwnerCharacter->HasAuthority() && !OwnerCharacter->IsLocallyControlled()))
	{
		return;
	}
	if (const auto* Player = Cast<ALxPlayerCharacter>(OwnerCharacter);
		Player && (Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsResting() || Player->GetCompanionComponent()->IsDriving()))
		return;
	const auto* Equipment = Transaction();
	const bool bFollowCamera = Cast<APlayerController>(OwnerCharacter->GetController())
		&& ((Equipment && Equipment->IsDrawingBow()) || bAttackMotionActive || HasBehaviorState(LxTag_CharacterState_Combat_Attacking)
			|| HasBehaviorState(LxTag_CharacterState_Combat_Aiming));
	if (bFollowCamera) DesiredFacingDirection = GetAttackFacingDirection();
	else if (!IsFacingControlActive() || DesiredFacingDirection.IsNearlyZero()) return;

	const FRotator TargetRotation(0.0f, DesiredFacingDirection.Rotation().Yaw, 0.0f);
	const FRotator CurrentRotation = OwnerCharacter->GetActorRotation();
	const FRotator NewRotation = bFollowCamera ? TargetRotation
		: FMath::RInterpTo(CurrentRotation, TargetRotation, DeltaTime, BehaviorFacingTurnSpeed);
	if (CurrentRotation.Equals(NewRotation, 0.01f)) return;
	OwnerCharacter->SetActorRotation(NewRotation);
	if (!OwnerCharacter->HasAuthority()) Manager()->ServerMotionYaw(NewRotation.Yaw);
}

void ULxManagedFacingModule::UpdateMoveFacing(const FVector& InMoveDirection, const float DeltaTime)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || InMoveDirection.IsNearlyZero())
	{
		return;
	}
	const FRotator TargetRotation(0.0f, InMoveDirection.Rotation().Yaw, 0.0f);
	const FRotator NewRotation = FMath::RInterpTo(
		OwnerCharacter->GetActorRotation(), TargetRotation, DeltaTime, MoveTurnSpeed);
	OwnerCharacter->SetActorRotation(NewRotation);
	if (!OwnerCharacter->HasAuthority()) Manager()->ServerMotionYaw(NewRotation.Yaw);
}
