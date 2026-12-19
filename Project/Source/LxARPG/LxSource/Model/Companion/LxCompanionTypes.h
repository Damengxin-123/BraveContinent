#pragma once

#include "CoreMinimal.h"
#include "LxCompanionTypes.generated.h"

class ALxAICharacter;
class ALxBaseCharacter;

/** 队友自主协战，召唤物由所属玩家下令。 */
UENUM(BlueprintType, meta=(DisplayName="伙伴类型"))
enum class ELxCompanionKind : uint8
{
	Teammate UMETA(DisplayName="队友"),
	Summon UMETA(DisplayName="召唤物")
};

/** 召唤指令由技能生效阶段提交。 */
UENUM(BlueprintType, meta=(DisplayName="召唤指令"))
enum class ELxSummonOrder : uint8
{
	Follow UMETA(DisplayName="跟随"),
	Guard UMETA(DisplayName="守护"),
	Stay UMETA(DisplayName="原地待命"),
	MoveTo UMETA(DisplayName="前往指定位置"),
	Attack UMETA(DisplayName="主动攻击"),
	FightToDeath UMETA(DisplayName="死战"),
	Detonate UMETA(DisplayName="自爆")
};

/** 召唤物持续采用的行为状态，临时指令结束后用于恢复日常行为。 */
UENUM(BlueprintType, meta=(DisplayName="召唤物状态"))
enum class ELxSummonState : uint8
{
	Follow UMETA(DisplayName="跟随"),
	Attack UMETA(DisplayName="主动攻击"),
	Guard UMETA(DisplayName="近身守护")
};

/** 交互入口保留玩家选取的原始意图，过期入口不能反向操作。 */
UENUM(BlueprintType, meta=(DisplayName="伙伴交互"))
enum class ELxPartyInteraction : uint8
{
	Recruit UMETA(DisplayName="邀请入队"),
	Leave UMETA(DisplayName="离队"),
	Select UMETA(DisplayName="选为指挥对象"),
	Dismiss UMETA(DisplayName="解除召唤")
};

/** 主机保存队伍关系和指令，行为树实例只保存执行进度。 */
USTRUCT(BlueprintType, meta=(DisplayName="伙伴信息"))
struct LXARPG_API FLxCompanionMember
{
	GENERATED_BODY()

	/** 当前队伍成员。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="角色")
	TObjectPtr<ALxAICharacter> Character;
	/** 决定是否接受指挥技能。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="伙伴类型")
	ELxCompanionKind Kind = ELxCompanionKind::Teammate;
	/** 召唤物的持续状态，随队伍快照同步给所属玩家。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="召唤物状态")
	ELxSummonState SummonState = ELxSummonState::Follow;
	/** 队友始终自主协战。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="当前指令")
	ELxSummonOrder Order = ELxSummonOrder::Guard;
	/** 锁定的敌人。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="指令目标")
	TObjectPtr<ALxBaseCharacter> Target;
	/** 目标销毁也不能将攻击目标的指令误当成就地执行。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="指定目标")
	bool bHasTarget = false;
	/** 原点也是有效的指令位置。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="指定位置")
	bool bHasDestination = false;
	/** 供技能与导航共用的世界坐标。 */
	UPROPERTY(BlueprintReadOnly, Category="伙伴", DisplayName="指令位置")
	FVector Destination = FVector::ZeroVector;
	/** 本队指令序号，防止旧任务结算新指令。 */
	UPROPERTY()
	uint32 OrderId = 0;
};
