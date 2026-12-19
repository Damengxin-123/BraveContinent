#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxSkillFeedback.generated.h"

/** 装备增益的生效时机，旧数据默认保持原有应用方式。 */
UENUM(BlueprintType, DisplayName="装备增益触发条件")
enum class ELxEquipmentTrigger : uint8
{
	Immediate UMETA(DisplayName="直接生效"),
	Miss UMETA(DisplayName="整次施法未命中"),
	Hit UMETA(DisplayName="命中角色"),
	Critical UMETA(DisplayName="造成暴击伤害"),
	TargetKind UMETA(DisplayName="命中指定种类"),
	DistinctTargets UMETA(DisplayName="命中不同目标数达到阈值"),
	Cast UMETA(DisplayName="释放技能")
};

/** 施法者收到的一次命中、有效暴击或整次打空反馈。 */
USTRUCT(BlueprintType, DisplayName="施法结果反馈")
struct FLxSkillFeedback
{
	GENERATED_BODY()

	/** 唯一对应一次施法及其后续分支。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="施法标识")
	FGuid CastId;

	/** 发起本次施法的技能标签。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="技能标签")
	FGameplayTag SkillId;

	/** 本次通知为正式释放、命中、暴击或未命中。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="反馈类型")
	ELxEquipmentTrigger Event = ELxEquipmentTrigger::Hit;

	/** 当前命中的角色，打空时为空。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="命中目标")
	TObjectPtr<AActor> Target = nullptr;

	/** 当前目标的种类快照。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="目标种类")
	FGameplayTagContainer TargetKinds;

	/** 包含本次命中在内的不同角色数。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="不同目标数量")
	int32 DistinctTargets = 0;

	/** 此次命中使不同目标数增加，用于仅在达到阈值时触发。 */
	UPROPERTY(BlueprintReadOnly, Category="技能反馈", DisplayName="首次命中此目标")
	bool bNewTarget = false;
};
