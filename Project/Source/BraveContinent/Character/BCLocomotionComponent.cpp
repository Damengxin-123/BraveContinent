#include "Character/BCLocomotionComponent.h"
#include "Character/BCCharacter.h"
#include "CharacterSystem/BCAttributeSet.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "Character/BCCharacterDefinition.h"
#include "GameFramework/CharacterMovementComponent.h"

UBCLocomotionComponent::UBCLocomotionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UBCLocomotionComponent::Initialize(ABCCharacter* InCharacter, const UBCCharacterDefinition* InDefinition)
{
	if (Character || !InCharacter || !InDefinition) return;
	Character = InCharacter;
	Definition = InDefinition;
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	Movement->MaxWalkSpeed = FMath::Max(0.10f, Definition->RunSpeed) * 100.00f;
	Movement->MaxAcceleration = FMath::Max(0.10f, Definition->Acceleration) * 100.00f;
	Movement->BrakingDecelerationWalking = FMath::Max(0.10f, Definition->Braking) * 100.00f;
	Movement->JumpZVelocity = FMath::Max(0.10f, Definition->JumpSpeed) * 100.00f;
	Movement->AddTickPrerequisiteComponent(this);
}

void UBCLocomotionComponent::SetMoveInput(FVector2D Value)
{
	MoveInput = Value.ContainsNaN() ? FVector2D::ZeroVector : Value.GetClampedToMaxSize(1.00f);
	bWorldInput = false;
}

void UBCLocomotionComponent::SetWorldMoveInput(FVector Direction)
{
	WorldMoveInput = Direction.ContainsNaN() ? FVector::ZeroVector : Direction.GetClampedToMaxSize(1.00f);
	bWorldInput = true;
}

void UBCLocomotionComponent::HandleLookInput(FVector2D Value)
{
	if (!Character || Value.ContainsNaN() || !Character->IsLocallyControlled()) return;
	Character->AddControllerYawInput(Value.X);
	Character->AddControllerPitchInput(Value.Y);
}

void UBCLocomotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Character || !Definition) return;
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	UBCAttributeSet* Attributes = Character->GetAttributes();
	UBCCharacterContentComponent* Content = Character->GetContent();
	if (Attributes->GetStamina() <= KINDA_SMALL_NUMBER) bExhausted = true;
	if (bExhausted && Attributes->GetStaminaRatio() >= 0.20f) bExhausted = false;
	const bool bBlocked = !Content->IsAlive() || Content->HasState(TEXT("State.Rooted")) || Content->HasState(TEXT("State.Stunned"));
	const bool bCanMove = !bBlocked && Character->GetController() && !Character->GetController()->IsMoveInputIgnored();
	const bool bHasIntent = bCanMove && (bWorldInput ? !WorldMoveInput.IsNearlyZero() : !MoveInput.IsNearlyZero());
	if (bBlocked) { ReleaseInput(); Movement->Velocity.X = 0.00f; Movement->Velocity.Y = 0.00f; }
	bSprinting = bHasIntent && bSprintRequested && !bExhausted && Movement->IsMovingOnGround();
	// 站住或顶墙不持续扣体力；请求与实际运动分别判断。
	Attributes->AdvanceResources(DeltaTime, bSprinting && Character->GetVelocity().SizeSquared2D() > 100.00f);
	if (Attributes->GetStamina() <= KINDA_SMALL_NUMBER) { bExhausted = true; bSprinting = false; }
	const float Speed = bSprinting ? Definition->SprintSpeed : (bWalkRequested ? Definition->WalkSpeed : Definition->RunSpeed);
	Movement->MaxWalkSpeed = FMath::Max(0.10f, Speed) * Content->GetAttribute(EBCAttribute::MoveSpeedMultiplier) * 100.00f;
	if (bHasIntent)
	{
		if (bWorldInput) Character->AddMovementInput(WorldMoveInput);
		else
		{
			const FRotator Yaw(0.00f, Character->GetControlRotation().Yaw, 0.00f);
			Character->AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), MoveInput.Y);
			Character->AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), MoveInput.X);
		}
	}
}

void UBCLocomotionComponent::HandleJump(bool bPressed)
{
	if (!Character || !Definition) return;
	if (!bPressed) { Character->StopJumping(); return; }
	if (Character->GetContent()->IsAlive() && !Character->GetContent()->HasState(TEXT("State.Stunned")) && !Character->GetContent()->HasState(TEXT("State.Rooted"))
		&& Character->GetController() && !Character->GetController()->IsMoveInputIgnored()
		&& Character->GetCharacterMovement()->IsMovingOnGround() && Character->CanJump()
		&& Character->GetAttributes()->TrySpendStamina(FMath::Max(0.00f, Definition->JumpCost)))
	{
		Character->Jump();
	}
}

void UBCLocomotionComponent::ReleaseInput()
{
	MoveInput = FVector2D::ZeroVector;
	WorldMoveInput = FVector::ZeroVector;
	bSprintRequested = false;
	bSprinting = false;
	if (Character)
	{
		Character->StopJumping();
		Character->ConsumeMovementInputVector();
	}
}

void UBCLocomotionComponent::FillSnapshot(FBCCharacterSnapshot& Snapshot) const
{
	if (!Character) return;
	Snapshot.SpeedMetersPerSecond = Character->GetVelocity().Size2D() / 100.00f;
	Snapshot.TargetSpeedMetersPerSecond = Character->GetCharacterMovement()->MaxWalkSpeed / 100.00f;
	Snapshot.PositionMeters = Character->GetActorLocation() / 100.00f;
	Snapshot.bExhausted = bExhausted;
	Snapshot.Motion = !Character->GetContent()->IsAlive() ? EBCMotionState::Dead : Character->GetCharacterMovement()->IsFalling() ? EBCMotionState::Falling
		: Snapshot.SpeedMetersPerSecond < 0.05f ? EBCMotionState::Idle
		: bSprinting ? EBCMotionState::Sprinting : bWalkRequested ? EBCMotionState::Walking : EBCMotionState::Running;
}
