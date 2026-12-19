#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/CloseCombat/DataType/LxCloseCombatTypes.h"
#include "LxCombatActionTypes.generated.h"

/** 服务器接受的战斗输入，客户端不指定伤害、距离或命中对象。 */
UENUM(BlueprintType, meta=(DisplayName="战斗输入"))
enum class ELxCombatCommand : uint8
{
	/** 单次普通攻击。 */
	Attack UMETA(DisplayName="普通攻击"),
	/** 按住连击或拉弓。 */
	Press UMETA(DisplayName="按住普攻"),
	/** 停止连续攻击或松弦。 */
	Release UMETA(DisplayName="松开普攻"),
	/** 开始魔力箭。 */
	MagicPress UMETA(DisplayName="拉弓准备魔力箭"),
	/** 释放魔力箭。 */
	MagicRelease UMETA(DisplayName="射出魔力箭"),
	/** 更换实体弹药。 */
	Ammo UMETA(DisplayName="选择箭矢"),
	/** 举起盾牌。 */
	Guard UMETA(DisplayName="开始格挡"),
	/** 放下盾牌。 */
	Lower UMETA(DisplayName="结束格挡"),
	/** 后撤闪避。 */
	Dodge UMETA(DisplayName="后撤"),
	/** 向左闪避。 */
	Left UMETA(DisplayName="左侧跳"),
	/** 向右闪避。 */
	Right UMETA(DisplayName="右侧跳"),
	/** 撤销当前动作。 */
	Cancel UMETA(DisplayName="取消战斗动作")
};

/** 动作占用与技能施法状态分开记录。 */
UENUM(BlueprintType, meta=(DisplayName="角色战斗动作"))
enum class ELxCombatAction : uint8
{
	Idle UMETA(DisplayName="空闲"),
	Weapon UMETA(DisplayName="武器攻击"),
	LeftPunch UMETA(DisplayName="左拳"),
	RightPunch UMETA(DisplayName="右拳"),
	Draw UMETA(DisplayName="拉弓"),
	Shot UMETA(DisplayName="射击"),
	Raise UMETA(DisplayName="举盾"),
	Guard UMETA(DisplayName="格挡生效"),
	Lower UMETA(DisplayName="收盾"),
	Dodge UMETA(DisplayName="闪避"),
	Hurt UMETA(DisplayName="受击"),
	/** 消耗品动作。 */
	Consume UMETA(DisplayName="使用物品")
};

/** 复制给观察者的当前动作快照，射击与判定以服务器为准。 */
USTRUCT(BlueprintType, meta=(DisplayName="战斗动作快照"))
struct LXARPG_API FLxCombatActionSnapshot
{
	GENERATED_BODY()

	/** 当前占用。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="动作")
	ELxCombatAction Action = ELxCombatAction::Idle;
	/** 当前动作的唯一标识。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="动作编号")
	FGuid Id;
	/** 当前攻击使用的技能。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="技能")
	FGameplayTag Skill;
	/** 近战和格挡请求可指定角色专属的动作蒙太奇。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="指定动作蒙太奇")
	TObjectPtr<UAnimMontage> Montage;
	/** 下次自动选择的招式下标。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="下一连击下标")
	int32 Combo = 0;
	/** 当前选中的实体箭。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="箭种")
	FGameplayTag Ammo;
	/** 当前是否为魔力箭。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="魔力箭")
	bool bMagic = false;
	/** 当前弹匣中尚可射击的次数。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="弩剩余弹数")
	int32 Shots = 3;
	/** 弩正在装填。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="正在装填")
	bool bReloading = false;
	/** 服务器记录的拉弓开始时刻。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="拉弓开始时间", meta=(Units="s"))
	double DrawStart = -1.00;
	/** 本次拉满所需时间。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="拉弓时长", meta=(Units="s"))
	float DrawTime = 1.00f;
	/** 当前是否处于实际伤害窗口。 */
	UPROPERTY(BlueprintReadOnly, Category="角色|战斗", DisplayName="近战窗口开启")
	bool bWindow = false;
};
