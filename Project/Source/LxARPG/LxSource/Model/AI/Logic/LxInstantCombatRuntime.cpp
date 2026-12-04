#include "LxInstantCombatRuntime.h"

#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "LxARPG/LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterLifecycleAttributeObject.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectCacheComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Item/DataType/Consumable/LxConsumable.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemEnmuType.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxDefenseTowerCharacter.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/NavigationSystem/LxAINavigationRegistry.h"
#include "LxARPG/LxSource/World/AINavigation/LxAIPointActor.h"
#include "LxARPG/LxSource/World/AINavigation/LxAIRouteActor.h"

namespace
{
	/** 将配置使用的米转换为引擎的厘米。 */
	constexpr double CentimetersPerMeter = 100.00;
	/** 此角色即时战斗实例专用的硬壳效果句柄。 */
	const FName ShellGuardEffect(TEXT("即时战斗硬壳防御"));
	/** 单轮只处理有限的即时节点，防止错误连接阻塞游戏线程。 */
	constexpr int32 MaxImmediateNodes = 64;
	/** 按稳定名称定位配置节点。 */
	template <typename T>
	const T* FindNode(const TArray<T>& Nodes, FName Id)
	{
		return Id.IsNone() ? nullptr : Nodes.FindByPredicate([Id](const T& Node) { return Node.Id == Id; });
	}
}

void ULxInstantCombatRuntime::Initialize(ALxAICharacter& InSelf, const ULxEventBehaviorTree& InTree)
{
	Self = &InSelf;
	Tree = &InTree;
	StateOrigin = InSelf.GetActorLocation();
	ApplyWeaponStance();
	Dispatch(ELxInstantEvent::Initialize);
}

ALxAICharacter* ULxInstantCombatRuntime::GetSelf() const
{
	return Self.Get();
}

void ULxInstantCombatRuntime::PauseForDriving()
{
	if (!InstructionId.IsValid()) return;
	if (OwnedCast.IsValid() || GetCommand() == ELxInstantCommand::TowerBeam)
	{
		// 动画和持续攻击不能冻结，交还控制后从当前流程重新选择指令。
		EndInstruction(ELxInstantInstructionResult::Cancelled);
		return;
	}
	if (bOwnsFacing && GetSelf())
		GetSelf()->GetCharacterBehaviorControlComponent()->RemoveFacingControlRequest(0.00f);
	bOwnsFacing = false;
}

void ULxInstantCombatRuntime::ResumeAfterDriving(double Seconds)
{
	if (!InstructionId.IsValid()) return;
	InstructionStart += Seconds;
	if (bFailureWaiting) FailureUntil += Seconds;
}

void ULxInstantCombatRuntime::Reset()
{
	ReadyTimes.Reset();
	WeakEnemy.Reset();
	PendingOutcome.Reset();
	EndInstruction(ELxInstantInstructionResult::Cancelled);
	if (ALxAICharacter* Actor = GetSelf(); Actor && (Cast<ULxInstantCombatTree>(Tree) || Cast<ULxCompanionBehaviorTree>(Tree)))
		Actor->GetCharacterBehaviorControlComponent()->SetInstantWeaponStance({});
	CompanionEvent = ELxInstantEvent::Initialize;
	CompanionResult.Reset();
	Enemy = {};
	LoopInput = InterruptInput = ActionInput = OutcomeInput = {};
	LoopEntry = NAME_None;
	Cursor = NAME_None;
	bInterrupting = false;
	State = ELxInstantState::Default;
	Tree = nullptr;
	Self.Reset();
}

bool ULxInstantCombatRuntime::CanInterrupt() const
{
	const auto* Active = Tree ? FindNode(Tree->BehaviorNodes, InstructionNode) : nullptr;
	return !bInterrupting && (!Active || Active->bCanInterrupt);
}

void ULxInstantCombatRuntime::SetEnemy(AActor* Target, const FVector& Location)
{
	Enemy.Target = Target;
	Enemy.Location = Location;
}

bool ULxInstantCombatRuntime::ApplyStateFlow(FName Entry)
{
	if (Entry.IsNone()) return true;
	ELxInstantState Next = State;
	bool bHasState = true;
	bool bExplicitExit = false;
	int32 Budget = MaxImmediateNodes;
	for (; !Entry.IsNone() && Budget > 0; --Budget)
	{
		const FLxInstantStateNode* Node = FindNode(Tree->StateNodes, Entry);
		if (!Node) return false;
		if (Node->bEnter)
		{
			if (bHasState || Node->State == ELxInstantState::AnyLiving) return false;
			Next = Node->State;
			bHasState = true;
		}
		else if (bHasState && Next != ELxInstantState::Dead &&
			(Node->State == Next || Node->State == ELxInstantState::AnyLiving))
		{
			bHasState = false;
			bExplicitExit = true;
		}
		else return false;
		Entry = Node->Next;
	}
	if (!Entry.IsNone()) return false;
	if (!bHasState) Next = ELxInstantState::Default;
	if (!bExplicitExit) return true;
	const ELxInstantState Previous = State;
	PendingOutcome.Reset();
	EndInstruction(ELxInstantInstructionResult::Cancelled);
	LoopEntry = NAME_None;
	Cursor = NAME_None;
	bInterrupting = false;
	State = Next;
	StateOrigin = GetSelf()->GetActorLocation();
	ApplyWeaponStance();
	UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 退出状态 %s，进入状态 %s"), *GetNameSafe(GetSelf()),
		*StaticEnum<ELxInstantState>()->GetNameStringByValue(static_cast<int64>(Previous)),
		*StaticEnum<ELxInstantState>()->GetNameStringByValue(static_cast<int64>(Next)));
	return true;
}

void ULxInstantCombatRuntime::Dispatch(ELxInstantEvent Event, const FLxInstantStimulus& Stimulus)
{
	if (!Tree || !GetSelf() || State == ELxInstantState::Dead) return;
	const auto* Route = Tree->Events.FindByPredicate([Event](const auto& Row) { return Row.Event == Event; });
	if (!Route) return;
	if (!ApplyStateFlow(Route->StateEntry)) return;
	const auto* Decision = SelectNode(Route->DecisionEntry, Tree->DecisionNodes, Stimulus);
	if (!Decision) return;
	if (Decision->Kind == ELxInstantNodeKind::Loop)
	{
		if (LoopEntry == Decision->Next) return;
		EndInstruction(ELxInstantInstructionResult::Cancelled);
		LoopEntry = Decision->Next;
		LoopInput = Stimulus;
		Cursor = LoopEntry;
		bInterrupting = false;
		UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 启动循环 %s"), *GetNameSafe(GetSelf()), *LoopEntry.ToString());
	}
	else if (Decision->Kind == ELxInstantNodeKind::Interrupt)
	{
		if (!CanInterrupt())
		{
			UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 拒绝打断，当前指令 %s"), *GetNameSafe(GetSelf()), *InstructionNode.ToString());
			return;
		}
		EndInstruction(ELxInstantInstructionResult::Cancelled);
		Cursor = Decision->Next;
		InterruptInput = Stimulus;
		bInterrupting = true;
		UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 接受打断 %s"), *GetNameSafe(GetSelf()), *Cursor.ToString());
	}
	Advance();
}

const FLxInstantFlowNode* ULxInstantCombatRuntime::SelectNode(FName Entry, const TArray<FLxInstantFlowNode>& Nodes,
	const FLxInstantStimulus& Stimulus) const
{
	for (int32 Step = 0; Step < MaxImmediateNodes; ++Step)
	{
		const FLxInstantFlowNode* Node = FindNode(Nodes, Entry);
		if (!Node) return nullptr;
		switch (Node->Kind)
		{
		case ELxInstantNodeKind::Loop:
		case ELxInstantNodeKind::Interrupt:
		case ELxInstantNodeKind::Command: return Node;
		case ELxInstantNodeKind::Distance:
		{
			const double Distance = FVector::Dist2D(GetSelf()->GetActorLocation(), ResolveLocation(Stimulus)) / CentimetersPerMeter;
			Entry = !(Stimulus.Target.IsValid() || Enemy.Target.IsValid()) || Distance > Node->FarMeters
				? Node->Far : Distance <= Node->NearMeters ? Node->Next : Node->Otherwise;
			break;
		}
		case ELxInstantNodeKind::MainHand:
		case ELxInstantNodeKind::OffHand:
		{
			const FGameplayTag SlotTag = Node->Kind == ELxInstantNodeKind::MainHand
				? FGameplayTag(LxTag_Item_Equipment_Weapon) : FGameplayTag(LxTag_Item_Equipment_Deputy);
			bool bMatches = false;
			if (auto* Equipment = GetSelf()->GetCharacterEquipmentComponent())
				for (const ULxItemSlotData* Slot : Equipment->GetEquipmentSlots())
					if (Slot && Slot->GetItemTypeTag().MatchesTag(SlotTag) && Slot->GetItem() &&
						Slot->GetItem()->ItemIDTag().MatchesTag(Node->Tag)) { bMatches = true; break; }
			Entry = bMatches ? Node->Next : Node->Otherwise;
			break;
		}
		case ELxInstantNodeKind::ConsumableAvailable:
			Entry = FindConsumable(Node->Tag) ? Node->Next : Node->Otherwise;
			break;
		case ELxInstantNodeKind::CurrentInstruction:
			Entry = InstructionId.IsValid() && GetCommand() == Node->Command ? Node->Next : Node->Otherwise;
			break;
		case ELxInstantNodeKind::SelfInvulnerable:
			Entry = GetSelf()->IsInvulnerable() ? Node->Next : Node->Otherwise;
			break;
		case ELxInstantNodeKind::Random:
		{
			float Roll = FMath::FRand();
			Entry = NAME_None;
			for (const auto& Branch : Node->Branches)
			{
				if (Branch.Probability <= 0.00f) continue;
				Entry = Branch.Next;
				Roll -= Branch.Probability;
				if (Roll < 0.00f) break;
			}
			break;
		}
		}
	}
	return nullptr;
}

ULxItemSlotData* ULxInstantCombatRuntime::FindConsumable(FGameplayTag Tag) const
{
	if (auto* Backpack = GetSelf()->GetCharacterBackpackComponent())
		for (ULxItemSlotData* Slot : Backpack->GetAllItems())
			if (auto* Item = Slot ? Cast<ULxConsumable>(Slot->GetItem()) : nullptr;
				Item && Item->ItemIsValid() && Item->ItemIDTag().MatchesTag(Tag)) return Slot;
	return nullptr;
}

FVector ULxInstantCombatRuntime::ResolveLocation(const FLxInstantStimulus& Stimulus) const
{
	return !Stimulus.Target.IsValid() || Stimulus.Target == Enemy.Target ? Enemy.Location : Stimulus.Location;
}

bool ULxInstantCombatRuntime::HasActionTarget() const
{
	const auto* Target = Cast<ALxBaseCharacter>(ActionInput.Target.Get());
	return Target && Target->GetCharacterAttributeComponent()->IsCharacterAlive();
}

void ULxInstantCombatRuntime::ApplyWeaponStance()
{
	if (ALxAICharacter* Actor = GetSelf(); Actor && (Cast<ULxInstantCombatTree>(Tree) || Cast<ULxCompanionBehaviorTree>(Tree)))
		Actor->GetCharacterBehaviorControlComponent()->SetInstantWeaponStance(State == ELxInstantState::Combat || bWeaponOverride);
}

ELxInstantCommand ULxInstantCombatRuntime::GetCommand() const
{
	const auto* Node = Tree ? FindNode(Tree->BehaviorNodes, InstructionNode) : nullptr;
	return Node ? Node->Command : ELxInstantCommand::Wait;
}

void ULxInstantCombatRuntime::Advance()
{
	if (!Tree || !GetSelf()) return;
	if (PendingOutcome.IsSet())
	{
		const auto Outcome = PendingOutcome.GetValue();
		PendingOutcome.Reset();
		Dispatch(Outcome, OutcomeInput);
		return;
	}
	const double Now = GetSelf()->GetWorld()->GetTimeSeconds();
	if (const auto* Active = FindNode(Tree->BehaviorNodes, InstructionNode))
	{
		ELxInstantInstructionResult Result = bFailureWaiting
			? (Now >= FailureUntil ? ELxInstantInstructionResult::Failed : ELxInstantInstructionResult::Running)
			: UpdateInstruction(*Active, Now);
		if (Result == ELxInstantInstructionResult::Failed && !bFailureWaiting && Active->FailureWaitSeconds > 0.00f)
		{
			bFailureWaiting = true;
			FailureUntil = Now + Active->FailureWaitSeconds;
			if (bOwnsMove) GetSelf()->GetCharacterBehaviorControlComponent()->StopActiveMovement();
			return;
		}
		if (Result == ELxInstantInstructionResult::Running) return;
		const FLxInstantStimulus CompletedInput = ActionInput;
		Cursor = Result == ELxInstantInstructionResult::Completed ? Active->Next : Active->Otherwise;
		EndInstruction(Result);
		if (State == ELxInstantState::Dead) { Cursor = LoopEntry = NAME_None; bInterrupting = false; return; }
		Dispatch(Result == ELxInstantInstructionResult::Completed ? ELxInstantEvent::CommandFinished : ELxInstantEvent::CommandFailed,
			CompletedInput);
		return;
	}
	if (Cursor.IsNone())
	{
		if (bInterrupting)
		{
			bInterrupting = false;
			UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 恢复循环 %s"), *GetNameSafe(GetSelf()), *LoopEntry.ToString());
		}
		Cursor = LoopEntry;
	}
	const FLxInstantStimulus& Input = bInterrupting ? InterruptInput : LoopInput;
	const auto* Node = SelectNode(Cursor, Tree->BehaviorNodes, !bInterrupting && Enemy.Target.IsValid() ? Enemy : Input);
	if (!Node) { Cursor = NAME_None; return; }
	BeginInstruction(*Node, Now);
}

void ULxInstantCombatRuntime::BeginInstruction(const FLxInstantFlowNode& Node, double Now)
{
	InstructionId = FGuid::NewGuid();
	InstructionNode = Node.Id;
	InstructionStart = Now;
	RotationIndex = 0;
	bOpeningDone = false;
	PhaseMinimumHealth = GetSelf()->GetCurrentHealthRatio();
	ActionInput = bInterrupting ? InterruptInput : (Enemy.Target.IsValid() ? Enemy : LoopInput);
	if (!ActionInput.Target.IsValid() && Enemy.Target.IsValid())
	{
		ActionInput.Target = Enemy.Target;
		ActionInput.Location = Enemy.Location;
	}
	UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 开始指令 %s"), *GetNameSafe(GetSelf()), *InstructionNode.ToString());
	// 执行由 Advance 统一提交结果；打断可在感知事件当帧启动动作。
	const auto Result = UpdateInstruction(Node, Now);
	if (Result == ELxInstantInstructionResult::Running) return;
	if (Result == ELxInstantInstructionResult::Failed && Node.FailureWaitSeconds > 0.00f)
	{
		bFailureWaiting = true;
		FailureUntil = Now + Node.FailureWaitSeconds;
		return;
	}
	const FLxInstantStimulus CompletedInput = ActionInput;
	Cursor = Result == ELxInstantInstructionResult::Completed ? Node.Next : Node.Otherwise;
	EndInstruction(Result);
	if (State == ELxInstantState::Dead) { Cursor = LoopEntry = NAME_None; bInterrupting = false; return; }
	// 仅在下一次推进处理下一条，阻止无耗时节点递归重启。
	PendingOutcome = Result == ELxInstantInstructionResult::Completed ? ELxInstantEvent::CommandFinished : ELxInstantEvent::CommandFailed;
	OutcomeInput = CompletedInput;
}

ELxInstantInstructionResult ULxInstantCombatRuntime::UpdateInstruction(const FLxInstantFlowNode& Node, double Now)
{
	using Result = ELxInstantInstructionResult;
	ALxAICharacter* Actor = GetSelf();
	auto* Behavior = Actor->GetCharacterBehaviorControlComponent();
	if (Node.Command == ELxInstantCommand::PerformancePhase) return UpdatePhase(Node, Now);
	if (Tree->IsA<ULxCompanionBehaviorTree>())
	{
		// 即使编辑了图，非战斗指令也不会启动攻击，自爆不能绕过伙伴组件。
		const bool bAttack = CompanionEvent == ELxInstantEvent::CompanionAssist ||
			CompanionEvent == ELxInstantEvent::SummonAttack || CompanionEvent == ELxInstantEvent::SummonFightToDeath;
		if ((!bAttack && (Node.Command == ELxInstantCommand::Melee || Node.Command == ELxInstantCommand::AttackSkill ||
			Node.Command == ELxInstantCommand::CompanionAttack)) ||
			(Node.Command == ELxInstantCommand::Die && Actor->GetCurrentHealthRatio() > 0.00f))
			return Result::Failed;
	}
	auto* Equipment = Actor->FindComponentByClass<ULxEquipmentVisualComponent>();
	const FVector Here = Actor->GetActorLocation();
	const FVector Target = ResolveLocation(ActionInput);
	const double Distance = FVector::Dist2D(Here, Target);
	const double Range = Node.DistanceMeters * CentimetersPerMeter;
	const double Elapsed = Now - InstructionStart;
	const bool bHasTarget = HasActionTarget();
	if (OwnedCast.IsValid())
	{
		const bool bTimedDefense = bOwnsBlock || bOwnsShellGuard;
		if (Behavior->GetCurrentActionMotionSignal().CastId != OwnedCast)
			return bTimedDefense ? Result::Failed : Result::Completed;
		return bTimedDefense && Now >= ActionDeadline ? Result::Completed : Result::Running;
	}
	if (Node.Command >= ELxInstantCommand::FollowLeader) return UpdateCompanionInstruction(Node, Now);
	/** 向当前指令持有的目标建立一个朝向引用。 */
	const auto Face = [&]()
	{
		if (!bHasTarget) return;
		Behavior->SetDesiredFacingDirection(Target - Here);
		if (!bOwnsFacing) { Behavior->AddFacingControlRequest(); bOwnsFacing = true; }
	};
	switch (Node.Command)
	{
	case ELxInstantCommand::TowerBeam:
		if (auto* Tower = Cast<ALxDefenseTowerCharacter>(Actor))
		{
			Tower->UpdateTargets();
			return Result::Running;
		}
		return Result::Failed;
	case ELxInstantCommand::WanderPoint:
	case ELxInstantCommand::WanderRoute:
		return UpdateWander(Node, Elapsed);
	case ELxInstantCommand::Interact:
	{
		const auto* Interaction = Actor->FindComponentByClass<ULxInteractableComponent>();
		const AActor* Player = Interaction ? Interaction->GetNpcConversationTarget() : nullptr;
		if (!Player) return bOwnsFacing ? Result::Completed : Result::Failed;
		Behavior->SetDesiredFacingDirection(Player->GetActorLocation() - Here);
		if (!bOwnsFacing)
		{
			Behavior->AddFacingControlRequest();
			bOwnsFacing = true;
		}
		return Result::Running;
	}
	case ELxInstantCommand::Wait:
	case ELxInstantCommand::Alert:
		if (Node.Command == ELxInstantCommand::Alert) Face();
		return Elapsed >= Node.DurationSeconds ? Result::Completed : Result::Running;
	case ELxInstantCommand::Approach:
	case ELxInstantCommand::FleePoint:
	case ELxInstantCommand::FleeAway:
	case ELxInstantCommand::PatrolSpawn:
	case ELxInstantCommand::ReturnToSpawn:
	{
		if (Actor->GetFieldEncounter().bRiftEmpowered &&
			(Node.Command == ELxInstantCommand::FleePoint || Node.Command == ELxInstantCommand::FleeAway))
			return Result::Failed;
		const bool bApproach = Node.Command == ELxInstantCommand::Approach;
		if (bApproach && !bHasTarget) return Result::Failed;
		if (bApproach && Distance <= Range) return Result::Completed;
		if (Elapsed >= Node.DurationSeconds) return Result::Failed;
		FVector Destination = bApproach ? Target : Node.DestinationMeters * CentimetersPerMeter;
		if (Node.Command == ELxInstantCommand::FleeAway)
		{
			FVector Away = ActionInput.bEscapeIsPoint ? (ActionInput.Escape - Here).GetSafeNormal2D()
				: bHasTarget ? (Here - Target).GetSafeNormal2D() : -Actor->GetActorForwardVector();
			if (Away.IsNearlyZero()) Away = -Actor->GetActorForwardVector();
			Destination = bOwnsMove ? MoveDestination : ActionInput.bEscapeIsPoint ? ActionInput.Escape : Here + Away * Range;
		}
		double Arrival = bApproach ? Range * 0.80 : 30.00;
		if (Node.Command == ELxInstantCommand::ReturnToSpawn || Node.Command == ELxInstantCommand::PatrolSpawn)
		{
			const auto* SpawnPoint = Actor->GetSpawnPoint();
			if (!SpawnPoint) return Result::Failed;
			const FVector Center = SpawnPoint->GetWorldCenter();
			const double Radius = SpawnPoint->GetRangeRadiusCentimeters();
			if (Node.Command == ELxInstantCommand::ReturnToSpawn)
			{
				Destination = Center;
				Arrival = FMath::Max(30.00, Radius * 0.70);
			}
			else if (bOwnsMove)
			{
				Destination = MoveDestination;
			}
			else
			{
				auto* Navigation = UNavigationSystemV1::GetCurrent(Actor->GetWorld());
				FNavLocation Point;
				if (!Navigation || !Navigation->GetRandomReachablePointInRadius(Center, Radius, Point))
					return Result::Failed;
				Destination = Point.Location;
			}
		}
		if (!bApproach && FVector::Dist2D(Here, Destination) <= Arrival) return Result::Completed;
		if (bApproach) Face();
		if (!bOwnsMove || FVector::DistSquared2D(Destination, MoveDestination) > FMath::Square(50.00))
		{
			bOwnsMove = Behavior->RequestMoveToLocation(Destination, Arrival);
			MoveDestination = Destination;
			if (!bOwnsMove) return Result::Failed;
		}
		const auto* Controller = Cast<AAIController>(Actor->GetController());
		return Controller && Controller->GetMoveStatus() != EPathFollowingStatus::Idle ? Result::Running : Result::Failed;
	}
	case ELxInstantCommand::Die:
	{
		auto* Attributes = Actor->GetCharacterAttributeComponent();
		if (auto* Lifecycle = Attributes->GetLifecycleAttributeObject()) Lifecycle->SetDeferDeathForAI(false);
		Attributes->SetCharacterDead();
		return Result::Completed;
	}
	case ELxInstantCommand::ShellGuard:
	{
		auto* Cache = Actor->GetCharacterEffectComponent()->GetCacheModule();
		if (!Cache || !Actor->GetSkillCastComponent()->IsSkillCastIdle() ||
			Behavior->GetCurrentActionMotionSignal().CastId.IsValid()) return Result::Failed;
		Face();
		FLxEffectPackage Package;
		Package.SourceContext.SourceType = ELxEffectPackageSource::Skill;
		Package.SourceContext.SourceActor = Actor;
		Package.SourceContext.SourceObject = this;
		auto& Armor = Package.AttributeModifierEffects.AddDefaulted_GetRef();
		Armor.AttributeIDTag = LxTag_Attribute_Combat_Armor;
		Armor.ModifierTarget = ELxAttributeModifierTarget::ToValue;
		Armor.ModifierOperation = ELxAttributeModifierOperation::AddValue;
		Armor.ModifierValue = FMath::Max(0.00f, Node.ShellArmorBonus);
		if (!Cache->ApplyOrUpdateCachedEffectPackage(ShellGuardEffect, Package)) return Result::Failed;
		bOwnsShellGuard = true;
		OwnedCast = FGuid::NewGuid();
		ActionDeadline = Now + Node.DurationSeconds;
		Actor->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(OwnedCast, {}, ELxCharacterMotionType::Defend);
		return Result::Running;
	}
	case ELxInstantCommand::Consumable:
	{
		auto* Slot = FindConsumable(Node.Tag);
		if (!Slot) return Result::Failed;
		auto* Item = Slot->GetItem();
		const auto Count = Item->ItemCount();
		Slot->ItemUse();
		return Item->ItemCount() < Count ? Result::Completed : Result::Failed;
	}
	default: break;
	}
	if (!Equipment) return Result::Failed;
	if (Node.Command == ELxInstantCommand::Dodge)
	{
		const FVector Direction = ActionInput.bEscapeIsPoint ? ActionInput.Escape - Here : ActionInput.Escape;
		const FVector Facing = ActionInput.Target == Enemy.Target && Enemy.Target.IsValid()
			? Enemy.Location - Here : ActionInput.FacingLocation.IsSet() ? *ActionInput.FacingLocation - Here
			: Enemy.Target.IsValid() ? Enemy.Location - Here : Actor->GetActorForwardVector();
		if (!Equipment->TrySideHop(Facing, Direction, Node.DurationSeconds, Node.DistanceMeters)) return Result::Failed;
	}
	else
	{
		if ((Node.Command == ELxInstantCommand::Melee || Node.Command == ELxInstantCommand::AttackSkill) &&
			(!bHasTarget || Distance > Range)) return Result::Failed;
		Face();
		// 转向先于真实出招，避免移动结束时朝旧方向挥剑。
		const FVector Facing = (Target - Here).GetSafeNormal2D();
		if (bHasTarget && !Facing.IsNearlyZero() && FVector::DotProduct(Facing, Actor->GetActorForwardVector()) < 0.90)
			return Elapsed < Node.DurationSeconds ? Result::Running : Result::Failed;
		bWeaponOverride = true;
		ApplyWeaponStance();
		if (Node.Command == ELxInstantCommand::Shield)
		{
			Equipment->SetBlocking(true);
			bOwnsBlock = Equipment->IsHoldingShield();
			if (!bOwnsBlock) return Result::Failed;
			ActionDeadline = Now + Node.DurationSeconds;
		}
		else if (Node.Command == ELxInstantCommand::Melee)
		{
			// 每条指令只启动一招，下一招由循环重新下发。
			if (!Equipment->TryStartBasicAttack(Node.Tag)) return Result::Failed;
		}
		else
		{
			auto* Skills = Actor->GetSkillBackpackComponent();
			auto* Cast = Actor->GetSkillCastComponent();
			if (!Skills || !Cast || !Node.Tag.IsValid()) return Result::Failed;
			if (!Skills->FindSkillItemByTagID(Node.Tag)) Skills->AddSkillItemsByTagID({Node.Tag});
			auto* Item = Skills->FindSkillItemByTagID(Node.Tag);
			const auto Context = Cast->MakeSkillCastContext(Actor, ActionInput.Target.Get(), Target, bHasTarget, Facing, !Facing.IsNearlyZero());
			if (Node.Command == ELxInstantCommand::AttackSkill && Node.bUseRangedAttackMotion)
			{
				Behavior->SetBehaviorMotion(ELxCharacterMotionType::RangedAttack);
				bOwnsRangedMotion = true;
			}
			if (!Item || !Cast->ReleaseSkillItemDirectly(Item, Context))
			{
				if (bOwnsRangedMotion) Behavior->SetBehaviorMotion(ELxCharacterMotionType::None);
				bOwnsRangedMotion = false;
				return Result::Failed;
			}
		}
	}
	OwnedCast = Behavior->GetCurrentActionMotionSignal().CastId;
	return OwnedCast.IsValid() ? Result::Running : Result::Completed;
}

ELxInstantInstructionResult ULxInstantCombatRuntime::UpdatePhase(const FLxInstantFlowNode& Node, double Now)
{
	using Result = ELxInstantInstructionResult;
	auto* Actor = GetSelf();
	auto* CastModule = Actor->GetSkillCastComponent();
	auto* Backpack = Actor->GetSkillBackpackComponent();
	auto* Behavior = Actor->GetCharacterBehaviorControlComponent();
	PhaseMinimumHealth = FMath::Min(PhaseMinimumHealth, Actor->GetCurrentHealthRatio());
	if (!CastModule || !Backpack) return Result::Failed;
	if (OwnedCast.IsValid())
	{
		double ReleasedAt;
		if (CastModule->GetSuccessfulReleaseTime(OwnedCast, ReleasedAt))
		{
			if (!bOpeningDone && PendingSkill.Skill == Node.OpeningSkill) bOpeningDone = true;
			else ReadyTimes.Add(PendingSkill.Skill, ReleasedAt + PendingSkill.Cooldown);
		}
		if (!CastModule->IsSkillCastIdle() || Behavior->GetCurrentActionMotionSignal().CastId == OwnedCast)
			return Result::Running;
		OwnedCast.Invalidate();
	}
	if (!CastModule->IsSkillCastIdle()) return Result::Running;
	const bool bOpening = Node.OpeningSkill.IsValid() && !bOpeningDone;
	if (!bOpening && !Node.Next.IsNone() && PhaseMinimumHealth <= Node.ExitHealth) return Result::Completed;
	const auto* Performance = Cast<ULxPerformanceTree>(Tree);
	if (Performance && Performance->ChaseRadiusMeters > 0.00f && Enemy.Target.IsValid())
	{
		float AttackRange = 0.00f;
		for (const auto& Row : Node.Rotation) AttackRange = FMath::Max(AttackRange, Row.Range);
		if (bOpening) AttackRange = Node.bOpeningOnSelf ? 0.00f : Node.DistanceMeters;
		const float RangeCm = AttackRange * CentimetersPerMeter;
		const bool bApproach = RangeCm > 0.00f &&
			FVector::DistSquared2D(Actor->GetActorLocation(), Enemy.Target->GetActorLocation()) > FMath::Square(RangeCm);
		if (bApproach)
		{
			if (!Behavior->IsNavigationMoving() || ChaseTarget != Enemy.Target)
			{
				ChaseTarget = Enemy.Target;
				bOwnsMove = Behavior->RequestMoveToActor(Enemy.Target.Get(), RangeCm * 0.90f, false);
			}
		}
		else if (bOwnsMove)
		{
			Behavior->StopActiveMovement();
			bOwnsMove = false;
		}
	}
	/** 只向有效且在施法范围内的目标提交已就绪的技能。 */
	const auto TryCast = [&](const FLxPerformanceSkill& Row, AActor* Target)
	{
		if (!Target || (!Row.bBasicAttack && !Row.Skill.IsValid()) || (!bOpening && Now < ReadyTimes.FindRef(Row.Skill)) || Now < InstructionStart + Row.Delay) return false;
		const FVector Location = Target->GetActorLocation();
		const FVector Offset = Location - Actor->GetActorLocation();
		if (Offset.SizeSquared2D() > FMath::Square(Row.Range * CentimetersPerMeter)) return false;
		if (bOwnsMove) { Behavior->StopActiveMovement(); bOwnsMove = false; }
		if (Target != Actor)
		{
			Behavior->SetDesiredFacingDirection(Offset);
			if (!bOwnsFacing) { Behavior->AddFacingControlRequest(); bOwnsFacing = true; }
		}
		if (Row.bBasicAttack)
		{
			auto* Equipment = Actor->FindComponentByClass<ULxEquipmentVisualComponent>();
			if (!Equipment || !Equipment->TryStartBasicAttack(Row.Skill)) return false;
			OwnedCast = Behavior->GetCurrentActionMotionSignal().CastId;
			PendingSkill = Row;
			// 徒手动作使用动作系统，不经过技能释放通知。
			if (!CastModule->GetHeldAnimationCastId().IsValid()) ReadyTimes.Add(Row.Skill, Now + Row.Cooldown);
			return true;
		}
		auto* Item = Backpack->FindSkillItemByTagID(Row.Skill);
		if (!Item) { Backpack->AddSkillItemsByTagID({Row.Skill}); Item = Backpack->FindSkillItemByTagID(Row.Skill); }
		const auto Context = CastModule->MakeSkillCastContext(Actor, Target, Location, true, Offset.GetSafeNormal2D(), !Offset.IsNearlyZero());
		if (!Item || !CastModule->ReleaseSkillItemDirectly(Item, Context)) return false;
		OwnedCast = CastModule->GetHeldAnimationCastId();
		PendingSkill = Row;
		return true;
	};
	if (bOpening)
	{
		FLxPerformanceSkill Opening;
		Opening.Skill = Node.OpeningSkill;
		Opening.Cooldown = 0.00f;
		Opening.Range = Node.DistanceMeters;
		TryCast(Opening, Node.bOpeningOnSelf ? Actor : Enemy.Target.Get());
		return Result::Running;
	}
	if (WeakRatio <= Node.ReactionHealth && TryCast(Node.Reaction, WeakEnemy.Get())) return Result::Running;
	for (int32 Step = 0; Step < Node.Rotation.Num(); ++Step)
	{
		const int32 Index = (RotationIndex + Step) % Node.Rotation.Num();
		if (TryCast(Node.Rotation[Index], Enemy.Target.Get()))
		{
			RotationIndex = (Index + 1) % Node.Rotation.Num();
			break;
		}
	}
	return Result::Running;
}

ELxInstantInstructionResult ULxInstantCombatRuntime::UpdateWander(const FLxInstantFlowNode& Node, double Elapsed)
{
	using Result = ELxInstantInstructionResult;
	ALxAICharacter* Actor = GetSelf();
	auto* Behavior = Actor->GetCharacterBehaviorControlComponent();
	constexpr double ArrivalRadius = 0.30 * CentimetersPerMeter;
	const bool bRoute = Node.Command == ELxInstantCommand::WanderRoute;
	if (!bOwnsMove)
	{
		const auto* Subsystem = ULxGameInstanceSubsystem::GetInstance(Actor->GetWorld());
		auto* Registry = Subsystem ? Subsystem->GetAINavigationRegistry() : nullptr;
		if (!Registry) return Result::Failed;
		if (bRoute)
		{
			const ALxAIRouteActor* Route = Registry->FindRoute(Actor, Node.WanderRouteId);
			if (!Route || Route->GetRoutePointCount() == 0) return Result::Failed;
			int32& Index = NextWanderRoutePoint.FindOrAdd(Node.WanderRouteId);
			Index %= Route->GetRoutePointCount();
			if (!Route->GetWorldRoutePoint(Index, MoveDestination)) return Result::Failed;
		}
		else
		{
			const ALxAIPointActor* Point = Registry->FindPoint(Actor, Node.WanderPointId);
			auto* Navigation = UNavigationSystemV1::GetCurrent(Actor->GetWorld());
			FNavLocation Destination;
			if (!Point || !Navigation || !Navigation->GetRandomReachablePointInRadius(
				Point->GetWorldCenter(), Point->GetRangeRadiusCentimeters(), Destination)) return Result::Failed;
			MoveDestination = Destination.Location;
		}
		if (FVector::Dist2D(Actor->GetActorLocation(), MoveDestination) > ArrivalRadius)
		{
			bOwnsMove = Behavior->RequestMoveToLocation(MoveDestination, ArrivalRadius);
			if (!bOwnsMove) return Result::Failed;
		}
	}
	if (FVector::Dist2D(Actor->GetActorLocation(), MoveDestination) <= ArrivalRadius)
	{
		if (bRoute) ++NextWanderRoutePoint.FindChecked(Node.WanderRouteId);
		return Result::Completed;
	}
	return Elapsed < Node.DurationSeconds && Behavior->IsNavigationMoving() ? Result::Running : Result::Failed;
}

void ULxInstantCombatRuntime::EndInstruction(ELxInstantInstructionResult Result)
{
	if (!InstructionId.IsValid()) return;
	if (ALxAICharacter* Actor = GetSelf())
	{
		auto* Behavior = Actor->GetCharacterBehaviorControlComponent();
		if (bOwnsMove) Behavior->StopActiveMovement();
		if (bOwnsFacing) Behavior->RemoveFacingControlRequest(0.00f);
		if (bOwnsRangedMotion) Behavior->SetBehaviorMotion(ELxCharacterMotionType::None);
		if (GetCommand() == ELxInstantCommand::TowerBeam)
			if (auto* Tower = Cast<ALxDefenseTowerCharacter>(Actor)) Tower->ClearBeams();
		if (bOwnsShellGuard)
		{
			if (auto* Cache = Actor->GetCharacterEffectComponent()->GetCacheModule())
				Cache->RemoveCachedEffectPackage(ShellGuardEffect);
			if (Behavior->GetCurrentActionMotionSignal().CastId == OwnedCast)
				Actor->GetCharacterCombatComponent()->RequestStopSkillActionAnimation();
		}
		else if (auto* Equipment = Actor->FindComponentByClass<ULxEquipmentVisualComponent>())
		{
			if (Result == ELxInstantInstructionResult::Cancelled && OwnedCast.IsValid())
				Equipment->CancelInstantAction(OwnedCast);
			else if (bOwnsBlock && Behavior->GetCurrentActionMotionSignal().CastId == OwnedCast)
				Equipment->SetBlocking(false);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("即时战斗：%s 结束指令 %s（%s）"), *GetNameSafe(GetSelf()), *InstructionNode.ToString(),
		Result == ELxInstantInstructionResult::Cancelled ? TEXT("取消") :
		Result == ELxInstantInstructionResult::Failed ? TEXT("失败") : TEXT("完成"));
	InstructionId.Invalidate();
	InstructionNode = NAME_None;
	OwnedCast.Invalidate();
	bOwnsMove = bOwnsFacing = bOwnsBlock = bWeaponOverride = bFailureWaiting = false;
	bOwnsShellGuard = bOwnsRangedMotion = false;
	ApplyWeaponStance();
}
