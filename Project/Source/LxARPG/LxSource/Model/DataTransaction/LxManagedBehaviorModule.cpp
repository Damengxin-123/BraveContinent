#include "LxManagedMovementModules.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "GameFramework/Character.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

namespace
{
	/** 瞄准、蓄力和持续释放等状态在没有新动画时也要保留战斗架势。 */
	bool ManagedKeepsCombatStance(const FGameplayTag& Tag)
	{
		return Tag == LxTag_CharacterState_Combat_Aiming || Tag == LxTag_CharacterState_Combat_Casting
			|| Tag == LxTag_CharacterState_Combat_Charging || Tag == LxTag_CharacterState_Combat_Sustaining
			|| Tag == LxTag_CharacterState_Combat_Attacking || Tag == LxTag_CharacterState_Combat_Blocking;
	}

	/** 战斗动作与基础步态并行，后撤和跳跃可以沿用当前架势。 */
	bool IsManagedStanceMotion(ELxCharacterMotionType Motion)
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

void ULxManagedBehaviorModule::Initialize()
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

void ULxManagedBehaviorModule::Advance(float DeltaTime)
{
	UpdateCombatStance(DeltaTime);
	BehaviorSampleAccumulator += DeltaTime;
	if (BehaviorSampleInterval <= 0.0f || BehaviorSampleAccumulator >= BehaviorSampleInterval)
	{
		BehaviorSampleAccumulator = 0.0f;
		RefreshBaseBehaviorState();
	}
}

void ULxManagedBehaviorModule::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedBehaviorModule, ActiveBehaviorStateTags);
	DOREPLIFETIME(ULxManagedBehaviorModule, BehaviorMotionType);
	DOREPLIFETIME(ULxManagedBehaviorModule, bCombatStanceActive);
}

void ULxManagedBehaviorModule::SetBehaviorMotion(ELxCharacterMotionType InMotionType)
{
	CacheOwnerCharacter();
	if (!OwnerCharacter || !OwnerCharacter->HasAuthority()) return;
	BehaviorMotionType = InMotionType;
	OnRep_MovementSpeedMultiplier();
}

ELxCharacterMotionType ULxManagedBehaviorModule::GetCurrentMotionType() const
{
	return BehaviorMotionType != ELxCharacterMotionType::None ? BehaviorMotionType : LastBaseAnimationSignal.MotionType;
}

float ULxManagedBehaviorModule::GetMovementSpeedMultiplier() const
{
	// 蓄力、释放和维持共用一次减速，状态重叠时也不会重复乘算。
	const bool bCasting = HasBehaviorState(LxTag_CharacterState_Combat_Casting)
		|| HasBehaviorState(LxTag_CharacterState_Combat_Charging)
		|| HasBehaviorState(LxTag_CharacterState_Combat_Sustaining);
	const bool bAttacking = bAttackMotionActive || HasBehaviorState(LxTag_CharacterState_Combat_Attacking);
	const auto* Equipment = Transaction();
	const bool bBow = Equipment && Equipment->HasBow();
	const bool bBowHeld = bBow && (Equipment->IsDrawingBow() || HasBehaviorState(LxTag_CharacterState_Combat_Aiming));
	const bool bBowRelease = bBow && LastActionMotionSignal.MotionType == ELxCharacterMotionType::RangedAttack;
	const float AttackRate = bAttacking && !bBowRelease ? AttackMovementSpeedMultiplier : 1.00f;
	// 近战普攻也会占用释放模块，同时命中两种限制时仅取较慢的倍率。
	return (bCasting || bBowHeld) ? FMath::Min(0.50f, AttackRate) : AttackRate;
}

void ULxManagedBehaviorModule::OnRep_MovementSpeedMultiplier()
{
	CacheOwnerCharacter();
	if (auto* T = Transaction()) T->RefreshPhysicalSpeed();
}

void ULxManagedBehaviorModule::AddBehaviorState(const FGameplayTag InBehaviorStateTag)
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
		Manager()->ServerAddBehaviorState(InBehaviorStateTag);
	}
}

void ULxManagedBehaviorModule::RemoveBehaviorState(const FGameplayTag InBehaviorStateTag)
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
		if (!ExternalCombatTags.HasTagExact(InBehaviorStateTag) && CurrentLocomotionStateTag != InBehaviorStateTag)
			SetBehaviorStateActive(InBehaviorStateTag, false);
	}
	CacheOwnerCharacter();
	if (OwnerCharacter && !OwnerCharacter->HasAuthority() && OwnerCharacter->IsLocallyControlled())
	{
		Manager()->ServerRemoveBehaviorState(InBehaviorStateTag);
	}
}

bool ULxManagedBehaviorModule::HasBehaviorState(const FGameplayTag InBehaviorStateTag) const
{
	return InBehaviorStateTag.IsValid() && ActiveBehaviorStateTags.HasTag(InBehaviorStateTag);
}

void ULxManagedBehaviorModule::RefreshBaseBehaviorState()
{
	CacheOwnerCharacter();
	if (!Manager()->IsAlive())
	{
		SetLocomotionState({});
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
	const float HorizontalSpeed = Velocity.Size2D() * 0.01f;
	FLxCharacterMotionSignal MotionSignal;
	MotionSignal.MotionSpeed = FMath::RoundToFloat(Velocity.Size()) * 0.01f;
	MotionSignal.bLoop = true;

	if (MovementComponent->IsFlying())
	{
		SetLocomotionState(LxTag_CharacterState_Movement_Flying);
		MotionSignal.MotionType = ELxCharacterMotionType::Flying;
		MotionSignal.MotionDirection = Velocity.GetSafeNormal();
		if (auto* T = Transaction()) T->ConsumeJumpStart();
	}
	else if (bIsFalling)
	{
		auto* T = Transaction();
		const bool bStartedFromJumpInput = !bWasFalling && T && T->ConsumeJumpStart();
		if (bStartedFromJumpInput)
		{
			SetLocomotionState(LxTag_CharacterState_Movement_Jumping);
			MotionSignal.MotionType = ELxCharacterMotionType::JumpStart;
			MotionSignal.MotionDirection = FVector::UpVector;
			MotionSignal.bLoop = false;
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
	if (auto* ProjectCharacter = Cast<ALxBaseCharacter>(OwnerCharacter); ProjectCharacter && (OwnerCharacter->HasAuthority() || OwnerCharacter->IsLocallyControlled()))
	{
		switch (MotionSignal.MotionType)
		{
		case ELxCharacterMotionType::Move:
		case ELxCharacterMotionType::MediumMove:
		case ELxCharacterMotionType::Run:
			ProjectCharacter->SetCharacterState(ELxCharacterState::Moving);
			break;
		case ELxCharacterMotionType::JumpStart:
		case ELxCharacterMotionType::Airborne:
		case ELxCharacterMotionType::Flying:
			ProjectCharacter->SetCharacterState(ELxCharacterState::JumpStart);
			break;
		case ELxCharacterMotionType::JumpEnd:
			ProjectCharacter->SetCharacterState(ELxCharacterState::JumpEnd);
			break;
		default:
			ProjectCharacter->SetCharacterState(ELxCharacterState::Idle);
			break;
		}
	}

	SendBaseAnimationMotionSignal(MotionSignal);
	LastBaseAnimationSignal = MotionSignal;
	bHasSentBaseAnimationSignal = true;
}

void ULxManagedBehaviorModule::SendBaseAnimationMotionSignal(
	const FLxCharacterMotionSignal& InMotionSignal)
{
	LastBaseAnimationSignal = InMotionSignal;
	bHasSentBaseAnimationSignal = true;
	OnBaseMotionSignalChanged.Broadcast(InMotionSignal);
}

void ULxManagedBehaviorModule::SendActionAnimationMotionSignal(
	const FLxCharacterMotionSignal& InMotionSignal)
{
	LastActionMotionSignal = InMotionSignal;
	const bool bAttackMotion = LxCharacterMotion::IsAttack(InMotionSignal.MotionType);
	if (bAttackMotionActive != bAttackMotion)
	{
		bAttackMotionActive = bAttackMotion;
		OnRep_MovementSpeedMultiplier();
		if (auto* T = Transaction()) T->ReportAttackFacing(bAttackMotion);
	}
	bCombatActionActive = IsManagedStanceMotion(InMotionSignal.MotionType);
	if (bCombatActionActive) RefreshCombatStance();
	else if (InMotionSignal.MotionType == ELxCharacterMotionType::Dead) SetCombatStanceActive(false);
	OnActionMotionSignalChanged.Broadcast(InMotionSignal);
}

void ULxManagedBehaviorModule::RefreshCombatStance()
{
	CombatStanceRemainingSeconds = CombatStanceHoldSeconds;
	SetCombatStanceActive(InstantWeaponStance.Get(true));
}

void ULxManagedBehaviorModule::SetAICombatEngaged(bool bEngaged)
{
	if (bAICombatEngaged == bEngaged) return;
	bAICombatEngaged = bEngaged;
	if (bEngaged) RefreshCombatStance();
}

void ULxManagedBehaviorModule::SetInstantWeaponStance(TOptional<bool> Stance)
{
	InstantWeaponStance = Stance;
	if (Stance.IsSet()) SetCombatStanceActive(Stance.GetValue());
}

void ULxManagedBehaviorModule::UpdateCombatStance(float DeltaTime)
{
	if (!OwnerCharacter || !OwnerCharacter->HasAuthority()) return;
	if (!Manager()->IsAlive())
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
			bActive |= ManagedKeepsCombatStance(Tag);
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

void ULxManagedBehaviorModule::SetCombatStanceActive(bool bActive)
{
	if (bCombatStanceActive == bActive) return;
	bCombatStanceActive = bActive;
	OnRep_CombatStanceActive();
}

void ULxManagedBehaviorModule::OnRep_CombatStanceActive()
{
	OnCombatStanceChanged.Broadcast();
}

void ULxManagedBehaviorModule::ResendCurrentBaseAnimationMotionSignal()
{
	if (bHasSentBaseAnimationSignal)
	{
		SendBaseAnimationMotionSignal(LastBaseAnimationSignal);
	}
}

void ULxManagedBehaviorModule::CacheOwnerCharacter()
{
	if (!OwnerCharacter)
	{
		OwnerCharacter = GetCharacterOwner();
	}
}

void ULxManagedBehaviorModule::SetLocomotionState(const FGameplayTag InLocomotionStateTag)
{
	if (CurrentLocomotionStateTag == InLocomotionStateTag)
	{
		return;
	}
	if (CurrentLocomotionStateTag.IsValid())
	{
		if (!BehaviorStateRequestCounts.Contains(CurrentLocomotionStateTag)) SetBehaviorStateActive(CurrentLocomotionStateTag, false);
	}
	CurrentLocomotionStateTag = InLocomotionStateTag;
	SetBehaviorStateActive(CurrentLocomotionStateTag, true);
	// 只撤销运动模块自己的状态，保留临时技能等其他来源。
	if (auto* T = Transaction(); T && GetOwner() && GetOwner()->HasAuthority())
	{
		static const FName Source(TEXT("角色运动采样"));
		T->RemoveStateTagsFromSource(Source);
		if (CurrentLocomotionStateTag.IsValid())
			T->AddStateTagFromSource(LxTag_CharacterState_Movement, CurrentLocomotionStateTag, Source);
	}
}

void ULxManagedBehaviorModule::SetBehaviorStateActive(const FGameplayTag InBehaviorStateTag,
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
		if (ManagedKeepsCombatStance(InBehaviorStateTag)) RefreshCombatStance();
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
	Manager()->OnDataChange.Broadcast();
}

void ULxManagedBehaviorModule::BroadcastBehaviorStateDifferences(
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

bool ULxManagedBehaviorModule::ShouldSendBaseAnimationSignal(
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

void ULxManagedBehaviorModule::OnRep_ActiveBehaviorStateTags(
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
	Manager()->OnDataChange.Broadcast();
}

ELxCharacterMotionType ULxManagedBehaviorModule::ResolveGroundMotionType(float HorizontalSpeed) const
{
	const auto* T = Transaction();
	return T ? T->ResolveGait(HorizontalSpeed) : ELxCharacterMotionType::Move;
}

void ULxManagedBehaviorModule::Shutdown()
{
	if (auto* T = Transaction(); T && GetOwner() && GetOwner()->HasAuthority())
		T->RemoveStateTagsFromSource(TEXT("角色运动采样"));
	BehaviorStateRequestCounts.Reset();
	ActiveBehaviorStateTags.Reset();
	ExternalCombatTags.Reset();
	CurrentLocomotionStateTag = {};
	CombatStanceRemainingSeconds = 0.00f;
	BehaviorSampleAccumulator = 0.00f;
	InstantWeaponStance.Reset();
	bCombatActionActive = bAICombatEngaged = bCombatStanceActive = bAttackMotionActive = false;
	bHasSentBaseAnimationSignal = bWasFalling = false;
	BehaviorMotionType = ELxCharacterMotionType::None;
	LastBaseAnimationSignal = {};
	LastActionMotionSignal = {};
	OwnerCharacter = nullptr;
}
