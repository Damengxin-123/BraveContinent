#pragma once

#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionProfile.h"
#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxManagedMovementModules.generated.h"

class ACharacter;
class AActor;
class ULxMotionSet;
class ULxAnimInstanceBase;
class UAnimInstance;
class ULxRetargetedCharacterMesh;
class ULxCharacterMovementManagementComponent;
class ULxCharacterDataTransactionComponent;

/** 角色即时行为状态变化事件。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnManagedBehaviorChanged, FGameplayTag, bool);

/** 角色基础运动信号变化事件。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnManagedBaseMotion, const FLxCharacterMotionSignal&);

/** 角色动作运动信号变化事件。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnManagedActionMotion, const FLxCharacterMotionSignal&);

/** 战斗架势变化时刷新装备挂点。 */
DECLARE_MULTICAST_DELEGATE(FOnManagedStance);

/** 运动业务共用的角色和世界访问入口。 */
UCLASS(Abstract)
class LXARPG_API ULxManagedMotionBase : public UObject
{
	GENERATED_BODY()
public:
	/** 支持作为管理组件的网络子对象。 */
	virtual bool IsSupportedForNetworking() const override { return true; }
	/** 计时和导航使用所属角色的世界。 */
	virtual UWorld* GetWorld() const override;
protected:
	/** 取得持有本模块的运动管理组件。 */
	ULxCharacterMovementManagementComponent* Manager() const;
	/** 获取运动控制对象。 */
	AActor* GetOwner() const;
	/** 原生角色即可独立执行运动。 */
	ACharacter* GetCharacterOwner() const;
	/** 读取本角色的事务入口。 */
	ULxCharacterDataTransactionComponent* Transaction() const;
};

/** 维护输入、导航、行为标签、朝向、战斗架势以及运动采样。 */
UCLASS(EditInlineNew, DefaultToInstanced, meta=(DisplayName="角色行为控制模块"))
class LXARPG_API ULxManagedBehaviorModule final : public ULxManagedMotionBase
{
	GENERATED_BODY()
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
public:
	/** 建立角色绑定并采样初始姿势。 */
	void Initialize();
	/** 释放朝向与行为占用，恢复引擎旋转设置。 */
	void Shutdown();
	/** 推进朝向、架势和行为采样。 */
	void Advance(float DeltaTime);
	/** 注册复制字段。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 设置行为树当前动作标识，由角色运动模块选择倍率；传入无可释放覆盖。 */
	void SetBehaviorMotion(ELxCharacterMotionType InMotionType);

	/** 获取行为树与动画蓝图共用的当前动作类型；无覆盖时返回真实运动采样类型。 */
	ELxCharacterMotionType GetCurrentMotionType() const;

	/** 获取应用于属性加成后速度的倍率。 */
	float GetMovementSpeedMultiplier() const;

	/** 获取行为树请求的类型，供共用运动组件选择档位，不混入动画采样结果。 */
	ELxCharacterMotionType GetRequestedBehaviorMotionType() const { return BehaviorMotionType; }


	/** 按引用计数激活一个可并存的即时行为状态。 */
	void AddBehaviorState(FGameplayTag InBehaviorStateTag);

	/** 释放一次即时行为状态引用，所有引用释放后状态才会结束。 */
	void RemoveBehaviorState(FGameplayTag InBehaviorStateTag);

	/** 判断角色当前是否拥有指定即时行为状态。 */
	bool HasBehaviorState(FGameplayTag InBehaviorStateTag) const;

	/** 获取角色当前全部即时行为状态。 */
	const FGameplayTagContainer& GetActiveBehaviorStateTags() const { return ActiveBehaviorStateTags; }

	/** 是否处于武器出鞘或徒手举拳的状态。 */
	bool IsCombatStanceActive() const { return bCombatStanceActive; }

	/** 由 AI 决策维持持械架势，直到脱战、休眠或更换控制角色。 */
	void SetAICombatEngaged(bool bEngaged);
	/** 即时战斗状态或指令显式指定持械；清空后交回常规控制。 */
	void SetInstantWeaponStance(TOptional<bool> Stance);

	/** 通知装备表现和运动系统战斗架势已变化。 */
	FOnManagedStance OnCombatStanceChanged;


	/** 立即根据真实移动状态刷新基础行为和动画运动信号。 */
	void RefreshBaseBehaviorState();

	/** 向动画处理组件广播基础运动信号。 */
	void SendBaseAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 向动画处理组件广播动作运动信号，类型为无时清空动作通道。 */
	void SendActionAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 重新广播最近一次基础运动信号，供动画处理组件晚于行为组件初始化时同步。 */
	void ResendCurrentBaseAnimationMotionSignal();

	/** 即时行为状态变化事件。 */
	FOnManagedBehaviorChanged OnBehaviorStateChanged;

	/** 基础运动信号变化事件。 */
	FOnManagedBaseMotion OnBaseMotionSignalChanged;

	/** 动作运动信号变化事件。 */
	FOnManagedActionMotion OnActionMotionSignalChanged;

	/** 读取独立动作通道信号，供新加入仇恨列表的观察者同步。 */
	FLxCharacterMotionSignal GetCurrentActionMotionSignal() const { return LastActionMotionSignal; }

protected:
	/** 根据真实水平速度选择地面运动动画，派生运动组件负责三档判定。 */
	ELxCharacterMotionType ResolveGroundMotionType(float HorizontalSpeed) const;
	/** 基础行为状态采样间隔。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|采样", DisplayName="行为状态采样间隔",
		meta=(ClampMin="0.0", Units="s"))
	float BehaviorSampleInterval = 0.05f;

	/** 低于该二维速度时将角色判断为待机。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|采样", DisplayName="待机速度阈值",
		meta=(ClampMin="0.0", Units="m/s"))
	float IdleSpeedThreshold = 0.03f;


	/** 速度变化超过该值时刷新移动动画播放速率。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|动画", DisplayName="动画速度刷新阈值",
		meta=(ClampMin="0.0", Units="m/s"))
	float AnimationSpeedRefreshThreshold = 0.10f;

	/** 移动方向变化超过该角度时刷新动画方向。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|动画", DisplayName="动画方向刷新角度",
		meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float AnimationDirectionRefreshAngle = 10.0f;


	/** 攻击期间沿用输入方向移动，按该倍率限制地面步态速度。 */
	UPROPERTY(EditAnywhere, Category="角色|运动|战斗架势", DisplayName="攻击移动速度倍率",
		meta=(ClampMin="0.01", ClampMax="1.00"))
	float AttackMovementSpeedMultiplier = 0.60f;

	/** 最后一次战斗活动结束后，收起武器前保留架势的时间。 */
	UPROPERTY(EditAnywhere, Category="角色|运动|战斗架势", DisplayName="战斗架势保持时间",
		meta=(ClampMin="0.00", Units="s"))
	float CombatStanceHoldSeconds = 4.00f;

private:
	/** 开启战斗架势，并刷新脱战倒计时。 */
	void RefreshCombatStance();
	/** 权威端在动作结束后累计空闲时间，倒地时立即退出。 */
	void UpdateCombatStance(float DeltaTime);
	/** 更新架势并通知使用者。 */
	void SetCombatStanceActive(bool bActive);
	/** 远端收到战斗架势后同步装备表现。 */
	UFUNCTION()
	void OnRep_CombatStanceActive();
	/** 权威端维护的战斗架势，供移动姿态及武器挂点共同读取。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_CombatStanceActive)
	bool bCombatStanceActive = false;
	/** 当前是否有仍在播放的战斗动作。 */
	bool bCombatActionActive = false;
	/** AI 仍处于警戒或交战决策时，禁止架势因动作间隔自然结束。 */
	bool bAICombatEngaged = false;
	/** 即时战斗执行期间拥有的持械策略。 */
	TOptional<bool> InstantWeaponStance;
	/** 当前动作通道是否正在播放攻击，用于徒手等未单独登记近战占用的动作。 */
	bool bAttackMotionActive = false;
	/** 最近一次战斗活动结束后剩余的架势保持秒数。 */
	float CombatStanceRemainingSeconds = 0.00f;

	/** 同步倍率后重新计算属性速度，避免客户端保留旧的移动上限。 */
	UFUNCTION()
	void OnRep_MovementSpeedMultiplier();

	/** 当前行为节点的语义运动类型，独立于实际速度及技能动画信号。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_MovementSpeedMultiplier)
	ELxCharacterMotionType BehaviorMotionType = ELxCharacterMotionType::None;

	/** 缓存所属角色。 */
	void CacheOwnerCharacter();


	/** 设置由物理移动采样独占管理的移动状态标签。 */
	void SetLocomotionState(FGameplayTag InLocomotionStateTag);

	/** 直接改变活动状态并广播变化。 */
	void SetBehaviorStateActive(FGameplayTag InBehaviorStateTag, bool bInActive);

	/** 广播复制前后发生变化的状态。 */
	void BroadcastBehaviorStateDifferences(const FGameplayTagContainer& InOldStateTags);

	/** 判断新的真实运动信号是否需要发送到动画处理组件。 */
	bool ShouldSendBaseAnimationSignal(const FLxCharacterMotionSignal& InSignal) const;

	/** 行为状态网络复制回调。 */
	UFUNCTION()
	void OnRep_ActiveBehaviorStateTags(const FGameplayTagContainer& InOldStateTags);

	/** 当前组件所属角色。 */
	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter = nullptr;

	/** 当前全部即时行为状态，允许移动、瞄准和技能等状态同时存在。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_ActiveBehaviorStateTags)
	FGameplayTagContainer ActiveBehaviorStateTags;

	/** 外部行为状态请求引用计数。 */
	TMap<FGameplayTag, int32> BehaviorStateRequestCounts;

	/** 由数据管理组件维持的交战状态，独立于主动请求计数。 */
	FGameplayTagContainer ExternalCombatTags;

	/** 当前由移动物理采样维护的独占移动状态。 */
	FGameplayTag CurrentLocomotionStateTag;


	/** 基础行为状态采样累计时间。 */
	float BehaviorSampleAccumulator = 0.0f;

	/** 最近一次已经发送的基础动画运动信号。 */
	FLxCharacterMotionSignal LastBaseAnimationSignal;
	/** 当前动作的开始或结束信号，供观察者订阅后读取。 */
	FLxCharacterMotionSignal LastActionMotionSignal;

	/** 是否已经发送过至少一次基础动画运动信号。 */
	bool bHasSentBaseAnimationSignal = false;

	/** 上一次真实运动采样时角色是否处于下落状态。 */
	bool bWasFalling = false;

};


/** 独立管理基础、动作两个动画通道及通知。 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced, meta=(DisplayName="角色动画处理模块"))
class LXARPG_API ULxManagedAnimationModule : public ULxManagedMotionBase
{
	GENERATED_BODY()
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxCharacterDataTransactionComponent;
	friend class ULxMotionCalculationModule;
public:
	/** 根据当前姿态优先级选择一个独立叠加层。 */
	void RefreshPosturePlan();
	/** 只读叠加指令，普通角色没有资源时为空。 */
	const FLxMotionPlayback& Posture() const { return PosturePlan; }
	/** 查询本次基础或动作播放指令。 */
	const FLxMotionPlayback& Plan(bool bAction) const { return bAction ? ActionPlan : BasePlan; }
	/** 保留动作编号并仅更新播放参数。 */
	void RefreshPlan(bool bAction);
	/** 单节点步态也由计算模块提供倍率。 */
	float OutfitRate(float SpeedMeters) const;
	/** 未指定时使用角色自身配置的动作集。 */
	UPROPERTY(EditDefaultsOnly, Category="角色|动画", DisplayName="动作集覆盖")
	TObjectPtr<ULxMotionSet> MotionSetOverride;
	/** 在游戏线程切换共享图，记录切换前的动画模式。 */
	void RefreshGraph();
	/** 未提供专用飞行动画时复用滞空动作；接入专用飞行节点后可关闭。 */
	UPROPERTY(EditAnywhere, Category="角色动画|飞行", meta=(DisplayName="飞行复用滞空动画"))
	bool bUseAirborneAnimationForFlight = true;
	/** 返回与当前网格骨架相符的动作集。 */
	ULxMotionSet* GetActiveMotionSet() const;

	/** 初始化动画处理模块并读取当前行为状态。 */
	void Initialize();

	/** 组件销毁时解除运动信号绑定。 */
	void Shutdown();

	/** 接收运动分析组件输出的基础运动信号。 */
	void ReceiveBaseMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 接收运动分析组件输出的动作运动信号。 */
	void ReceiveActionMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 保持或恢复当前技能动作姿势，不重新请求播放，也不暂停网格或基础移动动画。 */
	void SetSkillActionPoseHeld(bool bHeld);

	/** 获取最近一次生成的基础动画播放信号。 */
	const FLxCharacterAnimationSignal& GetCurrentBaseAnimationSignal() const { return CurrentBaseAnimationSignal; }

	/** 获取最近一次生成的动作动画播放信号。 */
	const FLxCharacterAnimationSignal& GetCurrentActionAnimationSignal() const { return CurrentActionAnimationSignal; }

	/** 获取行为控制模块最近同步到动画层的全部即时行为状态。 */
	const FGameplayTagContainer& GetCurrentBehaviorStateTags() const { return CurrentBehaviorStateTags; }

protected:
	/** 将运动信号转换为动画播放信号，蓝图可重写以接入职业、武器、Buff 等配置。 */
	UFUNCTION(BlueprintNativeEvent, Category="角色动画|动画处理", DisplayName="转换为动画信号")
	FLxCharacterAnimationSignal ConvertMotionSignalToAnimationSignal(const FLxCharacterMotionSignal& InMotionSignal) const;
	virtual FLxCharacterAnimationSignal ConvertMotionSignalToAnimationSignal_Implementation(const FLxCharacterMotionSignal& InMotionSignal) const;

private:
	/** 接收动画实例统一收集的事件，只负责逐层转发。 */
	void HandleAnimationEvent(const FLxCharacterAnimationEvent& Event);
	/** 施法期间保证权威端离屏角色也推进序列通知并更新技能锚点。 */
	void SetSkillAnimationTickRequired(bool bRequired);
	/** 是否临时覆盖了网格更新策略。 */
	bool bSkillAnimationTickRequired = false;
	/** 施法开始前的网格可见性更新策略。 */
	uint8 SavedVisibilityTickOption = 0;
	/** 施法开始前的更新频率优化开关。 */
	bool bSavedUpdateRateOptimizations = false;
	/** 接收统一行为控制模块广播的即时状态变化。 */
	UFUNCTION()
	void ReceiveBehaviorStateChanged(FGameplayTag InBehaviorStateTag, bool bInActive);
	/** 刷新网格动画实例并重放两通道缓存；返回是否已向新实例同步信号。 */
	bool EnsureAnimationInstanceCached();

	/** 缓存角色的可选重定向外观，用于按目标步幅驱动共享步行动画。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxRetargetedCharacterMesh> RetargetedMesh = nullptr;

	/** 当前角色网格使用的动画实例。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxAnimInstanceBase> AnimInstance = nullptr;

	/** 最近一次生成的基础动画播放信号。 */
	UPROPERTY(Transient)
	FLxCharacterAnimationSignal CurrentBaseAnimationSignal;

	/** 最近一次生成的动作动画播放信号。 */
	UPROPERTY(Transient)
	FLxCharacterAnimationSignal CurrentActionAnimationSignal;

	/** 当前动画层缓存的角色即时行为状态。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="角色动画|行为状态", DisplayName="当前动画行为状态",
		meta=(AllowPrivateAccess="true"))
	FGameplayTagContainer CurrentBehaviorStateTags;

	/** 动画处理组件是否正在初始化，用于阻止运动信号回调造成重入。 */
	bool bAnimationProcessInitializing = false;

	/** 动画处理组件是否已经完成初始化。 */
	bool bAnimationProcessInitialized = false;
	/** 游戏线程计算完成的基础播放指令。 */
	UPROPERTY(Transient)
	FLxMotionPlayback BasePlan;
	/** 不干扰基础和动作通道的姿态层。 */
	UPROPERTY(Transient)
	FLxMotionPlayback PosturePlan;
	/** 游戏线程计算完成的动作播放指令。 */
	UPROPERTY(Transient)
	FLxMotionPlayback ActionPlan;
	/** 将源信号与蓝图例外合成为最终指令。 */
	FLxMotionPlayback BuildPlan(const FLxCharacterMotionSignal& Signal, bool bAction) const;
	/** 首次应用共享图前的原生动画类。 */
	UPROPERTY(Transient)
	TSubclassOf<UAnimInstance> OriginalClass;
	/** 本模块曾安装的动画类，避免覆盖外部替换。 */
	UPROPERTY(Transient)
	TSubclassOf<UAnimInstance> InstalledClass;
	/** 恢复角色此前的动画模式。 */
	uint8 OriginalMode = 0;
	/** 释放本模块对动画图的配置。 */
	void RestoreGraph();
};
