#pragma once

#include "CoreMinimal.h"
#include "LxCharacterFeature.generated.h"

/** 角色组件向本角色事务接口登记的功能。 */
UENUM(BlueprintType, meta=(DisplayName="角色功能"))
enum class ELxCharacterFeature : uint8
{
	/** 普通组件不参与功能注册。 */
	None UMETA(DisplayName="无"),
	/** 角色数据管理功能。 */
	DataManagement UMETA(DisplayName="角色数据管理"),
	/** 角色物品管理功能。 */
	ItemManagement UMETA(DisplayName="角色物品管理"),
	/** 技能释放与攻击方伤害输出。 */
	CombatManagement UMETA(DisplayName="角色战斗管理"),
	/** 运动状态与动画表现。 */
	MovementManagement UMETA(DisplayName="角色运动管理"),
	/** 本地玩家输入源。 */
	PlayerInput UMETA(DisplayName="玩家控制输入"),
	/** 交互探测、选项和会话。 */
	Interaction UMETA(DisplayName="角色交互"),
	/** 伙伴功能。 */
	Companion UMETA(DisplayName="伙伴"),
	/** 休息功能。 */
	Rest UMETA(DisplayName="休息"),
	/** 角色存档功能。 */
	Save UMETA(DisplayName="角色存档"),
	/** 背包功能。 */
	Backpack UMETA(DisplayName="背包"),
	/** 装备功能。 */
	Equipment UMETA(DisplayName="装备"),
	/** 状态效果功能。 */
	Buff UMETA(DisplayName="状态效果"),
	/** 技能背包功能。 */
	SkillInventory UMETA(DisplayName="技能背包"),
	/** 职业功能。 */
	Profession UMETA(DisplayName="职业"),
	/** 任务功能。 */
	Quest UMETA(DisplayName="任务"),
	/** 物品制造功能。 */
	Manufacturing UMETA(DisplayName="物品制造"),
	/** 装备外观功能。 */
	Appearance UMETA(DisplayName="装备外观"),
	/** 技能释放功能。 */
	Casting UMETA(DisplayName="技能释放"),
	/** 玩家瞄准功能。 */
	Aiming UMETA(DisplayName="玩家瞄准"),
	/** 角色实际移动、转向、寻路与特殊位移。 */
	MovementControl UMETA(DisplayName="角色移动控制")
};
