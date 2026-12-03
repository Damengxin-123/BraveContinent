#include "LxInstantCombatTree.h"
#include "LxSource/Model/Skill/Logic/Skill/LxRuneSkillCompiler.h"

bool ULxInstantCombatTree::ValidateConfiguration(FText& Error) const
{
	if (!Perception.ValidateConfiguration(Error)) return false;
	if (!FMath::IsFinite(AttackAnimationRate) || AttackAnimationRate < 0.10f || AttackAnimationRate > 3.00f)
	{
		Error = FText::FromString(TEXT("攻击和施法播放倍率必须在 0.10 到 3.00 之间"));
		return false;
	}
	return Super::ValidateConfiguration(Error);
}

bool ULxEventBehaviorTree::SupportsEvent(ELxInstantEvent Event) const
{
	if (IsA<ULxCompanionBehaviorTree>())
		return Event == ELxInstantEvent::Initialize || Event == ELxInstantEvent::Death ||
			Event == ELxInstantEvent::CommandFinished || Event == ELxInstantEvent::CommandFailed ||
			Event == ELxInstantEvent::CompanionFollow || Event == ELxInstantEvent::CompanionAssist ||
			(IsA<ULxSummonBehaviorTree>() && Event >= ELxInstantEvent::SummonGuard && Event <= ELxInstantEvent::SummonDetonate);
	if (Event >= ELxInstantEvent::CompanionFollow) return false;
	if (IsA<ULxPerformanceTree>()) return Event == ELxInstantEvent::EnemyFound || Event == ELxInstantEvent::Initialize || Event == ELxInstantEvent::Death;
	if (!IsA<ULxNpcBehaviorTree>()) return Event != ELxInstantEvent::InteractionTriggered;
	return Event == ELxInstantEvent::Initialize || Event == ELxInstantEvent::InteractionTriggered ||
		Event == ELxInstantEvent::Death || Event == ELxInstantEvent::CommandFinished || Event == ELxInstantEvent::CommandFailed;
}

bool ULxEventBehaviorTree::SupportsNode(ELxInstantNodeKind Kind) const
{
	if (IsA<ULxPerformanceTree>()) return Kind == ELxInstantNodeKind::Loop || Kind == ELxInstantNodeKind::Command;
	if (!IsA<ULxNpcBehaviorTree>()) return true;
	return Kind == ELxInstantNodeKind::SelfInvulnerable || Kind == ELxInstantNodeKind::Random ||
		Kind == ELxInstantNodeKind::Loop || Kind == ELxInstantNodeKind::Interrupt || Kind == ELxInstantNodeKind::Command;
}

bool ULxEventBehaviorTree::SupportsCommand(ELxInstantCommand Command) const
{
	if (IsA<ULxCompanionBehaviorTree>())
		return Command == ELxInstantCommand::FollowLeader || Command == ELxInstantCommand::CompanionAttack ||
			Command == ELxInstantCommand::Wait || Command == ELxInstantCommand::Die ||
			Command == ELxInstantCommand::Shield || Command == ELxInstantCommand::Consumable ||
			Command == ELxInstantCommand::Melee || Command == ELxInstantCommand::AttackSkill ||
			(IsA<ULxSummonBehaviorTree>() && Command >= ELxInstantCommand::HoldPosition && Command <= ELxInstantCommand::DetonateAtOrder);
	if (Command >= ELxInstantCommand::FollowLeader) return false;
	if (IsA<ULxPerformanceTree>()) return Command == ELxInstantCommand::PerformancePhase || Command == ELxInstantCommand::Wait || Command == ELxInstantCommand::FleePoint || Command == ELxInstantCommand::Die;
	if (Command == ELxInstantCommand::PerformancePhase) return false;
	const bool bNpcCommand = Command == ELxInstantCommand::WanderPoint || Command == ELxInstantCommand::WanderRoute ||
		Command == ELxInstantCommand::Interact;
	return IsA<ULxNpcBehaviorTree>() ? bNpcCommand || Command == ELxInstantCommand::Wait || Command == ELxInstantCommand::FleePoint
		: !bNpcCommand;
}

bool ULxEventBehaviorTree::ValidateConfiguration(FText& Error) const
{
	/** 返回可在编辑器或日志中定位的配置错误。 */
	const auto Fail = [&Error](const FString& Message)
	{
		Error = FText::FromString(Message);
		return false;
	};
	TMap<FName, const FLxInstantStateNode*> States;
	for (const auto& Node : StateNodes)
	{
		if (Node.Id.IsNone() || States.Contains(Node.Id) || (Node.bEnter && Node.State == ELxInstantState::AnyLiving))
			return Fail(FString::Printf(TEXT("状态节点标识或操作无效：%s"), *Node.Id.ToString()));
		States.Add(Node.Id, &Node);
	}
	for (const auto& Node : StateNodes)
		if (!Node.Next.IsNone() && !States.Contains(Node.Next)) return Fail(TEXT("状态后继节点不存在"));
	TMap<FName, const FLxInstantFlowNode*> Decisions, Behaviors;
	/** 收集同一区域的节点，并验证节点类型与参数。 */
	const auto AddFlow = [this, &Fail](const auto& Nodes, auto& Map, bool bExecution)
	{
		for (const auto& Node : Nodes)
		{
			if (Node.Id.IsNone() || Map.Contains(Node.Id))
				return Fail(FString::Printf(TEXT("流程节点标识缺失或重复：%s"), *Node.Id.ToString()));
			if (!SupportsNode(Node.Kind) || ((Node.Kind == ELxInstantNodeKind::Command || Node.Kind == ELxInstantNodeKind::CurrentInstruction)
				&& !SupportsCommand(Node.Command)))
				return Fail(FString::Printf(TEXT("此类型的行为树不支持节点：%s"), *Node.Id.ToString()));
			if ((bExecution && (Node.Kind == ELxInstantNodeKind::Loop || Node.Kind == ELxInstantNodeKind::Interrupt ||
				Node.Kind == ELxInstantNodeKind::CurrentInstruction)) ||
				(!bExecution && Node.Kind == ELxInstantNodeKind::Command))
				return Fail(FString::Printf(TEXT("节点位于错误的配置区域：%s"), *Node.Id.ToString()));
			if (Node.Kind == ELxInstantNodeKind::Distance &&
				(!FMath::IsFinite(Node.NearMeters) || !FMath::IsFinite(Node.FarMeters) ||
					Node.NearMeters < 0.00f || Node.FarMeters <= Node.NearMeters))
				return Fail(TEXT("近距离分界须小于远距离分界"));
			if (Node.Kind == ELxInstantNodeKind::Command &&
				(!FMath::IsFinite(Node.DurationSeconds) || Node.DurationSeconds <= 0.00f ||
					!FMath::IsFinite(Node.FailureWaitSeconds) || Node.FailureWaitSeconds < 0.00f ||
					!FMath::IsFinite(Node.DistanceMeters) || Node.DistanceMeters <= 0.00f))
				return Fail(TEXT("行为指令的距离或时间无效"));
			if (Node.Kind == ELxInstantNodeKind::Command &&
				((Node.Command == ELxInstantCommand::WanderPoint && !Node.WanderPointId.IsValid()) ||
				 (Node.Command == ELxInstantCommand::WanderRoute && !Node.WanderRouteId.IsValid())))
				return Fail(TEXT("闲逛指令需要有效的导航点或路线标识"));
			if (Node.Kind == ELxInstantNodeKind::Command && Node.Command == ELxInstantCommand::PerformancePhase)
			{
				/** 检查技能行可用性与时间、距离范围。 */
				const auto ValidRow = [](const FLxPerformanceSkill& Row)
				{
					return (Row.bBasicAttack || Row.Skill.IsValid()) && FMath::IsFinite(Row.Delay) && Row.Delay >= 0.00f &&
						FMath::IsFinite(Row.Cooldown) && Row.Cooldown >= 0.00f && FMath::IsFinite(Row.Range) && Row.Range > 0.00f;
				};
				if (!FMath::IsWithinInclusive(Node.ExitHealth, 0.00f, 1.00f) ||
					!FMath::IsWithinInclusive(Node.ReactionHealth, 0.00f, 1.00f) ||
					((Node.Reaction.bBasicAttack || Node.Reaction.Skill.IsValid()) && !ValidRow(Node.Reaction)) ||
					Node.Rotation.ContainsByPredicate([&](const auto& Row) { return !ValidRow(Row); }))
					return Fail(FString::Printf(TEXT("阶段血线或技能行配置无效：%s"), *Node.Id.ToString()));
			}
			Map.Add(Node.Id, &Node);
		}
		return true;
	};
	if (!AddFlow(DecisionNodes, Decisions, false) || !AddFlow(BehaviorNodes, Behaviors, true)) return false;
	/** 校验各分支只能跳转到可用的节点。 */
	const auto ValidateLinks = [&Fail, &Behaviors](const auto& Map)
	{
		for (const auto& Pair : Map)
		{
			const FLxInstantFlowNode& Node = *Pair.Value;
			if (Node.Kind == ELxInstantNodeKind::Loop || Node.Kind == ELxInstantNodeKind::Interrupt)
			{
				if (!Behaviors.Contains(Node.Next)) return Fail(TEXT("循环或打断需要连接执行入口"));
				continue;
			}
			for (const FName Link : {Node.Next, Node.Otherwise, Node.Far})
				if (!Link.IsNone() && !Map.Contains(Link)) return Fail(FString::Printf(TEXT("流程节点不存在：%s"), *Link.ToString()));
			if (Node.Kind != ELxInstantNodeKind::Random) continue;
			double Sum = 0.00;
			for (const auto& Branch : Node.Branches)
			{
				if (!Map.Contains(Branch.Next) || !FMath::IsFinite(Branch.Probability) ||
					Branch.Probability < 0.00f || Branch.Probability > 1.00f)
					return Fail(TEXT("随机分支的目标或概率无效"));
				Sum += Branch.Probability;
			}
			if (Node.Branches.Num() < 2 || !FMath::IsNearlyEqual(Sum, 1.00, 0.0001))
				return Fail(TEXT("随机节点至少连接两个分支，概率之和必须为 1.00"));
		}
		return true;
	};
	if (!ValidateLinks(Decisions) || !ValidateLinks(Behaviors)) return false;
	TSet<ELxInstantEvent> Routed;
	for (const auto& Route : Events)
	{
		if (!SupportsEvent(Route.Event) || Routed.Contains(Route.Event) || (!Route.StateEntry.IsNone() && !States.Contains(Route.StateEntry)) ||
			(!Route.DecisionEntry.IsNone() && !Decisions.Contains(Route.DecisionEntry)))
			return Fail(TEXT("事件入口重复或连接目标不存在"));
		Routed.Add(Route.Event);
	}
	if (!Routed.Contains(ELxInstantEvent::Initialize) || !Routed.Contains(ELxInstantEvent::Death))
		return Fail(TEXT("需要配置初始化和死亡入口"));
	Error = FText::GetEmpty();
	return true;
}

bool ULxPerformanceTree::ValidateConfiguration(FText& Error) const
{
	if (!Super::ValidateConfiguration(Error) || !Perception.ValidateConfiguration(Error)) return false;
	if (!FMath::IsFinite(ChaseRadiusMeters) || ChaseRadiusMeters < 0.00f ||
		!FMath::IsFinite(HomeToleranceMeters) || HomeToleranceMeters <= 0.00f ||
		!FMath::IsFinite(RecoverySeconds) || RecoverySeconds < 0.10f)
	{
		Error = FText::FromString(TEXT("追击范围、归位容差或回复间隔无效。"));
		return false;
	}
	if (ChaseRadiusMeters == 0.00f) return true;
	if (RecoveryRune.Effect != TEXT("VitalRenewal"))
	{
		Error = FText::FromString(TEXT("归位回复需要使用生命复苏符文（VitalRenewal）。"));
		return false;
	}
	FLxRuneSkillRecipe Recipe;
	Recipe.Stages.Add(RecoveryRune);
	TArray<FName> Available = RecoveryRune.Modifiers;
	Available.Add(RecoveryRune.Effect);
	return LxRuneSkill::Validate(Recipe, Available, false, Error);
}

ULxPerformanceTree::ULxPerformanceTree()
{
	RecoveryRune.Effect = TEXT("VitalRenewal");
	Events.Add({ELxInstantEvent::Initialize, NAME_None, NAME_None});
	Events.Add({ELxInstantEvent::EnemyFound, NAME_None, TEXT("战斗流程")});
	Events.Add({ELxInstantEvent::Death, TEXT("退出存活"), NAME_None});
	StateNodes.Add({TEXT("退出存活"), ELxInstantState::AnyLiving, false, TEXT("死亡")});
	StateNodes.Add({TEXT("死亡"), ELxInstantState::Dead, true, NAME_None});
	auto& Loop = DecisionNodes.AddDefaulted_GetRef();
	Loop.Id = TEXT("战斗流程");
	Loop.Kind = ELxInstantNodeKind::Loop;
	Loop.Next = TEXT("第一阶段");
	auto& Phase = BehaviorNodes.AddDefaulted_GetRef();
	Phase.Id = Loop.Next;
	Phase.Command = ELxInstantCommand::PerformancePhase;
}

ULxNpcBehaviorTree::ULxNpcBehaviorTree()
{
	Events.Add({ELxInstantEvent::Initialize, NAME_None, TEXT("无敌判断")});
	Events.Add({ELxInstantEvent::InteractionTriggered, NAME_None, TEXT("交互打断")});
	Events.Add({ELxInstantEvent::Death, TEXT("退出存活状态"), NAME_None});
	StateNodes.Add({TEXT("退出存活状态"), ELxInstantState::AnyLiving, false, TEXT("进入死亡状态")});
	StateNodes.Add({TEXT("进入死亡状态"), ELxInstantState::Dead, true, NAME_None});
	FLxInstantFlowNode& Invulnerable = DecisionNodes.AddDefaulted_GetRef();
	Invulnerable.Id = TEXT("无敌判断");
	Invulnerable.Kind = ELxInstantNodeKind::SelfInvulnerable;
	Invulnerable.Next = Invulnerable.Otherwise = TEXT("默认循环");
	FLxInstantFlowNode& Loop = DecisionNodes.AddDefaulted_GetRef();
	Loop.Id = TEXT("默认循环");
	Loop.Kind = ELxInstantNodeKind::Loop;
	Loop.Next = TEXT("待机");
	FLxInstantFlowNode& Interrupt = DecisionNodes.AddDefaulted_GetRef();
	Interrupt.Id = TEXT("交互打断");
	Interrupt.Kind = ELxInstantNodeKind::Interrupt;
	Interrupt.Next = TEXT("交互");
	FLxInstantFlowNode& Wait = BehaviorNodes.AddDefaulted_GetRef();
	Wait.Id = TEXT("待机");
	FLxInstantFlowNode& Interact = BehaviorNodes.AddDefaulted_GetRef();
	Interact.Id = TEXT("交互");
	Interact.Command = ELxInstantCommand::Interact;
	Interact.bCanInterrupt = false;
}
