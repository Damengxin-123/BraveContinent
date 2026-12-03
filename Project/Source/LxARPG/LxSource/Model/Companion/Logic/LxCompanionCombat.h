#pragma once

#include "CoreMinimal.h"

class AActor;
class ALxAICharacter;
class ALxBaseCharacter;
class ALxPlayerCharacter;

/** 队伍共用的敌我判断、协战选敌与召唤物范围伤害。 */
struct LXARPG_API FLxCompanionCombat
{
	/** 查询玩家本人或伙伴的队长，普通角色返回空。 */
	static const ALxPlayerCharacter* GetPartyOwner(const ALxBaseCharacter* Character);
	/** 从技能或投射物取回实际施术者，保留伙伴本身作为伤害来源。 */
	static ALxBaseCharacter* ResolveSource(AActor* Source);
	/** 仅拦截涉及伙伴的误伤，不改动其他角色的既有伤害规则。 */
	static bool BlocksDamage(AActor* Source, const ALxBaseCharacter* Target);
	/** 由权威端在确认命中结算后更新队长的协战记忆。 */
	static void RecordHit(AActor* Source, ALxBaseCharacter* Target);
	/** 检查当前队伍归属、敌对关系及目标存活状态。 */
	static bool CanAttack(const ALxAICharacter* Ally, const ALxBaseCharacter* Target);
	/** 优先协助队长攻击和防御，其次选择范围内最近的可见敌人。 */
	static ALxBaseCharacter* FindEnemy(ALxAICharacter* Ally, float RadiusMeters);
	/** 对可见敌人结算一次标准伤害，攻击距离由当前行为复核。 */
	static bool Strike(ALxAICharacter* Ally, ALxBaseCharacter* Target, float Damage);
	/** 主机让召唤物对范围内可见敌人分别结算一次标准伤害，生命周期由队伍管理。 */
	static void Detonate(ALxAICharacter* Ally, float RadiusMeters, float Damage);
};
