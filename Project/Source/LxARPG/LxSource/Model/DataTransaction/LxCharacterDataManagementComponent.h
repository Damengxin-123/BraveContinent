#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxCharacterDataManagementComponent.generated.h"

class ULxManagedEffectProcessModule;
class ULxManagedEffectCacheModule;
class ULxManagedEffectTransferModule;
class ULxManagedDamageCalculationFlow;
class ULxEntryEffectDataModule;
class ULxBaseAttributeDataModule;
class ULxStateAttributeDataModule;
class ULxFactionAttributeDataModule;
class ULxLifecycleAttributeDataModule;
class ULxCharacterDataTransactionComponent;
struct FLxStateChangeEffect;
struct FLxTypedAttributeSnapshot;

/** 角色数据管理组件，随角色创建并自动登记自身功能。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(DisplayName="角色数据管理组件"))
class LXARPG_API ULxCharacterDataManagementComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()

public:
	/** 为每个角色创建属性与词条业务对象。 */
	ULxCharacterDataManagementComponent();

	/** 返回本组件固定提供的角色功能。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override final { return ELxCharacterFeature::DataManagement; }

	/** 装载独立属性，重复调用不会重置数据。 */
	virtual void BaseComponentInitialize() override;

	/** 登记四个复制子对象。 */
	virtual void ReadyForReplication() override;

protected:
	/** 自动启动属性和恢复。 */
	virtual void BeginPlay() override;

	/** 关闭恢复计时器和内部事件。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 角色身份和外观预览存档。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxRoleProfileSaveModule> ProfileSave;
	friend class ULxEntryEffectDataModule;
	friend class ULxCharacterDataModule;
	friend class ULxManagedEffectProcessModule;

	/** 新角色的计算流程类型，未指定时使用独立原生结算。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|效果处理", DisplayName="事务伤害计算流程")
	TSubclassOf<ULxManagedDamageCalculationFlow> DamageFlowClass;

	/** 持有本角色的效果处理模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedEffectProcessModule> EffectProcess;

	/** 持有本角色的效果缓存模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedEffectCacheModule> EffectCache;

	/** 持有本角色的效果传递模块。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedEffectTransferModule> EffectTransfer;

	friend class ULxBaseAttributeDataModule;

	/** 服务器独立管理词条周期，客户端只接收属性和增益结果。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxEntryEffectDataModule> EntryEffects;
	friend class ULxStateAttributeDataModule;
	friend class ULxLifecycleAttributeDataModule;
	friend class ULxFactionAttributeDataModule;

	/** 防止重复加载角色配置。 */
	bool bDataInitialized = false;

	/** 仅在注册期间向事务接口发送事件。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> EventTarget;

	/** 转发属性快照。 */
	void HandleSnapshot(const FLxTypedAttributeSnapshot& Snapshot);

	/** 转发状态变化。 */
	void HandleStateAttributeChanged(FGameplayTag Category, const FGameplayTagContainer& Tags);

	/** 同步生命周期标签、恢复和通知。 */
	void HandleLifecycleAttributeChanged(bool bAlive);

	/** 查询本角色的存活状态。 */
	bool IsAlive() const;

	/** 由生命值归零进入死亡流程。 */
	void EnterDeath();

	/** 将基础词条直接应用至本地状态模块。 */
	void ApplyBaseStates(const TArray<FLxStateChangeEffect>& Effects);

	/** 计算当前装备的魔力输出增幅。 */
	float GetManaGemBonus() const;

	friend class ULxCharacterDataTransactionComponent;

	/** 注册功能时连接事务事件出口。 */
	void BindAttributes(ULxCharacterDataTransactionComponent& Transaction);

	/** 撤销注册时解除事件出口。 */
	void UnbindAttributes(ULxCharacterDataTransactionComponent& Transaction);

	/** 管理角色基础属性。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxBaseAttributeDataModule> BaseAttributes;

	/** 管理角色状态属性。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxStateAttributeDataModule> StateAttributes;

	/** 管理角色阵营属性。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxFactionAttributeDataModule> FactionAttributes;

	/** 管理角色生命周期属性。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxLifecycleAttributeDataModule> LifecycleAttributes;
};
