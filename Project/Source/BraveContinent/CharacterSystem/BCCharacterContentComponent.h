#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterSystem/BCGameplayTypes.h"
#include "BCCharacterContentComponent.generated.h"

class UBCAttributeSet;
class UBCCharacterDefinition;
class UBCCharacterEffectComponent;

/** 内容提交完成的原生通知。 */
DECLARE_MULTICAST_DELEGATE(FBCContentChanged);

/** 角色数据的唯一所有者；背包、装备、属性、Buff、技能和职业按角色隔离。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=("角色"), meta=(BlueprintSpawnableComponent, DisplayName="角色内容组件"))
class BRAVECONTINENT_API UBCCharacterContentComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	/** 创建属性查询模块。 */
	UBCCharacterContentComponent();
	/** 初始化静态定义和基础运行数据，重复调用保持当前状态。 */
	void Initialize(UBCCharacterDefinition* InDefinition);
	/** 结束时解绑所有订阅。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 获取角色属性模块。 */
	UFUNCTION(BlueprintPure, Category="角色|内容", meta=(DisplayName="获取属性模块"))
	UBCAttributeSet* GetAttributes() const { return Attributes; }
	/** 获取全部物品实例的快照，包含已装备实例。 */
	UFUNCTION(BlueprintPure, Category="角色|内容", meta=(DisplayName="获取背包装备快照"))
	TArray<FBCItemStack> GetItems() const { return State.Items; }
	/** 读取实际运行背包容量，供列表摘要使用。 */
	UFUNCTION(BlueprintPure, Category="角色|背包", meta=(DisplayName="获取背包容量"))
	int32 GetBackpackCapacity() const { return State.BackpackCapacity; }
	/** 获取当前 Buff 数据副本。 */
	UFUNCTION(BlueprintPure, Category="角色|内容", meta=(DisplayName="获取增益快照"))
	TArray<FBCBuffRecord> GetBuffs() const { return State.Buffs; }
	/** 获取个人职业学习和经验记录。 */
	UFUNCTION(BlueprintPure, Category="角色|内容", meta=(DisplayName="获取职业记录"))
	TArray<FBCProfessionRecord> GetProfessions() const { return State.Professions; }
	/** 返回所有来源合并后的有效技能。 */
	UFUNCTION(BlueprintPure, Category="角色|内容", meta=(DisplayName="获取有效技能"))
	TArray<UBCSkillDefinition*> GetSkills() const;
	/** 查询合并后的属性值。 */
	UFUNCTION(BlueprintPure, Category="角色|属性", meta=(DisplayName="获取属性值"))
	float GetAttribute(EBCAttribute Attribute) const;
	/** 查询当前资源。 */
	UFUNCTION(BlueprintPure, Category="角色|属性", meta=(DisplayName="获取资源值"))
	float GetResource(EBCResource Resource) const;
	/** 查询单位是否存活。 */
	UFUNCTION(BlueprintPure, Category="角色|状态", meta=(DisplayName="角色是否存活"))
	bool IsAlive() const { return State.Health > 0.00f; }
	/** 同名状态按来源合并，移除一个来源不影响其他来源。 */
	UFUNCTION(BlueprintPure, Category="角色|状态", meta=(DisplayName="是否拥有状态"))
	bool HasState(FName StateId) const { return EffectiveStates.Contains(StateId); }
	/** 查询技能是否仍由基础学习、装备、Buff 或职业提供。 */
	UFUNCTION(BlueprintPure, Category="角色|技能", meta=(DisplayName="是否拥有技能"))
	bool HasSkill(const UBCSkillDefinition* Skill) const;
	/** 获取当前职业的有效等级。 */
	UFUNCTION(BlueprintPure, Category="角色|职业", meta=(DisplayName="获取职业等级"))
	int32 GetProfessionLevel(const UBCProfessionDefinition* Profession) const;
	/** 按模板统计真实库存，默认不包含已穿戴实例。 */
	UFUNCTION(BlueprintPure, Category="角色|背包", meta=(DisplayName="获取物品数量"))
	int32 GetItemCount(const UBCItemDefinition* Item, bool bIncludeEquipped = false) const;
	/** 查询指定槽位内的实例 GUID。 */
	UFUNCTION(BlueprintPure, Category="角色|装备", meta=(DisplayName="获取装备实例"))
	FGuid GetEquippedInstance(EBCEquipmentSlot Slot) const;
	/** 穿戴命令仍由效果组件事务执行。 */
	UFUNCTION(BlueprintCallable, Category="角色|装备", meta=(DisplayName="穿戴背包装备"))
	FBCOperationResult EquipItem(FGuid InstanceId);
	/** 卸装时检查背包容量。 */
	UFUNCTION(BlueprintCallable, Category="角色|装备", meta=(DisplayName="卸下装备"))
	FBCOperationResult Unequip(EBCEquipmentSlot Slot);
	/** 成功应用使用效果后才消耗对应实例中的一个物品。 */
	UFUNCTION(BlueprintCallable, Category="角色|背包", meta=(DisplayName="使用物品实例"))
	FBCOperationResult UseItem(FGuid InstanceId);
	/** 查询当前属性全部贡献来源。 */
	UFUNCTION(BlueprintPure, Category="角色|溯源", meta=(DisplayName="获取属性来源"))
	TArray<FBCAttributeContribution> GetAttributeContributions(EBCAttribute Attribute) const;
	/** 生成简易 UI 展示文本。 */
	FText Describe() const;
	/** 获取当前配置，运行资源不写回配置。 */
	const UBCCharacterDefinition* GetDefinition() const { return Definition; }
	/** 原生事件在整个事务完成后只广播一次。 */
	FBCContentChanged OnChanged;
	/** 蓝图读取新的快照或更新表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色|内容事件", meta=(DisplayName="角色内容已变化"))
	void OnContentChanged();
private:
	/** 由效果事务统一访问内部数据。 */
	friend class UBCCharacterEffectComponent;
	/** 属性模块读取当前内容，不能持有独立资源副本。 */
	friend class UBCAttributeSet;
	/** 从基础定义和全部来源重新计算派生值。 */
	void RebuildDerived(const TArray<FBCActiveEffect>& Effects);
	/** 对完整事务发送一次通知。 */
	void NotifyChanged();
	/** 内容组件拥有的属性查询与资源适配器。 */
	UPROPERTY(VisibleAnywhere, Instanced, Category="角色|内容", meta=(DisplayName="属性模块"))
	TObjectPtr<UBCAttributeSet> Attributes;
	/** 角色自己的运行数据，不共享给其他角色。 */
	UPROPERTY(Transient)
	FBCContentState State;
	/** 共享初始配置。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCCharacterDefinition> Definition;
	/** 最新计算后的属性表。 */
	TMap<EBCAttribute, float> EffectiveAttributes;
	/** 有效技能定义。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBCSkillDefinition>> EffectiveSkills;
	/** 有效状态集合。 */
	TSet<FName> EffectiveStates;
	/** 各职业有效等级。 */
	TMap<const UBCProfessionDefinition*, int32> ProfessionLevels;
	/** 用于显示和调试的贡献明细。 */
	UPROPERTY(Transient)
	TArray<FBCAttributeContribution> Contributions;
};
