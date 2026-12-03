#pragma once

#include "CoreMinimal.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCCharacterPanelTypes.generated.h"

/** 角色窗口中的六个业务页签。 */
UENUM(BlueprintType, meta=(DisplayName="角色面板页面"))
enum class EBCCharacterPage : uint8
{
	/** 未装备物品。 */
	Backpack UMETA(DisplayName="背包"),
	/** 当前穿戴槽位。 */
	Equipment UMETA(DisplayName="装备"),
	/** 真实资源和派生属性。 */
	Attributes UMETA(DisplayName="属性"),
	/** 按来源区分的运行增益。 */
	Buffs UMETA(DisplayName="Buff"),
	/** 当前实际拥有的技能。 */
	Skills UMETA(DisplayName="技能"),
	/** 学习记录、经验与有效等级。 */
	Professions UMETA(DisplayName="职业")
};

/** 列表按钮允许发起的业务命令。 */
UENUM(BlueprintType, meta=(DisplayName="角色面板操作"))
enum class EBCPanelAction : uint8
{
	/** 此行仅展示数据。 */
	None UMETA(DisplayName="无操作"),
	/** 使用指定物品实例。 */
	UseItem UMETA(DisplayName="使用"),
	/** 穿戴指定物品实例。 */
	Equip UMETA(DisplayName="穿戴"),
	/** 卸下指定槽位的原实例。 */
	Unequip UMETA(DisplayName="卸下"),
	/** 请求释放指定技能。 */
	CastSkill UMETA(DisplayName="释放")
};

/** 展示行副本；稳定身份用于命令，文字不参与业务计算。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色面板数据行"))
struct BRAVECONTINENT_API FBCCharacterPanelRow
{
	GENERATED_BODY()
	/** 逻辑行身份，刷新时据此复用控件。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="数据行标识"))
	FName Key;
	/** 所属业务页。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="所属页面"))
	EBCCharacterPage Page = EBCCharacterPage::Backpack;
	/** 已绑定角色的版本，拒绝换角色前遗留的点击。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="角色绑定版本"))
	int32 BindingVersion = 0;
	/** 行标题。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="标题"))
	FText Title;
	/** 业务数据生成的详情。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="详情"))
	FText Details;
	/** 主按钮命令。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="主要操作"))
	EBCPanelAction PrimaryAction = EBCPanelAction::None;
	/** 次按钮命令，支持可使用且可装备的物品。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="次要操作"))
	EBCPanelAction SecondaryAction = EBCPanelAction::None;
	/** 主按钮文字或当前不可用原因。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="主要操作文字"))
	FText PrimaryLabel;
	/** 次按钮文字。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="次要操作文字"))
	FText SecondaryLabel;
	/** 主按钮当前是否可用。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="主要操作可用"))
	bool bPrimaryEnabled = false;
	/** 次按钮当前是否可用。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="次要操作可用"))
	bool bSecondaryEnabled = false;
	/** 可选进度，负一表示不展示进度条。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="显示进度"))
	float Progress = -1.00f;
	/** 物品实例身份，不能使用排序后的行序号替代。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="物品实例"))
	FGuid ItemInstance;
	/** 卸装目标槽位。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="装备槽位"))
	EBCEquipmentSlot Slot = EBCEquipmentSlot::None;
	/** 点击时应仍匹配的物品定义。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="物品定义"))
	TObjectPtr<UBCItemDefinition> Item = nullptr;
	/** 当前技能定义，执行时再次验证拥有权。 */
	UPROPERTY(BlueprintReadOnly, Category="面板数据", meta=(DisplayName="技能定义"))
	TObjectPtr<UBCSkillDefinition> Skill = nullptr;
};
