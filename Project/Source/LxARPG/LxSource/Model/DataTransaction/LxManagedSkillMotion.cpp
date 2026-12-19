#include "LxManagedMovementModules.h"
#include "Net/UnrealNetwork.h"
#include "Animation/AnimMontage.h"
#include "LxMotionCalculationModule.h"
#include "LxMotionStateModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "Engine/World.h"

bool ULxCharacterMovementManagementComponent::CanPlayManagedMotion() const
{
	if (!GetOwner() || ManagedMotionId.IsValid() || bInRestPose || !IsAlive()) return false;
	return Animation && !Animation->GetCurrentActionAnimationSignal().CastId.IsValid();
}

bool ULxCharacterMovementManagementComponent::StartManagedMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion)
{
	if (Motion == ELxCharacterMotionType::None || !Id.IsValid() || !CanPlayManagedMotion() || !GetOwner()->HasAuthority()) return false;
	BaseComponentInitialize();
	const auto Current = Behavior->GetCurrentMotionType();
	if (Skill.IsValid() && Motion != ELxCharacterMotionType::Defend && (Current == ELxCharacterMotionType::Attack
		|| Current == ELxCharacterMotionType::RangedAttack || Current == ELxCharacterMotionType::Defend)) Motion = Current;
	FLxCharacterMotionSignal Request;
	Request.MotionType = Motion;
	Request.SkillId = Skill;
	Request.CastId = Id;
	Request.MotionSpeed = 1.00f;
	Request.bLoop = Motion == ELxCharacterMotionType::Defend && Skill.GetTagName() != TEXT("物品.技能.收盾");
	if (const auto* T = GetTransaction())
	{
		const auto Combat = T->GetCombatAction();
		if (Combat.Id == Id && Combat.Montage) Request.Montage = Combat.Montage;
	}
	const auto Plan = Calculation->Build(Request, true);
	if (Plan.bBlocked) return false;
	Request.MotionSpeed = Plan.Signal.PlayRate;
	Request.bResolvedRate = true;
	Request.StartSeconds = LxMotionRules::Seconds(GetWorld());
	FLxMotionSync Start;
	Start.Signal = Request;
	CommitManagedMotion(Start);
	return ManagedMotionId == Id;
}

void ULxCharacterMovementManagementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterMovementManagementComponent, ManagedSnapshot);
}

void ULxCharacterMovementManagementComponent::HoldManagedMotion(FGuid Id, bool bHeld)
{
	if (!Id.IsValid() || ManagedMotionId != Id || ManagedSnapshot.Signal.CastId != Id ||
		!GetOwner()->HasAuthority() || (ManagedSnapshot.HeldPosition >= 0.00f) == bHeld) return;
	auto Snapshot = ManagedSnapshot;
	if (bHeld) Snapshot.HeldPosition = Events->Progress();
	else
	{
		const auto& Plan = Animation->Plan(true);
		Snapshot.Signal.StartSeconds = LxMotionRules::Seconds(GetWorld()) - Snapshot.HeldPosition * Plan.Duration;
		Snapshot.HeldPosition = -1.00f;
	}
	CommitManagedMotion(Snapshot);
}

void ULxCharacterMovementManagementComponent::StopManagedMotion(FGuid Id)
{
	if (Id.IsValid() && Id == ManagedMotionId && GetOwner()->HasAuthority()) CommitManagedMotion({});
}

void ULxCharacterMovementManagementComponent::CommitManagedMotion(FLxMotionSync Snapshot)
{
	Snapshot.Revision = ManagedSnapshot.Revision + 1;
	if (!Snapshot.Revision) ++Snapshot.Revision;
	ManagedSnapshot = Snapshot;
	GetOwner()->ForceNetUpdate();
	MulticastManagedMotion(Snapshot);
}

void ULxCharacterMovementManagementComponent::MulticastManagedMotion_Implementation(const FLxMotionSync& Snapshot)
{
	ApplyManagedMotion(Snapshot);
}

void ULxCharacterMovementManagementComponent::OnRep_ManagedMotion()
{
	ApplyManagedMotion(ManagedSnapshot);
}

void ULxCharacterMovementManagementComponent::ApplyManagedMotion(const FLxMotionSync& Snapshot)
{
	if (!Snapshot.Revision || (AppliedRevision && static_cast<int32>(Snapshot.Revision - AppliedRevision) <= 0)) return;
	BaseComponentInitialize();
	if (!bInitialized || (AppliedRevision && static_cast<int32>(Snapshot.Revision - AppliedRevision) <= 0)) return;
	AppliedRevision = Snapshot.Revision;
	const auto Id = Snapshot.Signal.CastId;
	if (!Id.IsValid())
	{
		const auto Previous = ManagedMotionId;
		ManagedMotionId.Invalidate();
		if (Previous.IsValid() && Animation->GetCurrentActionAnimationSignal().CastId == Previous)
			Behavior->SendActionAnimationMotionSignal({});
		return;
	}
	const bool bNew = Id != ManagedMotionId;
	ManagedMotionId = Id;
	if (bNew) Behavior->SendActionAnimationMotionSignal(Snapshot.Signal);
	if (AppliedRevision == Snapshot.Revision && ManagedMotionId == Id && (!bNew || Snapshot.HeldPosition >= 0.00f))
		States->Hold(Snapshot.HeldPosition >= 0.00f, Snapshot.HeldPosition);
}
