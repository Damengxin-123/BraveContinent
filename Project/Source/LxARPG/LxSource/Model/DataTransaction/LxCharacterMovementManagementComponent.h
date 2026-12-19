#pragma once

#include "CoreMinimal.h"
#include "LxMotionEventModule.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxCharacterMovementManagementComponent.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxManagedBehaviorModule;
class ULxManagedAnimationModule;
class ULxManagedCombatMotion;

/** 角色运动统一入口。采样运动状态，调度动画表现和通知。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(BlueprintSpawnableComponent, DisplayName="角色运动管理组件"))
class LXARPG_API ULxCharacterMovementManagementComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()

public:
	/** 复制权威动作的可恢复快照。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 创建每个角色独有的运动模块。 */
	ULxCharacterMovementManagementComponent();
	/** 注册运动管理能力。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override final { return ELxCharacterFeature::MovementManagement; }
	/** 接管运动更新并初始化各通道，允许重复请求。 */
	virtual void BaseComponentInitialize() override;
	/** 复制表现所需的行为状态。 */
	virtual void ReadyForReplication() override;
	/** 统一驱动运动采样和动画表现。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

protected:
	/** 独立组件在开始游戏时自动启用。 */
	virtual void BeginPlay() override;
	/** 停止运动表现并恢复网格参数。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 解绑后允许后续重新注册。 */
	virtual void OnUnregister() override;
	/** 运行中重新注册时恢复运动。 */
	virtual void OnRegister() override;

private:
	friend class ULxMotionEventModule;
	/** 只持有本角色的运动事件和时间轴。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxMotionEventModule> Events;
	friend class ULxMotionCalculationModule;
	/** 统一选择动画资产与速率。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxMotionCalculationModule> Calculation;
	friend class ULxMotionConfigModule;
	/** 汇合共享配置、角色覆盖、职业、装备及临时动作。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxMotionConfigModule> Config;
	/** 资源或网格变化后刷新表现。 */
	void RebuildPresentation();

	friend class ULxMotionStateModule;
	/** 保留活动步态、动作和叠加姿态。 */
	UPROPERTY(Instanced)
	TObjectPtr<class ULxMotionStateModule> States;
	/** 合并同一帧的装备、职业与标签变化。 */
	UFUNCTION()
	void MarkMotionContextDirty();
	/** 等到所有装备和属性监听器完成，再重新计算静态变体。 */
	bool bContextDirty = false;
	/** 刷新装备、战斗姿态。 */
	void RefreshPostures();
	/** 状态解析完成后提交到动画和事务观察者。 */
	void PresentSignal(const FLxCharacterMotionSignal& Signal, bool bAction);

	/** 没有动画蓝图时的衣装待机动画。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> OutfitIdle;
	/** 单节点步行动画。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> OutfitWalk;
	/** 更新单节点动画，保持技能和休息动作优先。 */
	void UpdateOutfitMotion();
	/** 切换休息动画与胶囊碰撞。 */
	void ApplyRestPose(class ALxRestSeat* Seat);
	/** 休息前动画模式。 */
	uint8 StandingAnimationMode = 0;
	/** 防止重复覆盖原始姿态。 */
	bool bInRestPose = false;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxManagedMotionBase;
	friend class ULxManagedBehaviorModule;
	friend class ULxManagedAnimationModule;
	friend class ULxManagedCombatMotion;

	/** 行为控制业务对象。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|运动", DisplayName="行为控制", Instanced)
	TObjectPtr<ULxManagedBehaviorModule> Behavior;
	/** 动画处理业务对象。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|运动", DisplayName="动画处理", Instanced)
	TObjectPtr<ULxManagedAnimationModule> Animation;
	/** 战斗动作业务对象。 */
	UPROPERTY(Instanced)
	TObjectPtr<ULxManagedCombatMotion> CombatMotion;

	/** 本次持有的事务入口，避免每帧反复扫描角色组件。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> BoundTransaction;
	/** 已建立模块间的监听。 */
	bool bInitialized = false;
	/** 本管理组件拥有的技能动作标识。 */
	FGuid ManagedMotionId;
	/** 查询所属事务入口。 */
	ULxCharacterDataTransactionComponent* GetTransaction() const;
	/** 释放本次运动会话。 */
	void Shutdown();
	/** 没有属性功能时默认视作存活。 */
	bool IsAlive() const;
	/** 角色生命周期变化时清理动作与姿态。 */
	UFUNCTION()
	void HandleLife(bool bAlive, FGameplayTag StateTag);
	/** 将战斗状态和即时运动状态合并。 */
	UFUNCTION()
	void HandleStates(FGameplayTag CategoryTag, const FGameplayTagContainer& StateTags);
	/** 将行为状态同步给动画通道及事务监听器。 */
	void ForwardState(FGameplayTag Tag, bool bActive);
	/** 分发基础动作。 */
	void ForwardBase(const FLxCharacterMotionSignal& Signal);
	/** 分发上半身与全身动作。 */
	void ForwardAction(const FLxCharacterMotionSignal& Signal);
	/** 刷新武器架势。 */
	void ForwardStance();
	/** 通过来源编号验证动画通知。 */
	void ForwardNotify(const FLxCharacterAnimationEvent& Event);
	/** 判断动作通道是否空闲。 */
	bool CanPlayManagedMotion() const;
	/** 启动技能动作。 */
	bool StartManagedMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion);
	/** 由战斗事务要求保持或恢复指定动作。 */
	void HoldManagedMotion(FGuid Id, bool bHeld);
	/** 只能结束指定编号的动作。 */
	void StopManagedMotion(FGuid Id);
	/** 服务端提交新版本，并同步给已经相关的客户端。 */
	void CommitManagedMotion(FLxMotionSync Snapshot);
	/** 可靠接收短动作，持续复制负责后来加入的客户端。 */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastManagedMotion(const FLxMotionSync& Snapshot);
	/** 接收最新的完整状态。 */
	UFUNCTION()
	void OnRep_ManagedMotion();
	/** 本地统一应用动作，按版本拒绝过时事件。 */
	void ApplyManagedMotion(const FLxMotionSync& Snapshot);
	/** 当前服务端动作，保留给中途加入的客户端。 */
	UPROPERTY(ReplicatedUsing=OnRep_ManagedMotion)
	FLxMotionSync ManagedSnapshot;
	/** 当前实例最近应用的动作版本。 */
	uint32 AppliedRevision = 0;
	/** 将本地玩家新增的行为状态同步到服务端权威组件。 */
	UFUNCTION(Server, Reliable)
	void ServerAddBehaviorState(FGameplayTag InBehaviorStateTag);

	/** 将本地玩家释放的行为状态同步到服务端权威组件。 */
	UFUNCTION(Server, Reliable)
	void ServerRemoveBehaviorState(FGameplayTag InBehaviorStateTag);

};
