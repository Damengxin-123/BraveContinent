#pragma once

#include "CoreMinimal.h"
#include "BCGameplayTypes.generated.h"

class UBCItemDefinition;
class UBCSkillDefinition;
class UBCBuffDefinition;
class UBCProfessionDefinition;

/** 角色属性标识，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="角色属性标识"))
enum class EBCAttribute : uint8
{
	/** 生命上限。 */
	MaxHealth UMETA(DisplayName="生命上限"),
	/** 法力上限。 */
	MaxMana UMETA(DisplayName="法力上限"),
	/** 体力上限。 */
	MaxStamina UMETA(DisplayName="体力上限"),
	/** 护盾上限。 */
	MaxShield UMETA(DisplayName="护盾上限"),
	/** 攻击力。 */
	AttackPower UMETA(DisplayName="攻击力"),
	/** 护甲。 */
	Armor UMETA(DisplayName="护甲"),
	/** 移动速度倍率。 */
	MoveSpeedMultiplier UMETA(DisplayName="移动速度倍率"),
	/** 暴击概率。 */
	CriticalChance UMETA(DisplayName="暴击概率"),
	/** 暴击倍率。 */
	CriticalMultiplier UMETA(DisplayName="暴击倍率"),
	/** 生命每秒恢复。 */
	HealthRecovery UMETA(DisplayName="生命每秒恢复"),
	/** 法力每秒恢复。 */
	ManaRecovery UMETA(DisplayName="法力每秒恢复"),
	/** 体力每秒恢复。 */
	StaminaRecovery UMETA(DisplayName="体力每秒恢复")
};

/** 角色资源标识，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="角色资源标识"))
enum class EBCResource : uint8
{
	/** 生命。 */
	Health UMETA(DisplayName="生命"),
	/** 法力。 */
	Mana UMETA(DisplayName="法力"),
	/** 体力。 */
	Stamina UMETA(DisplayName="体力"),
	/** 护盾。 */
	Shield UMETA(DisplayName="护盾")
};

/** 属性叠加方式，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="属性叠加方式"))
enum class EBCModifier : uint8
{
	/** 加值。 */
	Add UMETA(DisplayName="加值"),
	/** 基础百分比。 */
	BasePercent UMETA(DisplayName="基础百分比"),
	/** 总量百分比。 */
	TotalPercent UMETA(DisplayName="总量百分比")
};

/** 角色词条操作，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="角色词条操作"))
enum class EBCEntryType : uint8
{
	/** 修改属性。 */
	Attribute UMETA(DisplayName="修改属性"),
	/** 增减资源。 */
	Resource UMETA(DisplayName="增减资源"),
	/** 增减背包物品。 */
	Item UMETA(DisplayName="增减背包物品"),
	/** 穿戴装备。 */
	Equip UMETA(DisplayName="穿戴装备"),
	/** 卸下装备。 */
	Unequip UMETA(DisplayName="卸下装备"),
	/** 授予技能。 */
	Skill UMETA(DisplayName="授予技能"),
	/** 添加增益。 */
	Buff UMETA(DisplayName="添加增益"),
	/** 移除增益。 */
	RemoveBuff UMETA(DisplayName="移除增益"),
	/** 授予职业。 */
	Profession UMETA(DisplayName="授予职业"),
	/** 增加职业经验。 */
	Experience UMETA(DisplayName="增加职业经验"),
	/** 授予状态。 */
	State UMETA(DisplayName="授予状态")
};

/** 效果应用策略，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="效果应用策略"))
enum class EBCApplyPolicy : uint8
{
	/** 即时提交。 */
	Instant UMETA(DisplayName="即时提交"),
	/** 同来源持续替换。 */
	Persistent UMETA(DisplayName="同来源持续替换")
};

/** 效果来源类型，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="效果来源类型"))
enum class EBCSourceKind : uint8
{
	/** 默认词条。 */
	Default UMETA(DisplayName="默认词条"),
	/** 装备。 */
	Equipment UMETA(DisplayName="装备"),
	/** 增益。 */
	Buff UMETA(DisplayName="增益"),
	/** 技能。 */
	Skill UMETA(DisplayName="技能"),
	/** 职业。 */
	Profession UMETA(DisplayName="职业"),
	/** 交互。 */
	Interaction UMETA(DisplayName="交互"),
	/** 其他。 */
	Other UMETA(DisplayName="其他")
};

/** 装备槽位，由业务模块解释。 */
UENUM(BlueprintType, meta=(DisplayName="装备槽位"))
enum class EBCEquipmentSlot : uint8
{
	/** 未装备。 */
	None UMETA(DisplayName="未装备"),
	/** 主手。 */
	MainHand UMETA(DisplayName="主手"),
	/** 副手。 */
	OffHand UMETA(DisplayName="副手"),
	/** 身体。 */
	Body UMETA(DisplayName="身体")
};

/** 角色操作结果；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色操作结果"))
struct BRAVECONTINENT_API FBCOperationResult
{
	GENERATED_BODY()
	/** 操作是否成功 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作结果", meta=(DisplayName="操作是否成功"))
	bool bSuccess = false;

	/** 操作凭据，持续效果时可用于撤销 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作结果", meta=(DisplayName="操作凭据"))
	FGuid Handle;

	/** 操作说明 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作结果", meta=(DisplayName="操作说明"))
	FText Message;

};

/** 效果来源；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="效果来源"))
struct BRAVECONTINENT_API FBCEffectSource
{
	GENERATED_BODY()
	/** 来源实例标识，调用方应为同一来源复用同一标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="来源实例标识"))
	FGuid SourceId;

	/** 父效果句柄，用于级联清理 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="父效果句柄"))
	FGuid ParentHandle;

	/** 来源类型 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="来源类型"))
	EBCSourceKind Kind = EBCSourceKind::Other;

	/** 来源名称 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="来源名称"))
	FName Name = NAME_None;

	/** 发起单位 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="发起单位"))
	TObjectPtr<AActor> Instigator = nullptr;

	/** 随发起单位销毁而撤销 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="效果来源", meta=(DisplayName="随发起单位销毁而撤销"))
	bool bRemoveWithActor = false;

};

/** 角色功能词条；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色功能词条"))
struct BRAVECONTINENT_API FBCGameplayEntry
{
	GENERATED_BODY()
	/** 操作类型 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="操作类型"))
	EBCEntryType Type = EBCEntryType::Attribute;

	/** 目标属性 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="目标属性"))
	EBCAttribute Attribute = EBCAttribute::AttackPower;

	/** 目标资源 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="目标资源"))
	EBCResource Resource = EBCResource::Health;

	/** 属性运算 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="属性运算"))
	EBCModifier Modifier = EBCModifier::Add;

	/** 作用数值，百分比使用比例值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="作用数值"))
	float Magnitude = 0.00f;

	/** 操作数量，物品允许负数表示消耗 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="操作数量"))
	int32 Count = 1;

	/** 物品定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="物品定义"))
	TObjectPtr<UBCItemDefinition> Item = nullptr;

	/** 技能定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="技能定义"))
	TObjectPtr<UBCSkillDefinition> Skill = nullptr;

	/** 增益定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="增益定义"))
	TObjectPtr<UBCBuffDefinition> Buff = nullptr;

	/** 职业定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="职业定义"))
	TObjectPtr<UBCProfessionDefinition> Profession = nullptr;

	/** 装备实例标识，穿戴时必须来自实际背包 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="装备实例标识"))
	FGuid ItemInstance;

	/** 装备槽位 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="装备槽位"))
	EBCEquipmentSlot Slot = EBCEquipmentSlot::None;

	/** 状态标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色功能词条", meta=(DisplayName="状态标识"))
	FName StateId = NAME_None;

};

/** 角色效果包；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色效果包"))
struct BRAVECONTINENT_API FBCEffectPackage
{
	GENERATED_BODY()
	/** 应用策略，持续包只能包含可持续的词条 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色效果包", meta=(DisplayName="应用策略"))
	EBCApplyPolicy Policy = EBCApplyPolicy::Persistent;

	/** 词条列表，整包校验后一次提交 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色效果包", meta=(DisplayName="词条列表"))
	TArray<FBCGameplayEntry> Entries;

	/** 持续秒数，零表示直到显式撤销 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色效果包", meta=(DisplayName="持续秒数", Units="s", ClampMin="0.00"))
	float DurationSeconds = 0.00f;

};

/** 背包物品实例；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="背包物品实例"))
struct BRAVECONTINENT_API FBCItemStack
{
	GENERATED_BODY()
	/** 实例唯一标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包物品实例", meta=(DisplayName="实例唯一标识"))
	FGuid InstanceId;

	/** 物品定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包物品实例", meta=(DisplayName="物品定义"))
	TObjectPtr<UBCItemDefinition> Definition = nullptr;

	/** 剩余数量 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包物品实例", meta=(DisplayName="剩余数量"))
	int32 Count = 0;

	/** 当前装备位置 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包物品实例", meta=(DisplayName="当前装备位置"))
	EBCEquipmentSlot EquippedSlot = EBCEquipmentSlot::None;

	/** 获得物品的来源标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="背包物品实例", meta=(DisplayName="获得物品的来源标识"))
	FGuid AcquisitionSource;

};

/** 职业运行记录；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="职业运行记录"))
struct BRAVECONTINENT_API FBCProfessionRecord
{
	GENERATED_BODY()
	/** 首次学习来源，等级变化复用同一身份。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="职业运行记录", meta=(DisplayName="学习来源"))
	FBCEffectSource Source;
	/** 职业定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="职业运行记录", meta=(DisplayName="职业定义"))
	TObjectPtr<UBCProfessionDefinition> Definition = nullptr;

	/** 已永久学习 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="职业运行记录", meta=(DisplayName="已永久学习"))
	bool bLearned = false;

	/** 累计经验 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="职业运行记录", meta=(DisplayName="累计经验"))
	float Experience = 0.00f;

};

/** 增益运行记录；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="增益运行记录"))
struct BRAVECONTINENT_API FBCBuffRecord
{
	GENERATED_BODY()
	/** 增益定义 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="增益运行记录", meta=(DisplayName="增益定义"))
	TObjectPtr<UBCBuffDefinition> Definition = nullptr;

	/** 对应效果句柄 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="增益运行记录", meta=(DisplayName="对应效果句柄"))
	FGuid EffectHandle;

	/** 下次周期时间，使用效果组件的会话秒数 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="增益运行记录", meta=(DisplayName="下次周期时间"))
	double NextTickTime = 0.00;

};

/** 持续效果记录；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="持续效果记录"))
struct BRAVECONTINENT_API FBCActiveEffect
{
	GENERATED_BODY()
	/** 效果句柄 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持续效果记录", meta=(DisplayName="效果句柄"))
	FGuid Handle;

	/** 完整来源 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持续效果记录", meta=(DisplayName="完整来源"))
	FBCEffectSource Source;

	/** 已安装的效果包 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持续效果记录", meta=(DisplayName="已安装的效果包"))
	FBCEffectPackage Package;

	/** 到期时间，零表示常驻 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="持续效果记录", meta=(DisplayName="到期时间"))
	double ExpireAt = 0.00;

};

/** 角色操作溯源记录；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色操作溯源记录"))
struct BRAVECONTINENT_API FBCEffectAudit
{
	GENERATED_BODY()
	/** 原始操作载荷，便于核对每条词条及数值。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="操作溯源", meta=(DisplayName="操作效果包"))
	FBCEffectPackage Package;
	/** 操作凭据 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作溯源记录", meta=(DisplayName="操作凭据"))
	FGuid Handle;

	/** 完整来源 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作溯源记录", meta=(DisplayName="完整来源"))
	FBCEffectSource Source;

	/** 操作名称 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作溯源记录", meta=(DisplayName="操作名称"))
	FName Action = NAME_None;

	/** 会话时间 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作溯源记录", meta=(DisplayName="会话时间", Units="s"))
	double TimeSeconds = 0.00;

	/** 说明 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色操作溯源记录", meta=(DisplayName="说明"))
	FText Description;

};

/** 属性来源明细；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="属性来源明细"))
struct BRAVECONTINENT_API FBCAttributeContribution
{
	GENERATED_BODY()
	/** 来源 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="属性来源明细", meta=(DisplayName="来源"))
	FBCEffectSource Source;

	/** 贡献的词条 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="属性来源明细", meta=(DisplayName="贡献的词条"))
	FBCGameplayEntry Entry;

};

/** 角色内容运行状态；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色内容运行状态"))
struct BRAVECONTINENT_API FBCContentState
{
	GENERATED_BODY()
	/** 背包容量，不包含已装备物品 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="背包容量"))
	int32 BackpackCapacity = 20;

	/** 当前生命 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="当前生命"))
	float Health = 100.00f;

	/** 当前法力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="当前法力"))
	float Mana = 80.00f;

	/** 当前体力 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="当前体力"))
	float Stamina = 100.00f;

	/** 当前护盾 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="当前护盾"))
	float Shield = 0.00f;

	/** 背包及装备实例 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="背包及装备实例"))
	TArray<FBCItemStack> Items;

	/** 永久学习技能 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="永久学习技能"))
	TArray<TObjectPtr<UBCSkillDefinition>> LearnedSkills;

	/** 职业记录 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="职业记录"))
	TArray<FBCProfessionRecord> Professions;

	/** 增益记录 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="增益记录"))
	TArray<FBCBuffRecord> Buffs;

	/** 永久状态 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色内容运行状态", meta=(DisplayName="永久状态"))
	TArray<FName> PermanentStates;

};

/** 角色伤害结果；返回给界面的结构为快照副本。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色伤害结果"))
struct BRAVECONTINENT_API FBCDamageResult
{
	GENERATED_BODY()
	/** 施法标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="施法标识"))
	FGuid CastId;

	/** 承伤单位 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="承伤单位"))
	TObjectPtr<AActor> Target = nullptr;

	/** 结算前伤害 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="结算前伤害"))
	float RawDamage = 0.00f;

	/** 护甲减伤后伤害 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="护甲减伤后伤害"))
	float MitigatedDamage = 0.00f;

	/** 实际护盾损失 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="实际护盾损失"))
	float ShieldLoss = 0.00f;

	/** 实际生命损失 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="实际生命损失"))
	float HealthLoss = 0.00f;

	/** 是否暴击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="是否暴击"))
	bool bCritical = false;

	/** 是否击败目标 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色伤害结果", meta=(DisplayName="是否击败目标"))
	bool bKilled = false;

};


