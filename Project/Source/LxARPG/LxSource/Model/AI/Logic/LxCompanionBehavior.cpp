#include "LxInstantCombatRuntime.h"

#include "Components/CapsuleComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"

namespace LxPartyAI
{
	/** 引擎导航和位置 API 使用厘米。 */
	constexpr float UnitsPerMeter = 100.00f;

	/** 两个角色贴近时的中心间距。 */
	float ContactRange(const ACharacter& A, const ACharacter& B)
	{
		return A.GetCapsuleComponent()->GetScaledCapsuleRadius() + B.GetCapsuleComponent()->GetScaledCapsuleRadius();
	}
}

void ALxAIController::AdvanceCompanionBehavior(ALxAICharacter& Self)
{
	const auto* Configuration = Cast<ULxCompanionBehaviorTree>(Self.GetCharacterBehaviorTree());
	if (!Configuration || !InstantCombat) return;
	if (bInstantSuspended)
	{
		bInstantSuspended = false;
		InstantCombat->Initialize(Self, *Configuration);
	}
	if (!Self.GetCharacterAttributeComponent()->IsCharacterAlive()) return;
	if (Self.GetCurrentHealthRatio() <= 0.00f)
	{
		InstantCombat->Dispatch(ELxInstantEvent::Death);
		// 防止自定义图漏接死亡动作，导致伙伴在零生命值下仍留在队伍中。
		if (Self.GetCharacterAttributeComponent()->IsCharacterAlive())
			Self.GetCharacterAttributeComponent()->SetCharacterDead();
		return;
	}
	auto* Leader = Self.GetPartyLeader();
	auto* Party = IsValid(Leader) ? Leader->GetCompanionComponent() : nullptr;
	const auto* Member = Party ? Party->FindMember(&Self) : nullptr;
	if (!Member)
	{
		if (InstantCombat->GetInstructionId().IsValid()) SuspendInstantCombat();
		return;
	}
	const uint32 OrderId = Member->OrderId;
	const bool bTeammate = Member->Kind == ELxCompanionKind::Teammate;
	const auto Order = bTeammate ? ELxSummonOrder::Guard : Member->Order;
	const double LeaderDistance = Self.GetDistanceTo(Leader) / LxPartyAI::UnitsPerMeter;
	ALxBaseCharacter* Target = nullptr;
	ELxInstantEvent Event = ELxInstantEvent::CompanionFollow;
	switch (Order)
	{
	case ELxSummonOrder::Guard:
	{
		if (LeaderDistance > Configuration->LeashMeters) bReturningToLeader = true;
		if (LeaderDistance <= Configuration->LeashMeters * 0.60) bReturningToLeader = false;
		if (!bReturningToLeader)
		{
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now >= NextAssistSearch)
			{
				NextAssistSearch = Now + 0.40;
				InstantEnemy = FLxCompanionCombat::FindEnemy(&Self, Configuration->AssistRadiusMeters);
			}
			auto* Candidate = Cast<ALxBaseCharacter>(InstantEnemy.Get());
			if (FLxCompanionCombat::CanAttack(&Self, Candidate) &&
				Leader->GetDistanceTo(Candidate) <= Configuration->LeashMeters * LxPartyAI::UnitsPerMeter)
				Target = Candidate;
		}
		Event = Target ? ELxInstantEvent::CompanionAssist :
			bTeammate ? ELxInstantEvent::CompanionFollow : ELxInstantEvent::SummonGuard;
		break;
	}
	case ELxSummonOrder::Follow: break;
	case ELxSummonOrder::Stay: Event = ELxInstantEvent::SummonStay; break;
	case ELxSummonOrder::MoveTo: Event = ELxInstantEvent::SummonMove; break;
	case ELxSummonOrder::Attack:
	case ELxSummonOrder::FightToDeath:
	case ELxSummonOrder::Detonate:
	{
		Target = Member->Target.Get();
		const bool bAttack = Order != ELxSummonOrder::Detonate;
		const bool bDead = IsValid(Target) && (!Target->GetCharacterAttributeComponent()->IsCharacterAlive() ||
			(Target->IsA<ALxAICharacter>() && CastChecked<ALxAICharacter>(Target)->GetCurrentHealthRatio() <= 0.00f));
		const bool bLocked = Order == ELxSummonOrder::FightToDeath && IsValid(Target) &&
			Self.ResolveBaseTargetRelation(Target) == ELxAITargetRelation::Hostile;
		const bool bOutOfRange = Order == ELxSummonOrder::Attack &&
			(LeaderDistance > Configuration->LeashMeters || (IsValid(Target) &&
				Leader->GetDistanceTo(Target) > Configuration->LeashMeters * LxPartyAI::UnitsPerMeter));
		if (bDead || bOutOfRange || ((bAttack || Member->bHasTarget) && !bLocked && !FLxCompanionCombat::CanAttack(&Self, Target)))
		{
			SuspendInstantCombat();
			Party->FinishOrder(&Self, OrderId, bAttack && bDead);
			return;
		}
		Event = !bAttack ? ELxInstantEvent::SummonDetonate :
			Order == ELxSummonOrder::FightToDeath ? ELxInstantEvent::SummonFightToDeath : ELxInstantEvent::SummonAttack;
		break;
	}
	}
	const TOptional<bool> Result = InstantCombat->AdvanceCompanionTask(Event, OrderId, Target);
	if (Result.IsSet() && IsValid(Party)) Party->FinishOrder(&Self, OrderId, Result.GetValue());
}

TOptional<bool> ULxInstantCombatRuntime::AdvanceCompanionTask(ELxInstantEvent Event, uint32 OrderId, AActor* Target)
{
	const bool bNewTask = Event != CompanionEvent || OrderId != CompanionOrderId || Enemy.Target.Get() != Target;
	SetEnemy(Target, Target ? Target->GetActorLocation() : FVector::ZeroVector);
	CompanionResult.Reset();
	if (bNewTask)
	{
		// 改令可以打断死战，也能把相同命令改向另一处。旧动作和结果均不得继续。
		PendingOutcome.Reset();
		EndInstruction(ELxInstantInstructionResult::Cancelled);
		bInterrupting = false;
		LoopEntry = Cursor = NAME_None;
		CompanionEvent = Event;
		CompanionOrderId = OrderId;
		NextPathAttempt = 0.00;
		Dispatch(Event, Enemy);
	}
	else Advance();
	return CompanionResult;
}

ELxInstantInstructionResult ULxInstantCombatRuntime::UpdateCompanionInstruction(const FLxInstantFlowNode& Node, double Now)
{
	using Result = ELxInstantInstructionResult;
	auto* Actor = GetSelf();
	const auto* Configuration = Cast<ULxCompanionBehaviorTree>(Tree);
	auto* Leader = Actor->GetPartyLeader();
	auto* Party = IsValid(Leader) ? Leader->GetCompanionComponent() : nullptr;
	const auto* Member = Party ? Party->FindMember(Actor) : nullptr;
	if (!Configuration || !Member || CompanionOrderId != Member->OrderId) return Result::Failed;
	auto* Behavior = Actor->GetCharacterBehaviorControlComponent();
	const float Range = Node.DistanceMeters * LxPartyAI::UnitsPerMeter;
	const FVector Here = Actor->GetActorLocation();
	const auto* AI = Cast<AAIController>(Actor->GetController());
	const bool bNavigating = bOwnsMove && AI && AI->GetMoveStatus() != EPathFollowingStatus::Idle;

	switch (Node.Command)
	{
	case ELxInstantCommand::HoldPosition:
		return CompanionEvent == ELxInstantEvent::SummonStay ? Result::Running : Result::Failed;
	case ELxInstantCommand::FollowLeader:
	{
		if (CompanionEvent != ELxInstantEvent::CompanionFollow && CompanionEvent != ELxInstantEvent::SummonGuard)
			return Result::Failed;
		// 进入间距后停止，超出额外 0.40 米才重新起步，避免队长缓行时频繁发出导航请求。
		const float Spacing = FMath::Max(LxPartyAI::ContactRange(*Actor, *Leader),
			FMath::Min(Range, Configuration->LeashMeters * LxPartyAI::UnitsPerMeter * 0.50f));
		const double Distance = FVector::Dist2D(Here, Leader->GetActorLocation());
		if (Distance <= Spacing && bOwnsMove)
		{
			Behavior->StopActiveMovement();
			bOwnsMove = false;
		}
		else if (!bNavigating && Distance > Spacing + 40.00 && Now >= NextPathAttempt)
		{
			NextPathAttempt = Now + 0.50;
			bOwnsMove = Behavior->RequestMoveToActor(Leader, Spacing, false);
		}
		return Result::Running;
	}
	case ELxInstantCommand::MoveToOrder:
	case ELxInstantCommand::DetonateAtOrder:
	{
		const bool bDetonate = Node.Command == ELxInstantCommand::DetonateAtOrder;
		if (CompanionEvent != (bDetonate ? ELxInstantEvent::SummonDetonate : ELxInstantEvent::SummonMove))
			return Result::Failed;
		const bool bArrived = bDetonate ? Party->IsAtDetonationPoint(*Member) :
			Member->bHasDestination && FVector::Dist2D(Here, Member->Destination) <= Range &&
			FMath::Abs(Here.Z - Member->Destination.Z) <= Actor->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Range;
		if (bArrived)
		{
			CompanionResult = true;
			return Result::Completed;
		}
		if (Now - InstructionStart < Node.DurationSeconds)
		{
			if (bNavigating) return Result::Running;
			if (!bOwnsMove)
			{
				const float Arrival = bDetonate ? FMath::Min(Range, 30.00f) : Range * 0.90f;
				if (bDetonate && Member->bHasTarget && IsValid(Member->Target))
					bOwnsMove = Behavior->RequestMoveToActor(Member->Target.Get(), Arrival, true);
				else if (!Member->bHasTarget && Member->bHasDestination)
					bOwnsMove = Behavior->RequestMoveToLocation(Member->Destination, Arrival);
				if (bOwnsMove) return Result::Running;
			}
		}
		// 超时、缺少导航或只走完了部分路径时，不能在错误位置自爆。
		CompanionResult = false;
		return Result::Failed;
	}
	case ELxInstantCommand::CompanionAttack: break;
	default: return Result::Failed;
	}
	auto* Target = Cast<ALxBaseCharacter>(Enemy.Target.Get());
	if (!FLxCompanionCombat::CanAttack(Actor, Target))
		return CompanionEvent == ELxInstantEvent::SummonFightToDeath ? Result::Running : Result::Failed;
	auto* Casting = Actor->GetSkillCastComponent();
	auto* Skills = Actor->GetSkillBackpackComponent();
	auto* Equipment = Actor->FindComponentByClass<ULxEquipmentVisualComponent>();
	if (!Casting || !Casting->IsSkillCastIdle() || Behavior->GetCurrentActionMotionSignal().CastId.IsValid())
		return Result::Running;
	FGameplayTag SkillTag = Node.Tag;
	float SkillRange = Range;
	bool bRangedMotion = false;
	auto* Skill = Skills && SkillTag.IsValid() && Now >= ReadyTimes.FindRef(SkillTag)
		? Skills->FindSkillItemByTagID(SkillTag) : nullptr;
	if (Skills && !SkillTag.IsValid() && Actor->IsSummonedCompanion())
	{
		// 驯服或复活的个体沿用原树攻击，装备和技能仍通过原角色模块执行。
		for (const auto& Row : Actor->GetInheritedSummonAttacks())
		{
			if (Now < ReadyTimes.FindRef(Row.Skill)) continue;
			Skill = Skills->FindSkillItemByTagID(Row.Skill);
			if (!Skill)
			{
				Skills->AddSkillItemsByTagID({Row.Skill});
				Skill = Skills->FindSkillItemByTagID(Row.Skill);
				if (!Skill) { ReadyTimes.Add(Row.Skill, Now + 10.00); continue; }
			}
			SkillTag = Row.Skill;
			SkillRange = Row.RangeMeters * LxPartyAI::UnitsPerMeter;
			bRangedMotion = Row.bRangedMotion;
			break;
		}
	}
	// 远程技能暂不可用时，只有贴近后才能使用近战或无武器攻击。
	const float Touch = LxPartyAI::ContactRange(*Actor, *Target);
	const float StrikeRange = FMath::Max(Touch + 10.00f, Skill ? SkillRange : FMath::Min(Range, Touch + 35.00f));
	const FVector Offset = Target->GetActorLocation() - Here;
	if (Offset.SizeSquared2D() > FMath::Square(StrikeRange) || FMath::Abs(Offset.Z) > StrikeRange)
	{
		if (CompanionEvent == ELxInstantEvent::SummonAttack && Now - InstructionStart >= Node.DurationSeconds)
		{
			CompanionResult = false;
			return Result::Failed;
		}
		if (!bNavigating && Now >= NextPathAttempt)
		{
			NextPathAttempt = Now + 0.50;
			bOwnsMove = Behavior->RequestMoveToActor(Target, FMath::Max(Touch, StrikeRange * 0.90f), false);
			if (!bOwnsMove && CompanionEvent == ELxInstantEvent::SummonAttack)
			{
				CompanionResult = false;
				return Result::Failed;
			}
		}
		return Result::Running;
	}
	if (bOwnsMove) { Behavior->StopActiveMovement(); bOwnsMove = false; }
	Behavior->SetDesiredFacingDirection(Offset);
	if (!bOwnsFacing) { Behavior->AddFacingControlRequest(); bOwnsFacing = true; }
	const FVector Facing = Offset.GetSafeNormal2D();
	if (!Facing.IsNearlyZero() && FVector::DotProduct(Facing, Actor->GetActorForwardVector()) < 0.90)
		return Result::Running;
	if (Skill)
	{
		const auto Context = Casting->MakeSkillCastContext(Actor, Target, Target->GetActorLocation(), true, Facing, !Facing.IsNearlyZero());
		if (bRangedMotion)
		{
			Behavior->SetBehaviorMotion(ELxCharacterMotionType::RangedAttack);
			bOwnsRangedMotion = true;
		}
		const bool bStarted = Equipment && Equipment->IsBasicAttackSkill(SkillTag)
			? Equipment->TryStartBasicAttack(SkillTag) : Casting->ReleaseSkillItemDirectly(Skill, Context);
		if (!bStarted)
		{
			if (bOwnsRangedMotion) Behavior->SetBehaviorMotion(ELxCharacterMotionType::None);
			bOwnsRangedMotion = false;
			ReadyTimes.Add(SkillTag, Now + 1.00);
			return Result::Running;
		}
	}
	else if (!Equipment || !Equipment->TryStartBasicAttack({}))
	{
		if (Equipment && (Equipment->HasMeleeWeapon() || Equipment->SupportsPunch())) return Result::Failed;
		if (Now < NextNaturalAttack) return Result::Running;
		NextNaturalAttack = Now + 1.00;
		return FLxCompanionCombat::Strike(Actor, Target, Configuration->UnarmedDamage) ? Result::Completed : Result::Failed;
	}
	OwnedCast = Behavior->GetCurrentActionMotionSignal().CastId;
	return OwnedCast.IsValid() ? Result::Running : Result::Completed;
}

