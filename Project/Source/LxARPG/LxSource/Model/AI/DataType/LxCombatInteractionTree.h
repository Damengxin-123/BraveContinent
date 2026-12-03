#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LxCombatInteractionTree.generated.h"

/** 观察到敌方攻击准备时可尝试的动作。 */
UENUM(BlueprintType, meta=(DisplayName="战斗反应"))
enum class ELxCombatReaction : uint8
{
	None UMETA(DisplayName="无"),
	Block UMETA(DisplayName="持盾格挡"),
	Backstep UMETA(DisplayName="后撤闪避"),
	/** 朝视线方向的侧方闪避。 */
	SideDodge UMETA(DisplayName="侧向闪避")
};

/** 为简易行为树提供可中断的战斗反应分支。 */
UCLASS(BlueprintType, meta=(DisplayName="战斗交互树"))
class LXARPG_API ULxCombatInteractionTree : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 观察到敌方攻击或施法动作时，依次尝试列表中的动作。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="观察到攻击准备", meta=(DisplayName="反应顺序"))
	TArray<ELxCombatReaction> AttackReactions = {ELxCombatReaction::Block, ELxCombatReaction::Backstep};

	/** 超出距离的攻击准备不会触发反应。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="观察到攻击准备", meta=(DisplayName="反应距离", Units="m", ClampMin="0.01"))
	float ReactionDistanceMeters = 4.50f;

	/** 连续看到同一攻击动作时，举盾的最长时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="持盾格挡", meta=(DisplayName="最长举盾时间", Units="s", ClampMin="0.01"))
	float MaxBlockSeconds = 1.20f;

	/** 发现仇恨目标使用消耗品时，允许接近并尝试一次普攻。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="发现敌人使用消耗品", meta=(DisplayName="启用趁机进攻"))
	bool bReactToConsumableUse = false;

	/** 只有最后感知位置处于此范围内，才会打断当前行为并开始接近。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="发现敌人使用消耗品", meta=(DisplayName="趁机进攻距离", Units="m", ClampMin="0.01", EditCondition="bReactToConsumableUse", EditConditionHides))
	float ConsumableReactionDistanceMeters = 3.80f;

	/** 接近至此距离并朝向目标后，执行一招普攻。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="发现敌人使用消耗品", meta=(DisplayName="普攻出招距离", Units="m", ClampMin="0.01", EditCondition="bReactToConsumableUse", EditConditionHides))
	float ConsumableAttackDistanceMeters = 1.55f;

	/** 一次趁机进攻允许接近和转向的最长时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="发现敌人使用消耗品", meta=(DisplayName="最长接近时间", Units="s", ClampMin="0.01", EditCondition="bReactToConsumableUse", EditConditionHides))
	float MaxConsumableApproachSeconds = 1.20f;

	/** 视觉发现这些技能的效果时尝试防御。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="视觉发现技能效果", meta=(DisplayName="识别的飞行技能", Categories="物品.技能"))
	FGameplayTagContainer FlyingSkillIds;

	/** 看见预计会命中的飞行技能时，依次尝试侧向闪避或持盾格挡。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="视觉发现技能效果", meta=(DisplayName="飞行技能反应顺序"))
	TArray<ELxCombatReaction> FlyingSkillReactions = {ELxCombatReaction::SideDodge, ELxCombatReaction::Block};

	/** 视觉发现这些技能的范围效果时，尝试离开覆盖区。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="视觉发现技能效果", meta=(DisplayName="识别的范围技能", Categories="物品.技能"))
	FGameplayTagContainer AreaSkillIds;

	/** 这些射线在视觉确认会扫中角色时触发侧闪。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="视觉发现技能效果", meta=(DisplayName="识别的射线技能", Categories="物品.技能"))
	FGameplayTagContainer RaySkillIds;
};
