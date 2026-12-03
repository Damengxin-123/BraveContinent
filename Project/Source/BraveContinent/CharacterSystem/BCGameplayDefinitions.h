#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCGameplayDefinitions.generated.h"

/** 所有共享玩法定义的稳定身份，运行数据不得写回此资产。 */
UCLASS(Abstract, BlueprintType, meta=(DisplayName="角色玩法定义"))
class BRAVECONTINENT_API UBCGameplayDefinition : public UDataAsset
{
	GENERATED_BODY()
public:
	/** 配置唯一标识，同一类别中不可重复。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="定义", meta=(DisplayName="定义标识"))
	FName Id;
	/** 玩家看到的名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="定义", meta=(DisplayName="显示名称"))
	FText DisplayName;
};

/** 物品共享定义；装备实例在背包中保留独立 GUID。 */
UCLASS(BlueprintType, meta=(DisplayName="角色物品定义"))
class BRAVECONTINENT_API UBCItemDefinition : public UBCGameplayDefinition
{
	GENERATED_BODY()
public:
	/** 每格最大数量，装备固定按一个处理。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="最大堆叠", ClampMin="1"))
	int32 MaxStack = 99;
	/** 可穿戴槽位，未装备表示普通物品。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备", meta=(DisplayName="装备槽位"))
	EBCEquipmentSlot EquipmentSlot = EBCEquipmentSlot::None;
	/** 双手主手装备与副手互斥。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备", meta=(DisplayName="双手装备"))
	bool bTwoHanded = false;
	/** 穿戴时生效的属性、技能和状态词条。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备", meta=(DisplayName="装备词条"))
	TArray<FBCGameplayEntry> EquippedEntries;
	/** 使用一个物品时执行的即时效果，成功后才扣除物品。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="使用效果"))
	TArray<FBCGameplayEntry> UseEntries;
};

/** 技能定义；施法身份、冷却及目标由攻击组件按实例持有。 */
UCLASS(BlueprintType, meta=(DisplayName="角色技能定义"))
class BRAVECONTINENT_API UBCSkillDefinition : public UBCGameplayDefinition
{
	GENERATED_BODY()
public:
	/** 是否只作用于施法者自身。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="技能", meta=(DisplayName="自身目标"))
	bool bSelfTarget = false;
	/** 生效前的等待时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="技能", meta=(DisplayName="施放准备时间", Units="s", ClampMin="0.00"))
	float CastSeconds = 0.20f;
	/** 成功开始施法后的冷却时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="技能", meta=(DisplayName="冷却时间", Units="s", ClampMin="0.00"))
	float CooldownSeconds = 0.60f;
	/** 最大目标距离，单位米。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="技能", meta=(DisplayName="作用距离", Units="m", ClampMin="0.00"))
	float RangeMeters = 2.50f;
	/** 成功进入施法状态时消耗的法力。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="消耗", meta=(DisplayName="法力消耗", ClampMin="0.00"))
	float ManaCost = 0.00f;
	/** 成功进入施法状态时消耗的体力。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="消耗", meta=(DisplayName="体力消耗", ClampMin="0.00"))
	float StaminaCost = 0.00f;
	/** 追加的基础伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伤害", meta=(DisplayName="基础伤害", ClampMin="0.00"))
	float BaseDamage = 0.00f;
	/** 攻击属性参与伤害的倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伤害", meta=(DisplayName="攻击倍率", ClampMin="0.00"))
	float AttackMultiplier = 1.00f;
	/** 真实伤害不受护甲影响，仍先结算护盾。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伤害", meta=(DisplayName="忽略护甲"))
	bool bIgnoreArmor = false;
	/** 启用后仅接受带正确施法标识的生效通知，不按时间补发。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动画", meta=(DisplayName="等待动画生效通知"))
	bool bRequireReleaseNotify = false;
	/** 动画通知缺失时取消本次施法。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="动画", meta=(DisplayName="通知超时时间", Units="s", ClampMin="0.01"))
	float NotifyTimeoutSeconds = 3.00f;
	/** 与伤害一起原子提交给目标的即时词条。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="技能", meta=(DisplayName="命中效果"))
	TArray<FBCGameplayEntry> HitEntries;
};

/** 每个来源建立独立 Buff 实例，支持同来源刷新及周期效果。 */
UCLASS(BlueprintType, meta=(DisplayName="角色增益定义"))
class BRAVECONTINENT_API UBCBuffDefinition : public UBCGameplayDefinition
{
	GENERATED_BODY()
public:
	/** 存续时间，零表示常驻。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="增益", meta=(DisplayName="持续时间", Units="s", ClampMin="0.00"))
	float DurationSeconds = 5.00f;
	/** 周期触发间隔，零表示不触发。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="增益", meta=(DisplayName="周期时间", Units="s", ClampMin="0.00"))
	float PeriodSeconds = 0.00f;
	/** 由此 Buff 来源维持的属性、技能与状态。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="增益", meta=(DisplayName="持续词条"))
	TArray<FBCGameplayEntry> Entries;
	/** 周期资源增减，不允许递归创建其他 Buff。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="增益", meta=(DisplayName="周期资源效果"))
	TArray<FBCGameplayEntry> PeriodicEntries;
};

/** 职业等级根据经验计算，升级时重算贡献，不重复叠加历史增益。 */
UCLASS(BlueprintType, meta=(DisplayName="角色职业定义"))
class BRAVECONTINENT_API UBCProfessionDefinition : public UBCGameplayDefinition
{
	GENERATED_BODY()
public:
	/** 最高等级。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="职业", meta=(DisplayName="等级上限", ClampMin="1"))
	int32 MaxLevel = 10;
	/** 每级所需经验。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="职业", meta=(DisplayName="每级经验", ClampMin="1.00"))
	float ExperiencePerLevel = 100.00f;
	/** 属性数值按有效等级缩放；技能和状态按来源维持一次。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="职业", meta=(DisplayName="每级词条"))
	TArray<FBCGameplayEntry> LevelEntries;
};
