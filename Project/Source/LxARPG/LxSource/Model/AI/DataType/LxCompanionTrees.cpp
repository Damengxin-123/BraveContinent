#include "LxInstantCombatTree.h"

namespace
{
	/** 每个指令入口有独立的决策与执行节点，便于为协战和死战配置不同技能。 */
	void AddCompanionTask(ULxCompanionBehaviorTree& Tree, ELxInstantEvent Event,
		FName Id, ELxInstantCommand Command, float DistanceMeters)
	{
		const bool bAttack = Command == ELxInstantCommand::CompanionAttack;
		const FName Transition = bAttack ? TEXT("准备战斗") :
			Command == ELxInstantCommand::Die ? TEXT("退出存活") : TEXT("退出战斗");
		Tree.Events.Add({Event, Transition, Id});
		auto& Decision = Tree.DecisionNodes.AddDefaulted_GetRef();
		Decision.Id = Id;
		Decision.Kind = ELxInstantNodeKind::Loop;
		Decision.Next = Id;
		auto& Action = Tree.BehaviorNodes.AddDefaulted_GetRef();
		Action.Id = Id;
		Action.Command = Command;
		Action.DistanceMeters = DistanceMeters;
		Action.DurationSeconds = 30.00f;
	}

	/** 两类伙伴共用跟随、战斗和死亡状态。 */
	void AddSharedCompanionTasks(ULxCompanionBehaviorTree& Tree)
	{
		Tree.Events.Add({ELxInstantEvent::Initialize, NAME_None, NAME_None});
		Tree.StateNodes.Add({TEXT("退出战斗"), ELxInstantState::AnyLiving, false, NAME_None});
		Tree.StateNodes.Add({TEXT("准备战斗"), ELxInstantState::AnyLiving, false, TEXT("战斗")});
		Tree.StateNodes.Add({TEXT("战斗"), ELxInstantState::Combat, true, NAME_None});
		Tree.StateNodes.Add({TEXT("退出存活"), ELxInstantState::AnyLiving, false, TEXT("死亡")});
		Tree.StateNodes.Add({TEXT("死亡"), ELxInstantState::Dead, true, NAME_None});
		AddCompanionTask(Tree, ELxInstantEvent::CompanionFollow, TEXT("跟随"), ELxInstantCommand::FollowLeader, 2.00f);
		AddCompanionTask(Tree, ELxInstantEvent::CompanionAssist, TEXT("协战"), ELxInstantCommand::CompanionAttack, 1.20f);
		AddCompanionTask(Tree, ELxInstantEvent::Death, TEXT("死亡"), ELxInstantCommand::Die, 1.00f);
	}
}

ULxTeammateBehaviorTree::ULxTeammateBehaviorTree()
{
	AddSharedCompanionTasks(*this);
}

ULxSummonBehaviorTree::ULxSummonBehaviorTree()
{
	AddSharedCompanionTasks(*this);
	AddCompanionTask(*this, ELxInstantEvent::SummonGuard, TEXT("守护"), ELxInstantCommand::FollowLeader, 2.00f);
	AddCompanionTask(*this, ELxInstantEvent::SummonStay, TEXT("待命"), ELxInstantCommand::HoldPosition, 1.00f);
	AddCompanionTask(*this, ELxInstantEvent::SummonMove, TEXT("前往"), ELxInstantCommand::MoveToOrder, 0.50f);
	AddCompanionTask(*this, ELxInstantEvent::SummonAttack, TEXT("攻击"), ELxInstantCommand::CompanionAttack, 1.20f);
	AddCompanionTask(*this, ELxInstantEvent::SummonFightToDeath, TEXT("死战"), ELxInstantCommand::CompanionAttack, 1.20f);
	AddCompanionTask(*this, ELxInstantEvent::SummonDetonate, TEXT("自爆"), ELxInstantCommand::DetonateAtOrder, 0.50f);
}

bool ULxCompanionBehaviorTree::ValidateConfiguration(FText& Error) const
{
	if (!Super::ValidateConfiguration(Error)) return false;
	if (!FMath::IsFinite(GuardRadiusMeters) || GuardRadiusMeters < 1.00f
		|| !FMath::IsFinite(AssistRadiusMeters) || AssistRadiusMeters <= 0.00f ||
		!FMath::IsFinite(LeashMeters) || LeashMeters < 1.00f ||
		!FMath::IsFinite(UnarmedDamage) || UnarmedDamage < 0.00f)
	{
		Error = FText::FromString(TEXT("请检查伙伴的协战范围、离队距离和基础伤害。"));
		return false;
	}
	for (uint8 Index = uint8(ELxInstantEvent::CompanionFollow); Index <= uint8(ELxInstantEvent::SummonDetonate); ++Index)
	{
		const auto Event = static_cast<ELxInstantEvent>(Index);
		if (SupportsEvent(Event) && !Events.ContainsByPredicate([Event](const auto& Row)
			{ return Row.Event == Event && !Row.DecisionEntry.IsNone(); }))
		{
			Error = FText::Format(NSLOCTEXT("PartnerTree", "MissingTask", "请连接伙伴入口“{0}”的行为决策。"),
				StaticEnum<ELxInstantEvent>()->GetDisplayNameTextByValue(Index));
			return false;
		}
	}
	return true;
}
