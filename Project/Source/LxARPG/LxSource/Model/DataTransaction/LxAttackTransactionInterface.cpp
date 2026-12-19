#include "LxManagedAttackModules.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedSkillCastModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "Components/PrimitiveComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"

bool ULxCharacterDataTransactionComponent::SendCombatCommand(ELxCombatCommand Input, FGameplayTag Skill, FVector Direction)
{
	auto* C = ResolveCombat();
	if (!C || !GetOwner() || Direction.ContainsNaN()) return false;
	if (Direction.IsNearlyZero() && (Input == ELxCombatCommand::Release || Input == ELxCombatCommand::MagicRelease))
	{
		const auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
		const auto* Aim = Player && Player->IsLocallyControlled() ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		FLxPlayerAimResult Result;
		if (Aim && Aim->IsAiming() && Aim->CalculateAimResult(Result))
			Direction = Result.AimLocation - Player->GetSkillReleaseAnchorTransform().GetLocation();
	}
	Direction = Direction.GetSafeNormal();
	if (GetOwner()->HasAuthority()) return C->Command(Input, Skill, Direction);
	if (!GetOwner()->HasLocalNetOwner()) return false;
	C->ServerCombatCommand(Input, Skill, Direction);
	return true;
}

bool ULxCharacterDataTransactionComponent::Attack(FGameplayTag Skill)
{
	return SendCombatCommand(ELxCombatCommand::Attack, Skill, FVector::ZeroVector);
}

bool ULxCharacterDataTransactionComponent::BeginBasicAttack(FGameplayTag Skill)
{
	return SendCombatCommand(ELxCombatCommand::Press, Skill, FVector::ZeroVector);
}

bool ULxCharacterDataTransactionComponent::EndBasicAttack(FVector Direction)
{
	return SendCombatCommand(ELxCombatCommand::Release, {}, Direction);
}

bool ULxCharacterDataTransactionComponent::SetMagicArrowHeld(bool bPressed, FVector Direction)
{
	return SendCombatCommand(bPressed ? ELxCombatCommand::MagicPress : ELxCombatCommand::MagicRelease, {}, Direction);
}

bool ULxCharacterDataTransactionComponent::SelectBowAmmo(FGameplayTag Ammo)
{
	return SendCombatCommand(ELxCombatCommand::Ammo, Ammo, FVector::ZeroVector);
}

bool ULxCharacterDataTransactionComponent::SetBlocking(bool bPressed)
{
	return SendCombatCommand(bPressed ? ELxCombatCommand::Guard : ELxCombatCommand::Lower, {}, FVector::ZeroVector);
}

bool ULxCharacterDataTransactionComponent::Dodge()
{
	return SendCombatCommand(ELxCombatCommand::Dodge, {}, FVector::ZeroVector);
}

bool ULxCharacterDataTransactionComponent::SideHop(bool bLeft, FVector Facing)
{
	return SendCombatCommand(bLeft ? ELxCombatCommand::Left : ELxCombatCommand::Right, {}, Facing);
}

bool ULxCharacterDataTransactionComponent::CancelCombatAction()
{
	return SendCombatCommand(ELxCombatCommand::Cancel, {}, FVector::ZeroVector);
}

FLxCombatActionSnapshot ULxCharacterDataTransactionComponent::GetCombatAction() const
{
	auto* C = ResolveCombat();
	return C ? (C->State) : FLxCombatActionSnapshot();
}

ELxCloseCombatState ULxCharacterDataTransactionComponent::GetCloseCombatState() const
{
	auto* C = ResolveCombat();
	return C ? (C->CloseState()) : ELxCloseCombatState::Idle;
}

bool ULxCharacterDataTransactionComponent::IsCloseCombatIdle() const
{
	auto* C = ResolveCombat();
	return C ? (C->CloseState() == ELxCloseCombatState::Idle) : true;
}

float ULxCharacterDataTransactionComponent::GetBowDraw() const
{
	auto* C = ResolveCombat();
	return C ? (C->Ranged->DrawRatio()) : 0.00f;
}

bool ULxCharacterDataTransactionComponent::IsDrawingBow() const
{
	auto* C = ResolveCombat();
	return C ? (C->State.Action == ELxCombatAction::Draw) : false;
}

bool ULxCharacterDataTransactionComponent::IsHoldingShield() const
{
	auto* C = ResolveCombat();
	return C ? (C->State.Action == ELxCombatAction::Raise || C->State.Action == ELxCombatAction::Guard) : false;
}

bool ULxCharacterDataTransactionComponent::IsDodging() const
{
	auto* C = ResolveCombat();
	return C ? (C->State.Action == ELxCombatAction::Dodge) : false;
}

bool ULxCharacterDataTransactionComponent::HasShield() const
{
	auto* C = ResolveCombat();
	return C ? (C->HasShield()) : false;
}

bool ULxCharacterDataTransactionComponent::HasBow() const
{
	auto* C = ResolveCombat();
	return C ? (C->Ranged->HasBow()) : false;
}

bool ULxCharacterDataTransactionComponent::HasRepeatingCrossbow() const
{
	auto* C = ResolveCombat();
	return C ? (C->Ranged->HasCrossbow()) : false;
}

bool ULxCharacterDataTransactionComponent::HasMeleeWeapon() const
{
	auto* C = ResolveCombat();
	return C ? (C->IsMeleeWeapon()) : false;
}

bool ULxCharacterDataTransactionComponent::IsCrossbowReloading() const
{
	auto* C = ResolveCombat();
	return C ? (C->State.bReloading) : false;
}

int32 ULxCharacterDataTransactionComponent::GetCrossbowShotsRemaining() const
{
	auto* C = ResolveCombat();
	return C ? (C->State.Shots) : 0;
}

FGameplayTag ULxCharacterDataTransactionComponent::GetBowAmmo() const
{
	auto* C = ResolveCombat();
	return C ? (C->Ranged->Ammo()) : FGameplayTag();
}

FLxMeleeAttackRequest ULxCharacterDataTransactionComponent::GetCurrentAttackRequest() const
{
	auto* C = ResolveCombat();
	return C ? (C->Melee->Request) : FLxMeleeAttackRequest();
}

FLxBlockRequest ULxCharacterDataTransactionComponent::GetCurrentBlockRequest() const
{
	auto* C = ResolveCombat();
	return C ? (C->Guard->Request) : FLxBlockRequest();
}

bool ULxCharacterDataTransactionComponent::IsBasicAttackSkill(FGameplayTag Skill) const
{
	const auto* C = ResolveCombat();
	return C && C->Main.IsValid() && C->Main->GetBasicAttackSkills().Contains(Skill);
}

bool ULxCharacterDataTransactionComponent::CanBlockContact(const UPrimitiveComponent* Contact, FVector IncomingDirection) const
{
	auto* C = ResolveCombat();
	return C && C->Guard->CanBlock(Contact, IncomingDirection);
}

bool ULxCharacterDataTransactionComponent::ConfirmBlock(const FLxBlockHitResult& Hit)
{
	auto* C = ResolveCombat();
	return C && C->Guard->Confirm(Hit);
}

bool ULxCharacterDataTransactionComponent::StartAttack(const FLxMeleeAttackRequest& Request, FGuid CastId)
{
	auto* C = ResolveCombat();
	return C && C->Melee->Start(Request, CastId);
}

bool ULxCharacterDataTransactionComponent::EndAttack(ULxSkillUnitGroup* Group)
{
	auto* C = ResolveCombat();
	if (!C || !GetOwner()->HasAuthority() || C->CloseState() != ELxCloseCombatState::Attacking ||
		(Group && Group != C->Melee->Request.SourceSkillUnitGroup.Get())) return false;
	C->FinishBody(false);
	return true;
}

bool ULxCharacterDataTransactionComponent::StartBlock(const FLxBlockRequest& Request)
{
	auto* C = ResolveCombat();
	return C && C->Guard->Start(Request);
}

bool ULxCharacterDataTransactionComponent::EndBlock()
{
	return SetBlocking(false);
}

bool ULxCharacterDataTransactionComponent::TryDodgeInDirection(FVector Direction, float Seconds, bool bRecovery, float Meters)
{
	auto* C = ResolveCombat();
	return C && C->Evade(Direction, FVector::ZeroVector, Seconds, Meters, false, bRecovery);
}

bool ULxCharacterDataTransactionComponent::TrySideHop(FVector Facing, FVector Exit, float Seconds, float Meters)
{
	auto* C = ResolveCombat();
	return C && C->Evade(Exit, Facing, Seconds, Meters, true, true);
}

void ULxCharacterDataTransactionComponent::CancelInstantAction(FGuid Id)
{
	if (auto* C = ResolveCombat(); C && GetOwner()->HasAuthority() && Id.IsValid()
		&& (Id == C->State.Id || Id == C->MotionId)) C->Interrupt();
}

bool ULxCharacterDataTransactionComponent::AttachWeaponContact(ALxManagedWeaponContact* Contact)
{
	auto* C = ResolveCombat();
	return C && C->Melee->Attach(Contact);
}

bool ULxCharacterDataTransactionComponent::EvaluateBlockHit_Implementation(const FLxBlockHitResult& Contact) const
{
	return IsValid(Contact.AttackerActor) && Contact.AttackerActor != GetOwner()
		&& GetCombatAction().Action == ELxCombatAction::Guard;
}

bool ULxCharacterDataTransactionComponent::GetBowNock(FVector& Position) const
{
	Position = FVector::ZeroVector;
	const auto* M = ResolveMovement();
	return M && M->CombatMotion->BowNock(Position);
}
