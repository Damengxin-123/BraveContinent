#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxSpecialAttributeTypes.h"
#include "LxARPG/LxSource/Model/Effect/DataType/LxEffectTypes.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxItemEntryData.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxCharacterDataModules.generated.h"

class ALxBaseCharacter;
class ULxCharacterDataTransactionComponent;
class ULxCharacterDataManagementComponent;
class ULxCharacterBaseAttributeSet;
class ULxDataResourceRecoveryModule;
struct FLxCharacterBaseAttributeConfig;

/** 新属性模块的分类快照变化通知。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxDataSnapshotChanged, const FLxTypedAttributeSnapshot&);

/** 角色数据业务对象的公共基类，直接从外层管理组件取得所属角色。 */
UCLASS(Abstract)
class LXARPG_API ULxCharacterDataModule : public UObject
{
	GENERATED_BODY()

public:
	/** 支持由角色数据管理组件注册为复制子对象。 */
	virtual bool IsSupportedForNetworking() const override { return true; }

	/** 为恢复计时器和词条提供所属世界。 */
	virtual UWorld* GetWorld() const override;

	/** 获取所属参与者，允许在无角色的测试环境使用。 */
	AActor* GetOwner() const;

protected:
	/** 子模块只通过同一角色注册的事务入口收发业务数据。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;

	/** 获取持有本模块的管理组件。 */
	ULxCharacterDataManagementComponent* GetManager() const;

	/** 获取本模块所属的角色。 */
	ALxBaseCharacter* GetCharacterOwner() const;
};

/** 独立持有基础属性、词条、资源和网络快照。 */
UCLASS(meta=(DisplayName="角色基础属性模块"))
class LXARPG_API ULxBaseAttributeDataModule final : public ULxCharacterDataModule
{
	GENERATED_BODY()

	friend class ULxCharacterDataManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxDataResourceRecoveryModule;

public:
	/** 创建由本模块独立管理的恢复计时器对象。 */
	ULxBaseAttributeDataModule();

	/** 复制运行时快照和角色基础词条。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** 装载当前角色和种族配置并建立初始快照。 */
	void InitializeAttributes();

	/** 供本模块的恢复逻辑检查角色生命周期。 */
	bool IsCharacterAlive() const;

	/** 仅供本模块内部的资源恢复逻辑读取运行时属性。 */
	const ULxCharacterBaseAttributeSet* GetRuntimeAttributeSet() const { return RuntimeAttributeSet; }

	/** 属性变化后通知管理组件和生命周期模块。 */
	FOnLxDataSnapshotChanged OnTypedAttributeSnapshotChanged;

	/** 通知恢复计时器暂停或恢复。 */
	FOnLxSpecialAttributeLifecycleChanged OnLifecycleStateChanged;

	/** 获取角色分类属性快照。 */
	void GetTypedAttributeSnapshot(FLxTypedAttributeSnapshot& OutAttributeSnapshot) const;

	/** 计算角色总强度。 */
	int32 CalculateTotalStrength() const;

	/** 获取魔力输出率。 */
	float GetManaOutputPerSecond() const;

	/** 获取魔力每秒恢复值。 */
	float GetManaRecoveryPerSecond() const;

	/** 为技能供给魔力。 */
	float SupplyManaForSkill(float RequestedMana, float MaxOutputMana);

	/** 尝试支付技能魔力。 */
	bool TrySpendSkillMana(float Cost);

	/** 应用属性修改效果。 */
	void ReceiveAttributeModifierEffects(const FLxEffectSourceContext& SourceContext, ELxEffectPackageApplyPolicy ApplyPolicy, const TArray<FLxAttributeModifierEffect>& Effects);

	/** 应用资源恢复效果。 */
	void ReceiveAttributeRecoveryEffects(const TArray<FLxAttributeRecoveryEffect>& Effects);

	/** 应用资源恢复增量。 */
	void ApplyResourceRecoveryDeltas(const TMap<FGameplayTag, float>& ResourceDeltas);

	/** 应用角色基础词条状态。 */
	void ApplyCharacterBaseEntryStates();

	/** 刷新角色移动速度。 */
	void RefreshCharacterMovementSpeed() const;

	/** 开始资源自然恢复。 */
	void StartRecovery();

	/** 停止资源自然恢复。 */
	void StopRecovery();

	/** 资源自然恢复是否运行。 */
	bool IsRecoveryRunning() const;

	/** 结算资源自然恢复。 */
	void SettleRecoveryToCurrentTime();

	/** 刷新资源恢复速率。 */
	void RefreshRecoveryRates();

	/** 获取标量属性。 */
	bool GetScalarAttribute(FGameplayTag AttributeIDTag, FLxScalarAttributeData& OutAttribute) const;

	/** 获取全部标量属性。 */
	void GetAllScalarAttributes(TArray<FLxScalarAttributeData>& OutAttributes) const;

	/** 修改标量属性。 */
	bool ModifyScalarAttribute(const FLxScalarAttributeModifier& Modifier);

	/** 获取资源属性。 */
	bool GetResourceAttribute(FGameplayTag AttributeIDTag, FLxResourceAttributeData& OutAttribute) const;

	/** 获取全部资源属性。 */
	void GetAllResourceAttributes(TArray<FLxResourceAttributeData>& OutAttributes) const;

	/** 修改资源属性。 */
	bool ModifyResourceAttribute(const FLxResourceAttributeModifier& Modifier);

	/** 获取区间属性。 */
	bool GetRangeAttribute(FGameplayTag AttributeIDTag, FLxRangeAttributeData& OutAttribute) const;

	/** 获取全部区间属性。 */
	void GetAllRangeAttributes(TArray<FLxRangeAttributeData>& OutAttributes) const;

	/** 修改区间属性。 */
	bool ModifyRangeAttribute(const FLxRangeAttributeModifier& Modifier);

	/** 持续资源恢复模块，统一执行所有已注册资源的每秒恢复值。 */
	UPROPERTY(VisibleAnywhere, Instanced, Category="角色|属性|资源恢复", DisplayName="资源恢复模块")
	TObjectPtr<ULxDataResourceRecoveryModule> ResourceRecoveryModule;

	/** 配置数据的分类属性模板，运行时重算会从该对象重新复制。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="角色|基础属性", DisplayName="基础属性配置模板")
	TObjectPtr<ULxCharacterBaseAttributeSet> AttributeConfigurationTemplate;

	/** 与配置模板分离的角色运行时分类属性对象。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="角色|基础属性", DisplayName="运行时基础属性对象")
	TObjectPtr<ULxCharacterBaseAttributeSet> RuntimeAttributeSet;
	/** 按效果来源缓存的属性增益减益效果。 */
	TMap<FName, TArray<FLxAttributeModifierEffect>> AttributeModifierEffectCache;

	/** 重算前保存的资源属性有效值。 */
	TMap<FGameplayTag, float> RuntimeResourceValues;

private:
	/** 同步本角色配置行与实际种族选中的基础词条，方便蓝图查看。 */
	UPROPERTY(Transient, Replicated, VisibleInstanceOnly, Category="角色|特殊属性|基础词条",
		meta=(AllowPrivateAccess="true", DisplayName="角色基础词条"))
	TArray<FLxEntryQuote> CharacterBaseEntries;

	/** 从角色基础词条翻译得到的数值效果和常驻状态效果。 */
	FLxEffectPackage CharacterBaseEntryEffects;

	/** 记录末层应用前的数值，使即时属性修改也能先走原有层。 */
	TOptional<FLxTypedAttributeSnapshot> AttributesBeforeCharacterEntries;

	/** 选择通用与种族词条，并复用词条库转换成效果。 */
	void InitializeCharacterBaseEntries(const FLxCharacterBaseAttributeConfig& Config, ELxCharacterRaceType Race);

	/** 使用同一份前置属性解析所有来源，然后按配置顺序应用末层。 */
	void ApplyCharacterBaseEntryModifiers();

	/** 移除旧末层数值，保留当前资源余额。 */
	void RestoreAttributesBeforeCharacterEntries();

	/** 计算单条修正的实际值，兼容步长和逐点生效。 */
	bool ResolveModifierValue(const FLxAttributeModifierEffect& Effect, float& OutValue) const;

	/** 创建分类配置模板和运行时属性对象。 */
	void InitializeRuntimeAttributeSet();

	/** 初始化运行时分类属性并补满资源有效值。 */
	void InitializeAttributeTable();

	/** 从配置模板重新创建运行时分类属性对象。 */
	void ResetRuntimeAttributeSetFromConfiguration();

	/** 根据缓存词条重新计算六类属性。 */
	void RefreshCharacterAttributesByCachedEntries();

	/** 将一个通用词条翻译并应用到对应的独立属性结构。 */
	void ApplyModifierEffect(const FLxAttributeModifierEffect& InEffect, bool bAllowCurrentResource = true);

	/** 将恢复效果应用到资源属性结构。 */
	void ApplyRecoveryEffect(const FLxAttributeRecoveryEffect& InEffect);

	/** 按属性标签和字段读取属性影响词条使用的来源数值。 */
	bool TryGetAttributeFieldValue(FGameplayTag InAttributeIDTag, ELxAttributeModifierTarget InAttributeTarget,
		float& OutAttributeValue) const;

	/** 保存资源属性有效值。 */
	void CacheRuntimeResourceValues();

	/** 在重算后恢复资源属性有效值。 */
	void RestoreRuntimeResourceValues();

	/** 将全部资源属性的当前有效值设置为各自的上限值，仅用于角色首次初始化。 */
	void FillRuntimeResourceValuesToLimit();

	/** 修正各分类属性的数值范围。 */
	void NormalizeTypedAttributeValues(bool bClampCurrentResources = true);

	/** 判断属性公共信息是否满足词条目标。 */
	static bool AttributeMatchesEffect(const FLxCharacterAttributeCommonData& InAttributeData, FGameplayTag InAttributeIDTag,
		const TArray<ELxCharacterAttributeBusinessCategory>& InTargetBusinessCategories);

	/** 广播分类属性变化并生成网络快照。 */
	void BroadcastAttributeTableChanged();

	/** 只更新本次变化的资源快照并广播，避免周期恢复重复刷新移动和重算其他属性。 */
	void BroadcastResourceValuesChanged(const TArray<FLxResourceAttributeData>& InChangedResources);

	/** 结算共享的资源扣减，并按调用方式决定是否允许部分供给。 */
	float ApplySkillManaCost(float RequestedMana, float OutputLimit, bool bRequireFullCost);

	/** 分类属性网络快照复制回调。 */
	UFUNCTION(Category="角色|基础属性|网络", DisplayName="分类属性同步")
	void OnRep_TypedAttributeSnapshot();

	/** 六类独立属性的网络快照。 */
	UPROPERTY(ReplicatedUsing=OnRep_TypedAttributeSnapshot, VisibleAnywhere, Category="角色|基础属性|网络", DisplayName="分类属性网络快照")
	FLxTypedAttributeSnapshot ReplicatedTypedAttributeSnapshot;

};

/** 角色状态属性对象，保存并同步各业务分类的状态标签。 */
UCLASS(DisplayName="角色状态属性模块")
class LXARPG_API ULxStateAttributeDataModule : public ULxCharacterDataModule
{
	GENERATED_BODY()

	friend class ULxCharacterDataManagementComponent;
	friend class ULxCharacterDataTransactionComponent;

public:
	/** 注册状态标签的网络复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 获取指定分类下的状态标签。 */
	bool GetStateTagsByCategory(FGameplayTag InStateCategoryTag, FGameplayTagContainer& OutStateTags) const;

	/** 设置指定分类下的状态标签。 */
	bool SetStateTagsByCategory(FGameplayTag InStateCategoryTag, const FGameplayTagContainer& InStateTags);

	/** 添加状态标签。 */
	bool AddStateTag(FGameplayTag InStateCategoryTag, FGameplayTag InStateTag);

	/** 移除状态标签。 */
	bool RemoveStateTag(FGameplayTag InStateCategoryTag, FGameplayTag InStateTag);

	/** 判断是否拥有指定状态标签。 */
	bool HasStateTag(FGameplayTag InStateTag) const;

	/** 判断指定分类下是否拥有状态标签。 */
	bool HasStateTagInCategory(FGameplayTag InStateCategoryTag, FGameplayTag InStateTag) const;

	/** 获取全部状态标签。 */
	void GetAllStateTags(FGameplayTagContainer& OutStateTags) const;

	/** 清空指定分类下的全部状态标签。 */
	bool ClearStateTagsByCategory(FGameplayTag InStateCategoryTag);

	/** 添加由指定来源维持的状态，同一来源重复添加不会累加。 */
	UFUNCTION(BlueprintCallable, Category="角色|属性|状态", DisplayName="按来源维持状态")
	bool AddStateTagFromSource(FGameplayTag InStateCategoryTag, FGameplayTag InStateTag, FName SourceKey);

	/** 撤回指定来源的全部状态，保留直接设置和其他来源的状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|属性|状态", DisplayName="撤回来源状态")
	void RemoveStateTagsFromSource(FName SourceKey);

private:
	/** 按具体来源保存维持的状态标签。 */
	TMap<FName, FGameplayTagContainer> MaintainedStateTags;

	/** 分类中由普通状态接口直接设置的基础标签。 */
	TMap<FGameplayTag, FGameplayTagContainer> DirectStateTags;

	/** 合并基础状态和来源贡献，刷新实际状态并通知角色数据管理组件。 */
	void RefreshMaintainedStateTags(FGameplayTag InStateCategoryTag);

	/** 按分类查找状态标签容器。 */
	FGameplayTagContainer* FindStateContainer(FGameplayTag InStateCategoryTag);

	/** 按分类查找只读状态标签容器。 */
	const FGameplayTagContainer* FindStateContainer(FGameplayTag InStateCategoryTag) const;

	/** 通知统一属性组件状态标签已经变化。 */
	void NotifyStateTagsChanged(FGameplayTag InStateCategoryTag) const;

	/** 元素异常状态标签复制回调。 */
	UFUNCTION(Category="角色|属性|状态|网络", DisplayName="同步元素异常状态")
	void OnRep_ElementAbnormalStateTags();

	/** 生命周期状态标签复制回调。 */
	UFUNCTION(Category="角色|属性|状态|网络", DisplayName="同步生命周期状态")
	void OnRep_LifecycleStateTags();

	/** 移动状态标签复制回调。 */
	UFUNCTION(Category="角色|属性|状态|网络", DisplayName="同步移动状态")
	void OnRep_MovementStateTags();

	/** 战斗状态标签复制回调。 */
	UFUNCTION(Category="角色|属性|状态|网络", DisplayName="同步战斗状态")
	void OnRep_CombatStateTags();

	/** 元素异常状态标签。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_ElementAbnormalStateTags, Category="角色|属性|状态", DisplayName="元素异常状态标签", meta=(Categories="角色状态.元素异常状态"))
	FGameplayTagContainer ElementAbnormalStateTags;

	/** 生命周期状态标签。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_LifecycleStateTags, Category="角色|属性|状态", DisplayName="生命周期状态标签", meta=(Categories="角色状态.生命周期状态"))
	FGameplayTagContainer LifecycleStateTags;

	/** 角色移动状态标签。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_MovementStateTags, Category="角色|属性|状态", DisplayName="角色移动状态标签", meta=(Categories="角色状态.角色移动状态"))
	FGameplayTagContainer MovementStateTags;

	/** 战斗状态标签。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_CombatStateTags, Category="角色|属性|状态", DisplayName="战斗状态标签", meta=(Categories="角色状态.战斗状态"))
	FGameplayTagContainer CombatStateTags;
};

/** 角色阵营属性对象，保存阵营标签并计算角色关系。 */
UCLASS(DisplayName="角色阵营属性模块")
class LXARPG_API ULxFactionAttributeDataModule : public ULxCharacterDataModule
{
	GENERATED_BODY()

	friend class ULxCharacterDataManagementComponent;
	friend class ULxCharacterDataTransactionComponent;

public:
	/** 注册阵营数据网络复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 根据目标阵营标签判断阵营关系。 */
	ELxCharacterFactionRelation GetFactionRelation(const FGameplayTagContainer& InTargetFactionTags) const;

	/** 获取当前角色的我方阵营标签。 */
	FGameplayTagContainer GetFriendlyTags() const { return GetEffectiveFaction().FriendlyTags; }

	/** 判断当前是否尚未配置任何我方或敌对阵营标签。 */
	bool IsFactionConfigurationEmpty() const
	{
		return CharacterFaction.FriendlyTags.IsEmpty() && CharacterFaction.HostileTags.IsEmpty();
	}

	/** 设置完整角色阵营数据，供角色类型写入合理的默认阵营。 */
	UFUNCTION(BlueprintCallable, Category="角色|属性|阵营", DisplayName="设置角色阵营")
	void SetCharacterFactionData(const FLxCharacterFactionData& InCharacterFaction);

	/** 按角色类型补齐缺省阵营。 */
	void InitializeFaction();

	/** 处理自身、队伍与目标角色的阵营关系。 */
	ELxCharacterFactionRelation GetCharacterFactionRelation(const ALxBaseCharacter* TargetCharacter) const;

private:
	/** 在队期间读取队长当前配置，离队即使用本体原有数据。 */
	FLxCharacterFactionData GetEffectiveFaction() const;
	friend class ULxCharacterDataTransactionComponent;

	/** 当前角色用于判断友方、敌对方和中立方的阵营标签配置。 */
	UPROPERTY(EditAnywhere, Replicated, Category="角色|属性|阵营", DisplayName="角色阵营")
	FLxCharacterFactionData CharacterFaction;
};

/** 角色生命周期特殊属性业务对象，负责死亡与复活时的移动控制。 */
UCLASS(DisplayName="角色生命周期属性模块")
class LXARPG_API ULxLifecycleAttributeDataModule : public ULxCharacterDataModule
{
	GENERATED_BODY()

	friend class ULxCharacterDataManagementComponent;
	friend class ULxCharacterDataTransactionComponent;

public:
	/** 根据当前存活状态应用移动控制、倒地动画和延迟销毁逻辑。 */
	void ApplyLifecycleState(bool bInAlive);

	/** 在生命扣除触发死亡广播之前记录这次致命命中。 */
	void RecordFatalImpact(const FLxDeathImpact& Impact) { DeathImpact = Impact; }

	/** 存档和菜单预览使用接管物理前的网格变换。 */
	FTransform GetPresentationTransform(const FTransform& Current) const { return bRagdollActive ? MeshRelative : Current; }

	/** 判断角色当前是否存活。 */
	bool IsCharacterAlive() const { return bIsAlive; }

	/** 设置角色当前存活状态，并通知统一属性组件。 */
	void SetCharacterAliveState(bool bInAlive);

	/** 设置生命值归零后是否等待AI行为树明确进入死亡。 */
	void SetDeferDeathForAI(bool bInDefer) { bDeferDeathForAI = bInDefer; }

	/** 注册存活状态网络复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 获取存活状态标签。 */
	FGameplayTag GetAliveStateTag() const { return AliveStateTag; }

	/** 获取死亡状态标签。 */
	FGameplayTag GetDeadStateTag() const { return DeadStateTag; }

	/** 进入存活状态。 */
	void SetCharacterAlive() { SetCharacterAliveState(true); }

	/** 进入死亡状态。 */
	void SetCharacterDead() { SetCharacterAliveState(false); }

	/** 返回当前存活或死亡标签。 */
	FGameplayTag GetCurrentLifecycleStateTag() const { return bIsAlive ? AliveStateTag : DeadStateTag; }

protected:
	/** 死亡时是否禁用角色移动。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡时禁用移动")
	bool bDisableMovementWhenDead = true;

	/** 角色死亡后是否自动销毁角色对象。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡后销毁角色")
	bool bDestroyCharacterWhenDead = true;

	/** 角色死亡后等待多少秒销毁角色对象。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡后销毁延迟", meta=(ClampMin="0.0", UIMin="0.0", Units="s"))
	float DeathDestroyDelay = 2.0f;

	/** 角色进入死亡状态时发送给动画系统的倒地动画类型。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="倒地动画类型")
	ELxCharacterMotionType DeathAnimationType = ELxCharacterMotionType::Dead;

	/** 存活状态标签。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="存活状态标签", meta=(Categories="角色状态.生命周期状态"))
	FGameplayTag AliveStateTag;

	/** 死亡状态标签。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色|特殊属性|生命周期", DisplayName="死亡状态标签", meta=(Categories="角色状态.生命周期状态"))
	FGameplayTag DeadStateTag;

private:
	/** 死亡上下文与存活位同属一个复制对象。 */
	UPROPERTY(Replicated) FLxDeathImpact DeathImpact;
	/** 复制本次死亡是否应使用怪物尸体，兼容客户端尚无刷怪点引用。 */
	UPROPERTY(Replicated)
	bool bMonsterCorpse = false;
	/** 按角色动作集接管或还原网格和胶囊碰撞。 */
	void SetDeathPhysics(bool bEnable);
	/** 是否已经完成本次物理接管。 */
	bool bRagdollActive = false;
	/** 复活时恢复的网格相对变换。 */
	FTransform MeshRelative;
	/** 复活时恢复的原始挂接父组件。 */
	TWeakObjectPtr<USceneComponent> MeshParent;
	/** 原网格挂点。 */
	FName MeshSocket;
	/** 原网格碰撞预设。 */
	FName MeshProfile;
	/** 原网格碰撞开关。 */
	ECollisionEnabled::Type MeshCollision = ECollisionEnabled::NoCollision;
	/** 原胶囊碰撞开关。 */
	ECollisionEnabled::Type CapsuleCollision = ECollisionEnabled::QueryAndPhysics;
	/** 保存角色原网格自定义通道响应。 */
	FCollisionResponseContainer MeshResponses;
	/** 保存网格原碰撞对象类型。 */
	ECollisionChannel MeshObjectType = ECC_Pawn;

	/** 存活状态复制回调。 */
	UFUNCTION(Category="角色|属性|生命周期|网络", DisplayName="同步角色存活状态")
	void OnRep_IsAlive();

	/** 角色属性变化时检查生命值是否已经归零。 */
	UFUNCTION(Category="角色|特殊属性|生命周期", DisplayName="处理生命周期属性变化")
	void HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot);

	/** 在权威端根据指定属性快照检查并触发死亡。 */
	void EvaluateDeathFromAttributeSnapshot(const FLxTypedAttributeSnapshot& AttributeSnapshot) const;

	/** 对死亡角色播放倒地动画，并由权威端启动销毁倒计时。 */
	void StartDeathSequence();

	/** 当前死亡表现和销毁倒计时是否已经启动。 */
	bool bDeathSequenceStarted = false;
	/** AI角色等待行为树执行进入死亡时保持存活状态。 */
	bool bDeferDeathForAI = false;

	/** 当前角色是否存活。 */
	UPROPERTY(VisibleAnywhere, ReplicatedUsing=OnRep_IsAlive, Category="角色|属性|生命周期", DisplayName="角色是否存活")
	bool bIsAlive = true;

public:
	/** 创建生命周期特殊属性并设置默认状态标签。 */
	ULxLifecycleAttributeDataModule();
};
