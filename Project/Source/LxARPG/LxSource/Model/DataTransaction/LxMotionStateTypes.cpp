#include "LxMotionStateTypes.h"
#include "NativeGameplayTags.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/World.h"

namespace LxMotionRules
{
	/** 一个默认动作只定义一次标签、分组、优先级和循环方式。 */
	struct FDefaultState
	{
		/** 类型。 */
		ELxCharacterMotionType Motion;
		/** 原生运动标签引用，避免静态初始化时提前读取标签值。 */
		const FNativeGameplayTag* Tag;
		/** 默认组。 */
		ELxMotionChannel Channel;
		/** 组内权重。 */
		int32 Priority;
		/** 是否循环。 */
		bool bLoop;
	};

	/** 待机。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionIdle, TEXT("运动状态.基础运动.待机"));
	/** 行走。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionMove, TEXT("运动状态.基础运动.行走"));
	/** 奔跑。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionMediumMove, TEXT("运动状态.基础运动.奔跑"));
	/** 冲刺。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRun, TEXT("运动状态.基础运动.冲刺"));
	/** 警惕。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionAlert, TEXT("运动状态.基础运动.警惕"));
	/** 起跳。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionJumpStart, TEXT("运动状态.基础运动.起跳"));
	/** 滞空。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionAirborne, TEXT("运动状态.基础运动.滞空"));
	/** 落地。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionJumpEnd, TEXT("运动状态.基础运动.落地"));
	/** 飞行。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionFlying, TEXT("运动状态.基础运动.飞行"));
	/** 近战攻击。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionAttack, TEXT("运动状态.动作.近战攻击"));
	/** 左拳。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionLeftPunch, TEXT("运动状态.动作.左拳"));
	/** 右拳。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRightPunch, TEXT("运动状态.动作.右拳"));
	/** 技能释放。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionSkill, TEXT("运动状态.动作.技能释放"));
	/** 格挡。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionDefend, TEXT("运动状态.动作.格挡"));
	/** 远程攻击。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRangedAttack, TEXT("运动状态.动作.远程攻击"));
	/** 使用物品。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionUseConsumable, TEXT("运动状态.动作.使用物品"));
	/** 受击。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionHurt, TEXT("运动状态.全身独占.受击"));
	/** 后撤。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionBackstep, TEXT("运动状态.全身独占.后撤"));
	/** 左侧跳。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionSideHopLeft, TEXT("运动状态.全身独占.左侧跳"));
	/** 右侧跳。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionSideHopRight, TEXT("运动状态.全身独占.右侧跳"));
	/** 死亡。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionDead, TEXT("运动状态.全身独占.死亡"));
	/** 休息。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRest, TEXT("运动状态.全身独占.休息"));
	/** 坐下。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionSeated, TEXT("运动状态.全身独占.坐下"));
	/** 起身。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionGetUp, TEXT("运动状态.全身独占.起身"));
	/** 击倒。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionKnockDown, TEXT("运动状态.全身独占.击倒"));
	/** 击飞。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionLaunched, TEXT("运动状态.全身独占.击飞"));
	/** 眩晕。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionStunned, TEXT("运动状态.全身独占.眩晕"));
	/** 冰冻。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionFrozen, TEXT("运动状态.全身独占.冰冻"));
	/** 出生。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionBirth, TEXT("运动状态.全身独占.出生"));
	/** 复活。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRevive, TEXT("运动状态.全身独占.复活"));
	/** 采集。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionGather, TEXT("运动状态.动作.采集"));
	/** 挖矿。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionMine, TEXT("运动状态.动作.挖矿"));
	/** 伐木。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionChop, TEXT("运动状态.动作.伐木"));
	/** 下落。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionFall, TEXT("运动状态.基础运动.下落"));
	/** 骑乘。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionRide, TEXT("运动状态.基础运动.骑乘"));
	/** 驾驶。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionDrive, TEXT("运动状态.基础运动.驾驶"));
	/** 瞄准。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionAim, TEXT("运动状态.姿态.瞄准"));
	/** 战斗架势。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionCombatReady, TEXT("运动状态.姿态.战斗架势"));
	/** 蓄力。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionCharging, TEXT("运动状态.姿态.蓄力"));
	/** 持续施法。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionSustaining, TEXT("运动状态.姿态.持续施法"));
	/** 拉弓。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionBowDraw, TEXT("运动状态.姿态.拉弓"));
	/** 举盾。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionShieldRaised, TEXT("运动状态.姿态.举盾"));
	/** 施法。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionCasting, TEXT("运动状态.姿态.施法"));
	/** 单手持握。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionOneHand, TEXT("运动状态.姿态.单手持握"));
	/** 双手持握。 */
	UE_DEFINE_GAMEPLAY_TAG_STATIC(MotionTwoHand, TEXT("运动状态.姿态.双手持握"));

	/** 按运动枚举索引，首次构建后不再遍历。 */
	static const FDefaultState* Find(ELxCharacterMotionType Type)
	{
		static const FDefaultState Rules[] =
		{
			{ELxCharacterMotionType::Idle, &MotionIdle, ELxMotionChannel::Base, 10, true},
			{ELxCharacterMotionType::Move, &MotionMove, ELxMotionChannel::Base, 10, true},
			{ELxCharacterMotionType::MediumMove, &MotionMediumMove, ELxMotionChannel::Base, 10, true},
			{ELxCharacterMotionType::Run, &MotionRun, ELxMotionChannel::Base, 10, true},
			{ELxCharacterMotionType::Alert, &MotionAlert, ELxMotionChannel::Base, 10, true},
			{ELxCharacterMotionType::JumpStart, &MotionJumpStart, ELxMotionChannel::Base, 20, false},
			{ELxCharacterMotionType::Airborne, &MotionAirborne, ELxMotionChannel::Base, 20, true},
			{ELxCharacterMotionType::JumpEnd, &MotionJumpEnd, ELxMotionChannel::Base, 20, false},
			{ELxCharacterMotionType::Flying, &MotionFlying, ELxMotionChannel::Base, 20, true},
			{ELxCharacterMotionType::Attack, &MotionAttack, ELxMotionChannel::Action, 50, false},
			{ELxCharacterMotionType::LeftPunch, &MotionLeftPunch, ELxMotionChannel::Action, 50, false},
			{ELxCharacterMotionType::RightPunch, &MotionRightPunch, ELxMotionChannel::Action, 50, false},
			{ELxCharacterMotionType::Skill, &MotionSkill, ELxMotionChannel::Action, 55, false},
			{ELxCharacterMotionType::Defend, &MotionDefend, ELxMotionChannel::Action, 60, true},
			{ELxCharacterMotionType::RangedAttack, &MotionRangedAttack, ELxMotionChannel::Action, 50, false},
			{ELxCharacterMotionType::UseConsumable, &MotionUseConsumable, ELxMotionChannel::Action, 40, false},
			{ELxCharacterMotionType::Hurt, &MotionHurt, ELxMotionChannel::Exclusive, 75, false},
			{ELxCharacterMotionType::Backstep, &MotionBackstep, ELxMotionChannel::Exclusive, 80, false},
			{ELxCharacterMotionType::SideHopLeft, &MotionSideHopLeft, ELxMotionChannel::Exclusive, 80, false},
			{ELxCharacterMotionType::SideHopRight, &MotionSideHopRight, ELxMotionChannel::Exclusive, 80, false},
			{ELxCharacterMotionType::Dead, &MotionDead, ELxMotionChannel::Exclusive, 100, false},
			{ELxCharacterMotionType::Rest, &MotionRest, ELxMotionChannel::Exclusive, 90, true},
			{ELxCharacterMotionType::Seated, &MotionSeated, ELxMotionChannel::Exclusive, 90, false},
			{ELxCharacterMotionType::GetUp, &MotionGetUp, ELxMotionChannel::Exclusive, 85, false},
			{ELxCharacterMotionType::KnockDown, &MotionKnockDown, ELxMotionChannel::Exclusive, 90, false},
			{ELxCharacterMotionType::Launched, &MotionLaunched, ELxMotionChannel::Exclusive, 85, false},
			{ELxCharacterMotionType::Stunned, &MotionStunned, ELxMotionChannel::Exclusive, 90, true},
			{ELxCharacterMotionType::Frozen, &MotionFrozen, ELxMotionChannel::Exclusive, 90, true},
			{ELxCharacterMotionType::Birth, &MotionBirth, ELxMotionChannel::Exclusive, 95, false},
			{ELxCharacterMotionType::Revive, &MotionRevive, ELxMotionChannel::Exclusive, 95, false},
			{ELxCharacterMotionType::Gather, &MotionGather, ELxMotionChannel::Action, 40, false},
			{ELxCharacterMotionType::Mine, &MotionMine, ELxMotionChannel::Action, 40, false},
			{ELxCharacterMotionType::Chop, &MotionChop, ELxMotionChannel::Action, 40, false},
			{ELxCharacterMotionType::Fall, &MotionFall, ELxMotionChannel::Base, 20, true},
			{ELxCharacterMotionType::Ride, &MotionRide, ELxMotionChannel::Base, 30, true},
			{ELxCharacterMotionType::Drive, &MotionDrive, ELxMotionChannel::Base, 30, true},
			{ELxCharacterMotionType::Aim, &MotionAim, ELxMotionChannel::Posture, 30, true},
			{ELxCharacterMotionType::CombatReady, &MotionCombatReady, ELxMotionChannel::Posture, 20, true},
			{ELxCharacterMotionType::Charging, &MotionCharging, ELxMotionChannel::Posture, 35, true},
			{ELxCharacterMotionType::Sustaining, &MotionSustaining, ELxMotionChannel::Posture, 35, true},
			{ELxCharacterMotionType::BowDraw, &MotionBowDraw, ELxMotionChannel::Posture, 40, true},
			{ELxCharacterMotionType::ShieldRaised, &MotionShieldRaised, ELxMotionChannel::Posture, 40, true},
			{ELxCharacterMotionType::Casting, &MotionCasting, ELxMotionChannel::Posture, 35, true},
			{ELxCharacterMotionType::OneHand, &MotionOneHand, ELxMotionChannel::Posture, 10, true},
			{ELxCharacterMotionType::TwoHand, &MotionTwoHand, ELxMotionChannel::Posture, 10, true},
		};
		static const TMap<ELxCharacterMotionType, const FDefaultState*> Index = []
		{
			TMap<ELxCharacterMotionType, const FDefaultState*> Map;
			for (const auto& Rule : Rules) Map.Add(Rule.Motion, &Rule);
			return Map;
		}();
		return Index.FindRef(Type);
	}

	FGameplayTag Tag(ELxCharacterMotionType Motion)
	{
		const auto* Rule = Find(Motion);
		return Rule ? Rule->Tag->GetTag() : FGameplayTag();
	}

	ELxMotionChannel Channel(ELxCharacterMotionType Motion)
	{
		const auto* Rule = Find(Motion);
		return Rule ? Rule->Channel : ELxMotionChannel::Action;
	}

	int32 Priority(ELxCharacterMotionType Motion)
	{
		const auto* Rule = Find(Motion);
		return Rule ? Rule->Priority : 0;
	}

	bool Loops(ELxCharacterMotionType Motion)
	{
		const auto* Rule = Find(Motion);
		return Rule && Rule->bLoop;
	}

	double Seconds(const UWorld* World)
	{
		if (!World) return 0.00;
		const auto* State = World->GetGameState();
		return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	}
}
