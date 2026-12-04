#include "LxCharacterBehaviorControlComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreferences.h"

#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"

namespace
{
	/** 瞄准、蓄力和持续释放等状态在没有新动画时也要保留战斗架势。 */
	bool KeepsCombatStance(const FGameplayTag& Tag)
	{
		return Tag == LxTag_CharacterState_Combat_Aiming || Tag == LxTag_CharacterState_Combat_Casting
			|| Tag == LxTag_CharacterState_Combat_Charging || Tag == LxTag_CharacterState_Combat_Sustaining
			|| Tag == LxTag_CharacterState_Combat_Attacking || Tag == LxTag_CharacterState_Combat_Blocking;
	}

	/** 战斗动作与基础步态并行，后撤和跳跃可以沿用当前架势。 */
	bool IsCombatStanceMotion(ELxCharacterMotionType Motion)
	{
		switch (Motion)
		{
		case ELxCharacterMotionType::Skill:
		case ELxCharacterMotionType::Defend:
		case ELxCharacterMotionType::Hurt:
			return true;
		default:
			return LxCharacterMotion::IsAttack(Motion);
		}
	}
}

ULxCharacterBehaviorControlComponent::ULxCharacterBehaviorControlComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void ULxCharacterBehaviorControlComponent::BaseComponentInitialize()
{
	CacheOwnerCharacter();
	if (!OwnerCharacter)
	{
		return;
	}

	if (const UCharacterMovementComponent* MovementComponent = OwnerCharacter->GetCharacterMovement())
	{
		bWasFalling = MovementComponent->IsFalling();
	}
	RefreshBaseBehaviorState();
}

void ULxCharacterBehaviorControlComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
}

void ULxCharacterBehaviorControlComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PendingJumpStartRemaining = FMath::Max(0.0f, PendingJumpStartRemaining - DeltaTime);
	// 驾驶时保留座位设置的转向模式，避免载具倒车时 AI 掉头。
	const auto* AI = OwnerCharacter ? Cast<ALxAIController>(OwnerCharacter->GetController()) : nullptr;
	const bool bDriven = AI && AI->IsDriveBehaviorPaused();
	if (!bDriven)
	{
		UpdateAIRotationOwnership();
		UpdateFacingControl(DeltaTime);
	}
	UpdateCombatStance(DeltaTime);
	if (!bDriven && bOwnsAIRotation && CanRotateByMoveInput() && OwnerCharacter->GetVelocity().SizeSquared2D() > FMath::Square(5.0f))
		UpdateMoveFacing(OwnerCharacter->GetVelocity().GetSafeNormal2D(), DeltaTime);

	BehaviorSampleAccumulator += DeltaTime;
	if (BehaviorSampleInterval <= 0.0f || BehaviorSampleAccumulator >= BehaviorSampleInterval)
	{
		BehaviorSampleAccumulator = 0.0f;
		RefreshBaseBehaviorState();
	}
}

void ULxCharacterBehaviorControlComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterBehaviorControlComponent, ActiveBehaviorStateTags);
	DOREPLIFETIME(ULxCharacterBehaviorControlComponent, BehaviorMotionType);
	DOREPLIFETIME(ULxCharacterBehaviorControlComponent, bCombatStanceActive);
}

void ULxCharacterBehaviorControlComponent::SetBehaviorMotion(ELxCharacterMotionType InMotionType)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || !OwnerCharacter->HasAuthority()) return;
	BehaviorMotionType = InMotionType;
	OnRep_MovementSpeedMultiplier();
}

ELxCharacterMotionType ULxCharacterBehaviorControlComponent::GetCurrentMotionType() const
{
	return BehaviorMotionType != ELxCharacterMotionType::None ? BehaviorMotionType : LastBaseAnimationSignal.MotionType;
}

float ULxCharacterBehaviorControlComponent::GetMovementSpeedMultiplier() const
{
	// 蓄力、释放和维持共用一次减速，状态重叠时也不会重复乘算。
	const bool bCasting = HasBehaviorState(LxTag_CharacterState_Combat_Casting)
		|| HasBehaviorState(LxTag_CharacterState_Combat_Charging)
		|| HasBehaviorState(LxTag_CharacterState_Combat_Sustaining);
	const bool bAttacking = bAttackMotionActive || HasBehaviorState(LxTag_CharacterState_Combat_Attacking);
	const auto* Equipment = OwnerCharacter ? OwnerCharacter->FindComponentByClass<ULxEquipmentVisualComponent>() : nullptr;
	const bool bBow = Equipment && Equipment->HasBow();
	const bool bBowHeld = bBow && (Equipment->IsDrawingBow() || HasBehaviorState(LxTag_CharacterState_Combat_Aiming));
	const bool bBowRelease = bBow && LastActionMotionSignal.MotionType == ELxCharacterMotionType::RangedAttack;
	const float AttackRate = bAttacking && !bBowRelease ? AttackMovementSpeedMultiplier : 1.00f;
	// 近战普攻也会占用释放模块，同时命中两种限制时仅取较慢的倍率。
	return (bCasting || bBowHeld) ? FMath::Min(0.50f, AttackRate) : AttackRate;
}

void ULxCharacterBehaviorControlComponent::OnRep_MovementSpeedMultiplier()
{
	CacheOwnerCharacter();
	if (OwnerCharacter && OwnerCharacter->GetCharacterAttributeComponent())
		OwnerCharacter->GetCharacterAttributeComponent()->RefreshCharacterMovementSpeed();
}

void ULxCharacterBehaviorControlComponent::HandleMoveInput(const FVector2D& InMoveValue)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || !OwnerCharacter->Controller || InMoveValue.IsNearlyZero())
	{
		return;
	}

	const ULxCharacterAttributeComponent* SpecialAttributeComponent =
		OwnerCharacter->GetCharacterSpecialAttributeComponent();
	if (SpecialAttributeComponent && !SpecialAttributeComponent->IsCharacterAlive())
	{
		return;
	}

	// 四个方向分开到达，驾驶组件合并同一帧的输入。驾驶者自身不移动或转身。
	if (const auto* Player = Cast<ALxPlayerCharacter>(OwnerCharacter); Player && Player->GetCompanionComponent()->IsDriving())
	{
		Player->GetCompanionComponent()->AddDriveInput(InMoveValue);
		return;
	}

	const FRotator ControlRotation = OwnerCharacter->Controller->GetControlRotation();
	const FRotator YawRotation(0.0f, ControlRotation.Yaw, 0.0f);
	const bool bFlying = OwnerCharacter->GetCharacterMovement()->IsFlying();
	const FVector ForwardDirection = FRotationMatrix(bFlying ? ControlRotation : YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
	const FVector MoveDirection = (ForwardDirection * InMoveValue.Y + RightDirection * InMoveValue.X).GetSafeNormal2D();

	OwnerCharacter->AddMovementInput(ForwardDirection, InMoveValue.Y);
	OwnerCharacter->AddMovementInput(RightDirection, InMoveValue.X);
	if (CanRotateByMoveInput())
	{
		UpdateMoveFacing(MoveDirection, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f);
	}
}

void ULxCharacterBehaviorControlComponent::HandleJumpInput(const bool bPressed)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter)
	{
		return;
	}

	const ULxCharacterAttributeComponent* SpecialAttributeComponent =
		OwnerCharacter->GetCharacterSpecialAttributeComponent();
	if (SpecialAttributeComponent && !SpecialAttributeComponent->IsCharacterAlive())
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

void ULxCharacterBehaviorControlComponent::HandleLookInput(const FVector2D& InLookValue)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || !OwnerCharacter->Controller)
	{
		return;
	}
	const ULxMenuPreferences* Preferences = GetDefault<ULxMenuPreferences>();
	const float Sensitivity = OwnerCharacter->IsPlayerControlled() ? Preferences->LookSensitivity : 1.f;
	const float VerticalDirection = OwnerCharacter->IsPlayerControlled() && Preferences->bInvertLookY ? -1.f : 1.f;
	OwnerCharacter->AddControllerYawInput(InLookValue.X * Sensitivity);
	OwnerCharacter->AddControllerPitchInput(InLookValue.Y * Sensitivity * VerticalDirection);
}

bool ULxCharacterBehaviorControlComponent::RequestMoveToActor(
	AActor* InTargetActor, const float InAcceptanceRadius, const bool bIncludeCollisionRadii)
{
	CacheOwnerCharacter();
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

bool ULxCharacterBehaviorControlComponent::RequestMoveToLocation(const FVector InTargetLocation,
	const float InAcceptanceRadius)
{
	CacheOwnerCharacter();
	AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	if (!AIController)
	{
		return false;
	}
	// 路径点以配置半径判断抵达；不叠加胶囊半径，并将普通目标投射到导航网格。
	return AIController->MoveToLocation(InTargetLocation, InAcceptanceRadius, false, true, true, true, nullptr, true) !=
		EPathFollowingRequestResult::Failed;
}

bool ULxCharacterBehaviorControlComponent::RequestMoveToLocationDirect(const FVector InTargetLocation,
	const float InAcceptanceRadius)
{
	CacheOwnerCharacter();
	AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	if (!AIController) return false;
	return AIController->MoveToLocation(InTargetLocation, InAcceptanceRadius, false, false, false, true, nullptr, true) !=
		EPathFollowingRequestResult::Failed;
}

void ULxCharacterBehaviorControlComponent::StopActiveMovement()
{
	CacheOwnerCharacter();
	if (AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr)
	{
		AIController->StopMovement();
	}
	if (OwnerCharacter && OwnerCharacter->GetCharacterMovement())
	{
		OwnerCharacter->GetCharacterMovement()->StopMovementImmediately();
	}
}

bool ULxCharacterBehaviorControlComponent::IsNavigationMoving() const
{
	const AAIController* AIController = OwnerCharacter ? Cast<AAIController>(OwnerCharacter->GetController()) : nullptr;
	return AIController && AIController->GetMoveStatus() == EPathFollowingStatus::Moving;
}

void ULxCharacterBehaviorControlComponent::AddBehaviorState(const FGameplayTag InBehaviorStateTag)
{
	if (!InBehaviorStateTag.IsValid())
	{
		return;
	}
	int32& RequestCount = BehaviorStateRequestCounts.FindOrAdd(InBehaviorStateTag);
	RequestCount = FMath::Max(0, RequestCount) + 1;
	SetBehaviorStateActive(InBehaviorStateTag, true);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		ServerAddBehaviorState(InBehaviorStateTag);
	}
}

void ULxCharacterBehaviorControlComponent::RemoveBehaviorState(const FGameplayTag InBehaviorStateTag)
{
	int32* RequestCount = BehaviorStateRequestCounts.Find(InBehaviorStateTag);
	if (!RequestCount)
	{
		return;
	}
	*RequestCount = FMath::Max(0, *RequestCount - 1);
	if (*RequestCount <= 0)
	{
		BehaviorStateRequestCounts.Remove(InBehaviorStateTag);
		SetBehaviorStateActive(InBehaviorStateTag, false);
	}
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		ServerRemoveBehaviorState(InBehaviorStateTag);
	}
}

bool ULxCharacterBehaviorControlComponent::HasBehaviorState(const FGameplayTag InBehaviorStateTag) const
{
	return InBehaviorStateTag.IsValid() && ActiveBehaviorStateTags.HasTag(InBehaviorStateTag);
}

void ULxCharacterBehaviorControlComponent::AddFacingControlRequest()
{
	FacingControlRequestCount = FMath::Max(0, FacingControlRequestCount) + 1;
	FacingControlHoldRemaining = 0.0f;
	SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, true);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		ServerAddFacingControlRequest();
	}
}

void ULxCharacterBehaviorControlComponent::RemoveFacingControlRequest(const float InHoldDuration)
{
	FacingControlRequestCount = FMath::Max(0, FacingControlRequestCount - 1);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		ServerRemoveFacingControlRequest(InHoldDuration);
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

void ULxCharacterBehaviorControlComponent::RefreshFacingControl(const float InHoldDuration)
{
	const float HoldDuration = FMath::Max(0.0f,
		InHoldDuration >= 0.0f ? InHoldDuration : DefaultFacingControlHoldDuration);
	FacingControlHoldRemaining = FMath::Max(FacingControlHoldRemaining, HoldDuration);
	SetBehaviorStateActive(LxTag_CharacterState_Combat_CombatFacing, true);
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		ServerRefreshFacingControl(InHoldDuration);
	}
}

void ULxCharacterBehaviorControlComponent::ServerAddBehaviorState_Implementation(
	const FGameplayTag InBehaviorStateTag)
{
	AddBehaviorState(InBehaviorStateTag);
}

void ULxCharacterBehaviorControlComponent::ServerRemoveBehaviorState_Implementation(
	const FGameplayTag InBehaviorStateTag)
{
	RemoveBehaviorState(InBehaviorStateTag);
}

void ULxCharacterBehaviorControlComponent::ServerAddFacingControlRequest_Implementation()
{
	AddFacingControlRequest();
}

void ULxCharacterBehaviorControlComponent::ServerRemoveFacingControlRequest_Implementation(
	const float InHoldDuration)
{
	RemoveFacingControlRequest(InHoldDuration);
}

void ULxCharacterBehaviorControlComponent::ServerRefreshFacingControl_Implementation(const float InHoldDuration)
{
	RefreshFacingControl(InHoldDuration);
}

void ULxCharacterBehaviorControlComponent::SetDesiredFacingDirection(FVector InWorldDirection)
{
	InWorldDirection.Z = 0.0f;
	if (!InWorldDirection.IsNearlyZero())
	{
		DesiredFacingDirection = InWorldDirection.GetSafeNormal();
	}
}

FVector ULxCharacterBehaviorControlComponent::GetAttackFacingDirection() const
{
	const auto* Player = OwnerCharacter ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
	if (Player) return FRotator(0.0, Player->GetControlRotation().Yaw, 0.0).Vector();
	return OwnerCharacter ? OwnerCharacter->GetActorForwardVector() : FVector::ForwardVector;
}

bool ULxCharacterBehaviorControlComponent::IsFacingControlActive() const
{
	return FacingControlRequestCount > 0 || FacingControlHoldRemaining > 0.0f ||
		HasBehaviorState(LxTag_CharacterState_Combat_CombatFacing);
}

void ULxCharacterBehaviorControlComponent::AddMoveRotationLock()
{
	MoveRotationLockCount = FMath::Max(0, MoveRotationLockCount) + 1;
}

void ULxCharacterBehaviorControlComponent::RemoveMoveRotationLock()
{
	MoveRotationLockCount = FMath::Max(0, MoveRotationLockCount - 1);
}

bool ULxCharacterBehaviorControlComponent::CanRotateByMoveInput() const
{
	const auto* Equipment = OwnerCharacter ? OwnerCharacter->FindComponentByClass<ULxEquipmentVisualComponent>() : nullptr;
	return !(Equipment && Equipment->IsDrawingBow()) && !bAttackMotionActive && !HasBehaviorState(LxTag_CharacterState_Combat_Aiming)
		&& MoveRotationLockCount <= 0 && !IsFacingControlActive();
}

void ULxCharacterBehaviorControlComponent::RefreshBaseBehaviorState()
{
	CacheOwnerCharacter();
	const ULxCharacterAttributeComponent* SpecialAttributeComponent = OwnerCharacter
		? OwnerCharacter->GetCharacterSpecialAttributeComponent()
		: nullptr;
	if (SpecialAttributeComponent && !SpecialAttributeComponent->IsCharacterAlive())
	{
		SetBehaviorStateActive(LxTag_CharacterState_Lifecycle_Dead, true);
		return;
	}
	SetBehaviorStateActive(LxTag_CharacterState_Lifecycle_Dead, false);

	UCharacterMovementComponent* MovementComponent = OwnerCharacter ? OwnerCharacter->GetCharacterMovement() : nullptr;
	if (!MovementComponent)
	{
		return;
	}

	const bool bIsFalling = MovementComponent->IsFalling();
	const FVector Velocity = MovementComponent->Velocity;
	const float HorizontalSpeed = Velocity.Size2D();
	FLxCharacterMotionSignal MotionSignal;
	MotionSignal.MotionSpeed = Velocity.Size();
	MotionSignal.bLoop = true;

	if (MovementComponent->IsFlying())
	{
		SetLocomotionState(LxTag_CharacterState_Movement_Flying);
		MotionSignal.MotionType = ELxCharacterMotionType::Flying;
		MotionSignal.MotionDirection = Velocity.GetSafeNormal();
		PendingJumpStartRemaining = 0.00f;
	}
	else if (bIsFalling)
	{
		const bool bStartedFromJumpInput = !bWasFalling && PendingJumpStartRemaining > 0.0f;
		if (bStartedFromJumpInput)
		{
			SetLocomotionState(LxTag_CharacterState_Movement_Jumping);
			MotionSignal.MotionType = ELxCharacterMotionType::JumpStart;
			MotionSignal.MotionDirection = FVector::UpVector;
			MotionSignal.bLoop = false;
			PendingJumpStartRemaining = 0.0f;
		}
		else
		{
			SetLocomotionState(LxTag_CharacterState_Movement_Airborne);
			MotionSignal.MotionType = ELxCharacterMotionType::Airborne;
			MotionSignal.MotionDirection = Velocity.GetSafeNormal();
			MotionSignal.bLoop = true;
		}
	}
	else if (bWasFalling)
	{
		SetLocomotionState(LxTag_CharacterState_Movement_Landing);
		MotionSignal.MotionType = ELxCharacterMotionType::JumpEnd;
		MotionSignal.MotionDirection = FVector::DownVector;
		MotionSignal.bLoop = false;
	}
	else if (HorizontalSpeed > IdleSpeedThreshold)
	{
		MotionSignal.MotionType = ResolveGroundMotionType(HorizontalSpeed);
		SetLocomotionState(MotionSignal.MotionType == ELxCharacterMotionType::Run
			? LxTag_CharacterState_Movement_Running : LxTag_CharacterState_Movement_Moving);
		MotionSignal.MotionDirection = Velocity.GetSafeNormal2D();
	}
	else
	{
		SetLocomotionState(LxTag_CharacterState_Movement_Idle);
		MotionSignal.MotionType = ELxCharacterMotionType::Idle;
		MotionSignal.MotionDirection = FVector::ZeroVector;
		MotionSignal.MotionSpeed = 0.0f;
	}

	if (!MovementComponent->IsFlying() && !bIsFalling && !bWasFalling)
	{
		if (HorizontalSpeed <= IdleSpeedThreshold && BehaviorMotionType == ELxCharacterMotionType::Alert)
			MotionSignal.MotionType = ELxCharacterMotionType::Alert;
	}
	bWasFalling = bIsFalling;
	if (!ShouldSendBaseAnimationSignal(MotionSignal))
	{
		return;
	}

	// 旧角色状态仅作为现有蓝图兼容快照，新的玩法判断统一读取行为状态标签。
	if (OwnerCharacter->HasAuthority() || OwnerCharacter->IsLocallyControlled())
	{
		switch (MotionSignal.MotionType)
		{
		case ELxCharacterMotionType::Move:
		case ELxCharacterMotionType::MediumMove:
		case ELxCharacterMotionType::Run:
			OwnerCharacter->SetCharacterState(ELxCharacterState::Moving);
			break;
		case ELxCharacterMotionType::JumpStart:
		case ELxCharacterMotionType::Airborne:
		case ELxCharacterMotionType::Flying:
			OwnerCharacter->SetCharacterState(ELxCharacterState::JumpStart);
			break;
		case ELxCharacterMotionType::JumpEnd:
			OwnerCharacter->SetCharacterState(ELxCharacterState::JumpEnd);
			break;
		default:
			OwnerCharacter->SetCharacterState(ELxCharacterState::Idle);
			break;
		}
	}

	SendBaseAnimationMotionSignal(MotionSignal);
	LastBaseAnimationSignal = MotionSignal;
	bHasSentBaseAnimationSignal = true;
}

void ULxCharacterBehaviorControlComponent::SendBaseAnimationMotionSignal(
	const FLxCharacterMotionSignal& InMotionSignal)
{
	OnBaseMotionSignalChanged.Broadcast(InMotionSignal);
}

ELxCharacterMotionType ULxCharacterBehaviorControlComponent::ResolveGroundMotionType(float HorizontalSpeed) const
{
	return BehaviorMotionType == ELxCharacterMotionType::Run || BehaviorMotionType == ELxCharacterMotionType::MediumMove
		? BehaviorMotionType : ELxCharacterMotionType::Move;
}

void ULxCharacterBehaviorControlComponent::SendActionAnimationMotionSignal(
	const FLxCharacterMotionSignal& InMotionSignal)
{
	LastActionMotionSignal = InMotionSignal;
	const bool bAttackMotion = LxCharacterMotion::IsAttack(InMotionSignal.MotionType);
	if (bAttackMotionActive != bAttackMotion)
	{
		bAttackMotionActive = bAttackMotion;
		OnRep_MovementSpeedMultiplier();
		if (OwnerCharacter && Cast<APlayerController>(OwnerCharacter->GetController()))
		{
			if (bAttackMotion) UpdateFacingControl(0.0f);
			else DesiredFacingDirection = OwnerCharacter->GetActorForwardVector();
		}
	}
	bCombatActionActive = IsCombatStanceMotion(InMotionSignal.MotionType);
	if (bCombatActionActive) RefreshCombatStance();
	else if (InMotionSignal.MotionType == ELxCharacterMotionType::Dead) SetCombatStanceActive(false);
	OnActionMotionSignalChanged.Broadcast(InMotionSignal);
}

void ULxCharacterBehaviorControlComponent::RefreshCombatStance()
{
	CombatStanceRemainingSeconds = CombatStanceHoldSeconds;
	SetCombatStanceActive(InstantWeaponStance.Get(true));
}

void ULxCharacterBehaviorControlComponent::SetAICombatEngaged(bool bEngaged)
{
	if (bAICombatEngaged == bEngaged) return;
	bAICombatEngaged = bEngaged;
	if (bEngaged) RefreshCombatStance();
}

void ULxCharacterBehaviorControlComponent::SetInstantWeaponStance(TOptional<bool> Stance)
{
	InstantWeaponStance = Stance;
	if (Stance.IsSet()) SetCombatStanceActive(Stance.GetValue());
}

void ULxCharacterBehaviorControlComponent::UpdateCombatStance(float DeltaTime)
{
	if (!OwnerCharacter || !OwnerCharacter->HasAuthority()) return;
	const auto* Attributes = OwnerCharacter->GetCharacterAttributeComponent();
	if (Attributes && !Attributes->IsCharacterAlive())
	{
		SetCombatStanceActive(false);
		return;
	}
	if (InstantWeaponStance.IsSet())
	{
		SetCombatStanceActive(InstantWeaponStance.GetValue());
		return;
	}
	if (bAICombatEngaged)
	{
		RefreshCombatStance();
		return;
	}
	if (bCombatActionActive || ActiveBehaviorStateTags.HasTag(LxTag_CharacterState_Combat))
	{
		bool bActive = bCombatActionActive;
		for (const FGameplayTag& Tag : ActiveBehaviorStateTags)
			bActive |= KeepsCombatStance(Tag);
		if (bActive)
		{
			RefreshCombatStance();
			return;
		}
	}
	if (!bCombatStanceActive) return;
	CombatStanceRemainingSeconds = FMath::Max(0.00f, CombatStanceRemainingSeconds - DeltaTime);
	if (CombatStanceRemainingSeconds <= 0.00f) SetCombatStanceActive(false);
}

void ULxCharacterBehaviorControlComponent::SetCombatStanceActive(bool bActive)
{
	if (bCombatStanceActive == bActive) return;
	bCombatStanceActive = bActive;
	OnRep_CombatStanceActive();
}

void ULxCharacterBehaviorControlComponent::OnRep_CombatStanceActive()
{
	OnCombatStanceChanged.Broadcast();
}

void ULxCharacterBehaviorControlComponent::ResendCurrentBaseAnimationMotionSignal()
{
	if (bHasSentBaseAnimationSignal)
	{
		SendBaseAnimationMotionSignal(LastBaseAnimationSignal);
	}
}

void ULxCharacterBehaviorControlComponent::CacheOwnerCharacter()
{
	if (!OwnerCharacter)
	{
		OwnerCharacter = GetCharacterOwner();
	}
}

void ULxCharacterBehaviorControlComponent::UpdateAIRotationOwnership()
{
	CacheOwnerCharacter();
	if (!OwnerCharacter) return;
	UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement();
	if (!Movement) return;
	const bool bAIControlled = OwnerCharacter->HasAuthority() && Cast<AAIController>(OwnerCharacter->GetController()) != nullptr;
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

void ULxCharacterBehaviorControlComponent::UpdateFacingControl(const float DeltaTime)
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
		Player && (Player->GetRestComponent()->IsResting() || Player->GetCompanionComponent()->IsDriving()))
		return;
	const auto* Equipment = OwnerCharacter->FindComponentByClass<ULxEquipmentVisualComponent>();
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
	if (!OwnerCharacter->HasAuthority())
	{
		OwnerCharacter->ServerSetCharacterRotation(NewRotation);
	}
}

void ULxCharacterBehaviorControlComponent::UpdateMoveFacing(const FVector& InMoveDirection, const float DeltaTime)
{
	if (!OwnerCharacter || InMoveDirection.IsNearlyZero())
	{
		return;
	}
	const FRotator TargetRotation(0.0f, InMoveDirection.Rotation().Yaw, 0.0f);
	const FRotator NewRotation = FMath::RInterpTo(
		OwnerCharacter->GetActorRotation(), TargetRotation, DeltaTime, MoveTurnSpeed);
	OwnerCharacter->SetActorRotation(NewRotation);
	if (!OwnerCharacter->HasAuthority())
	{
		OwnerCharacter->ServerSetCharacterRotation(NewRotation);
	}
}

void ULxCharacterBehaviorControlComponent::SetLocomotionState(const FGameplayTag InLocomotionStateTag)
{
	if (CurrentLocomotionStateTag == InLocomotionStateTag)
	{
		return;
	}
	if (CurrentLocomotionStateTag.IsValid())
	{
		SetBehaviorStateActive(CurrentLocomotionStateTag, false);
	}
	CurrentLocomotionStateTag = InLocomotionStateTag;
	SetBehaviorStateActive(CurrentLocomotionStateTag, true);
}

void ULxCharacterBehaviorControlComponent::SetBehaviorStateActive(const FGameplayTag InBehaviorStateTag,
	const bool bInActive)
{
	if (!InBehaviorStateTag.IsValid())
	{
		return;
	}
	const bool bWasActive = ActiveBehaviorStateTags.HasTagExact(InBehaviorStateTag);
	if (bWasActive == bInActive)
	{
		return;
	}
	if (bInActive)
	{
		ActiveBehaviorStateTags.AddTag(InBehaviorStateTag);
		if (KeepsCombatStance(InBehaviorStateTag)) RefreshCombatStance();
	}
	else
	{
		ActiveBehaviorStateTags.RemoveTag(InBehaviorStateTag);
	}
	if (InBehaviorStateTag == LxTag_CharacterState_Combat_Aiming
		|| InBehaviorStateTag == LxTag_CharacterState_Combat_Attacking
		|| InBehaviorStateTag == LxTag_CharacterState_Combat_Casting
		|| InBehaviorStateTag == LxTag_CharacterState_Combat_Charging
		|| InBehaviorStateTag == LxTag_CharacterState_Combat_Sustaining)
	{
		// 只刷新最终移动上限，不重新计算词条或角色属性。
		OnRep_MovementSpeedMultiplier();
	}
	OnBehaviorStateChanged.Broadcast(InBehaviorStateTag, bInActive);
	OnDataChange.Broadcast();
}

void ULxCharacterBehaviorControlComponent::BroadcastBehaviorStateDifferences(
	const FGameplayTagContainer& InOldStateTags)
{
	for (const FGameplayTag& StateTag : ActiveBehaviorStateTags)
	{
		if (!InOldStateTags.HasTagExact(StateTag))
		{
			OnBehaviorStateChanged.Broadcast(StateTag, true);
		}
	}
	for (const FGameplayTag& StateTag : InOldStateTags)
	{
		if (!ActiveBehaviorStateTags.HasTagExact(StateTag))
		{
			OnBehaviorStateChanged.Broadcast(StateTag, false);
		}
	}
}

bool ULxCharacterBehaviorControlComponent::ShouldSendBaseAnimationSignal(
	const FLxCharacterMotionSignal& InSignal) const
{
	if (!bHasSentBaseAnimationSignal || InSignal.MotionType != LastBaseAnimationSignal.MotionType)
	{
		return true;
	}
	if (!InSignal.bLoop)
	{
		return false;
	}
	if (FMath::Abs(InSignal.MotionSpeed - LastBaseAnimationSignal.MotionSpeed) >= AnimationSpeedRefreshThreshold)
	{
		return true;
	}
	if (!InSignal.MotionDirection.IsNearlyZero() && !LastBaseAnimationSignal.MotionDirection.IsNearlyZero())
	{
		const float DirectionDot = FVector::DotProduct(InSignal.MotionDirection.GetSafeNormal(),
			LastBaseAnimationSignal.MotionDirection.GetSafeNormal());
		const float DirectionAngle = FMath::RadiansToDegrees(
			FMath::Acos(FMath::Clamp(DirectionDot, -1.0f, 1.0f)));
		return DirectionAngle >= AnimationDirectionRefreshAngle;
	}
	return false;
}

void ULxCharacterBehaviorControlComponent::OnRep_ActiveBehaviorStateTags(
	const FGameplayTagContainer& InOldStateTags)
{
	// 攻击和施法状态发生改变时刷新速度。
	if (InOldStateTags.HasTagExact(LxTag_CharacterState_Combat_Aiming) != ActiveBehaviorStateTags.HasTagExact(LxTag_CharacterState_Combat_Aiming)
		|| InOldStateTags.HasTagExact(LxTag_CharacterState_Combat_Casting) != ActiveBehaviorStateTags.HasTagExact(LxTag_CharacterState_Combat_Casting)
		|| InOldStateTags.HasTagExact(LxTag_CharacterState_Combat_Charging) != ActiveBehaviorStateTags.HasTagExact(LxTag_CharacterState_Combat_Charging)
		|| InOldStateTags.HasTagExact(LxTag_CharacterState_Combat_Sustaining) != ActiveBehaviorStateTags.HasTagExact(LxTag_CharacterState_Combat_Sustaining)
		|| InOldStateTags.HasTagExact(LxTag_CharacterState_Combat_Attacking) != ActiveBehaviorStateTags.HasTagExact(LxTag_CharacterState_Combat_Attacking))
	{
		OnRep_MovementSpeedMultiplier();
	}
	BroadcastBehaviorStateDifferences(InOldStateTags);
	OnDataChange.Broadcast();
}
