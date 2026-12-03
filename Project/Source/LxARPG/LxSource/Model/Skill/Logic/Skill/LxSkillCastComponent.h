#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "GameplayTagContainer.h"
#include "TimerManager.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatModuleBase.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillCastContext.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEnum.h"
#include "LxSkillCastComponent.generated.h"

class ULxPlayerAimModule;
class ALxSkillFlowExecution;
class ULxSkill;
struct FLxPlayerAimResult;
struct FLxSkillEntryPackage;
class ULxSkillItem;

/** 按住施法的充能进度通知，技能标签和进度同时供界面与表现使用。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLxHeldSkillChargeChanged, FGameplayTag, SkillId, float, Progress);

/** 动画释放通知到达时需要执行的技能事件类型。 */
enum class ELxPendingSkillReleaseExecution : uint8
{
	None,
	Direct,
	Charge,
	Sustained,
	ManaCharge
};

/** 技能释放模块，解释开始、结束、取消等释放输入并调用对应技能流程。 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced, DisplayName="技能释放模块")
class LXARPG_API ULxSkillCastModule : public ULxCharacterCombatModuleBase
{
	GENERATED_BODY()

public:
	/** 按下切换指定开关技能，已开启时优先关闭，不依赖普通施法槽位。 */
	bool ToggleSkill(ULxSkill* Skill, const FLxSkillCastContext& Context);
	/** 查询某个技能物品是否已开启，客户端读取同步标签。 */
	UFUNCTION(BlueprintPure, Category="技能|开关", meta=(DisplayName="开关技能是否开启"))
	bool IsToggleSkillActive(FGameplayTag SkillId) const { return ActiveToggleSkillIds.HasTagExact(SkillId); }
	/** 角色死亡或销毁时关闭全部后台技能，不影响一般施法取消语义。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="技能|开关", meta=(DisplayName="关闭全部开关技能"))
	void StopAllToggleSkills();
	/** 创建技能释放模块。 */
	ULxSkillCastModule();

	/** 绑定统一战斗组件并建立初始释放上下文。 */
	virtual void InitializeModule(ULxCharacterCombatComponent* InOwnerComponent) override;

	/** 取消当前技能并解除瞄准事件。 */
	virtual void ShutdownModule() override;

	/** 同步按住状态、选中技能标签和充能进度。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 按下攻击键时开始使用技能物品，整个按住期间仅启动一次角色动画。 */
	UFUNCTION(BlueprintCallable, Category="技能|持续施法", DisplayName="开始按住技能施法")
	bool StartHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext);

	/** 按住期间切换技能，保留当前角色姿势并重新计算本次技能充能。 */
	UFUNCTION(BlueprintCallable, Category="技能|持续施法", DisplayName="切换按住施法技能")
	bool SwitchHeldSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext);

	/** 松开或取消攻击键，结束受控效果与供能并解除角色姿势。 */
	UFUNCTION(BlueprintCallable, Category="技能|持续施法", DisplayName="停止按住技能施法")
	bool StopHeldSkillCast(bool bCancel = false);

	/** 使用运行对象开始按住施法，供角色逻辑和独立测试调用。 */
	bool StartHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 使用运行对象切换技能，保持动画的会话编号不变。 */
	bool SwitchHeldSkill(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 动画到达伸出法杖等供能姿势时报告就绪，仅服务端消费一次。 */
	UFUNCTION(BlueprintCallable, Category="技能|持续施法", DisplayName="报告技能供能姿势就绪")
	bool ReportHeldCastPoseReady();

	/** 查询攻击键是否仍然维持本次施法会话。 */
	UFUNCTION(BlueprintPure, Category="技能|持续施法", DisplayName="是否正在按住施法")
	bool IsHoldingSkillCast() const { return bHoldingSkillCast; }

	/** 获取当前选中技能的魔力充能进度。 */
	UFUNCTION(BlueprintPure, Category="技能|持续施法", DisplayName="获取按住技能充能进度")
	float GetHeldChargeProgress() const { return HeldChargeProgress; }

	/** 获取当前按住会话已完成的释放次数，持续技能仅统计实际启动。 */
	UFUNCTION(BlueprintPure, Category="技能|持续施法", DisplayName="获取按住技能释放次数")
	int32 GetHeldReleaseCount() const { return HeldReleaseCount; }

	/** 获取当前角色动画的会话编号，切换技能不会改变它。 */
	UFUNCTION(BlueprintPure, Category="技能|持续施法", DisplayName="获取按住施法动画编号")
	FGuid GetHeldAnimationCastId() const { return ActiveCastId; }

	/** 服务端和复制接收端的充能进度变化事件。 */
	UPROPERTY(BlueprintAssignable, Category="技能|持续施法", DisplayName="按住技能充能进度变化")
	FOnLxHeldSkillChargeChanged OnHeldSkillChargeChanged;

	/** 构建技能释放上下文。没有传入释放者时默认使用组件拥有者。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="构建技能释放上下文")
	FLxSkillCastContext MakeSkillCastContext(UObject* SourceObject = nullptr, AActor* TargetActor = nullptr,
		FVector AimLocation = FVector::ZeroVector, bool bHasAimLocation = false,
		FVector AimDirection = FVector::ForwardVector, bool bHasAimDirection = false) const;

	/** 用指定上下文初始化技能。技能蓝图可在“初始化技能”事件中缓存或转换释放参数。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="初始化技能")
	bool InitializeSkillForCast(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 直接释放指定技能。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="直接释放技能")
	bool ReleaseSkillDirectly(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 开始蓄力指定技能。非蓄力技能会返回 false。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="开始技能蓄力")
	bool StartSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 结束当前蓄力技能。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="结束技能蓄力")
	bool EndSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 开始持续释放指定技能，并独占当前持续释放槽位。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="开始持续释放技能")
	bool StartSustainedRelease(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext);

	/** 正常停止当前持续释放技能。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="停止持续释放技能")
	bool StopSustainedRelease(ULxSkill* InSkill);

	/** 异常取消当前持续释放技能。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="取消持续释放技能")
	bool CancelSustainedRelease(ULxSkill* InSkill);

	/** 取消当前占用释放组件的技能流程，用于死亡、换装、打断等意外终止。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="取消当前技能释放")
	bool CancelCurrentSkillRelease();

	/** 由异步技能流程显式通知释放组件解除当前技能占用。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="完成当前技能释放")
	bool FinishCurrentSkillRelease(ULxSkill* InSkill);

	/** 处理一次技能释放输入。外部模块只需要传入技能对象、开始/结束/取消状态和释放上下文。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="处理技能释放输入")
	bool HandleSkillReleaseInput(ULxSkill* InSkill, ELxSkillReleaseInputState InInputState, const FLxSkillCastContext& InCastContext);

	/** 直接释放技能物品。玩家和 AI 都可以通过此接口使用技能物品。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="直接释放技能物品")
	bool ReleaseSkillItemDirectly(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext);

	/** 开始使用技能物品。蓄力技能会开始蓄力，非蓄力技能会立即释放。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="开始使用技能物品")
	bool StartUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext);

	/** 结束使用技能物品。蓄力技能会在这里结束蓄力并释放。 */
	UFUNCTION(BlueprintCallable, Category="技能|释放组件", DisplayName="结束使用技能物品")
	bool EndUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext);

	/** 获取当前正在蓄力的技能。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件", DisplayName="获取当前蓄力技能")
	ULxSkill* GetChargingSkill() const { return ChargingSkill; }

	/** 获取当前正在持续释放的技能。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件", DisplayName="获取当前持续释放技能")
	ULxSkill* GetSustainedSkill() const { return SustainedSkill; }

	/** 获取当前技能释放占用状态。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件|状态", DisplayName="获取技能释放状态")
	ELxSkillCastState GetSkillCastState() const { return SkillCastState; }

	/** 获取当前占用释放组件的技能。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件|状态", DisplayName="获取当前释放技能")
	ULxSkill* GetCurrentCastingSkill() const { return CurrentCastingSkill; }
	/** 返回当前按住释放的技能标签，供本机选择正确的瞄准界面。 */
	FGameplayTag GetHeldSkillId() const { return HeldSkillId; }

	/** 判断技能释放组件当前是否允许开始新的技能。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件|状态", DisplayName="技能释放组件是否空闲")
	bool IsSkillCastIdle() const { return SkillCastState == ELxSkillCastState::Idle; }

	/** 获取最近一次释放上下文。 */
	UFUNCTION(BlueprintPure, Category="技能|释放组件", DisplayName="获取当前释放上下文")
	FLxSkillCastContext GetCurrentCastContext() const { return CurrentCastContext; }

	/** 查询指定施放是否成功以及生效时间。 */
	bool GetSuccessfulReleaseTime(FGuid Id, double& Time) const
	{
		if (!Id.IsValid() || Id != LastSuccessfulCast) return false;
		Time = LastSuccessfulTime;
		return true;
	}

private:
	/** 已开启流程按技能运行对象记录，独立于 CurrentCastingSkill。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(DisplayName="后台开关技能", Category="技能|开关", AllowPrivateAccess="true"))
	TMap<TObjectPtr<ULxSkill>, TObjectPtr<ALxSkillFlowExecution>> ToggleFlows;
	/** 供客户端和界面查询的已开启技能标签。 */
	UPROPERTY(Transient, BlueprintReadOnly, Replicated, meta=(DisplayName="已开启技能标签", Category="技能|开关", AllowPrivateAccess="true"))
	FGameplayTagContainer ActiveToggleSkillIds;
	/** 后台流程因主动关闭、缺蓝或死亡结束时移除记录。 */
	void HandleToggleFlowStopped(ALxSkillFlowExecution* Flow);
	/** 按实际游戏时间分配本次输出预算并推进充能和维持费用。 */
	void UpdateHeldManaCast();
	/** 结算到当前时刻；正常松键时可将本轮已注入的魔力用于单次弱化释放。 */
	void AdvanceHeldManaCast(bool bReleaseOnKeyUp);
	/** 根据剩余充能时间安排下一次更新，低耗魔技能不被完整时间片限制。 */
	void ScheduleHeldManaCastUpdate();
	/** 开始一发技能的预备表现与独立魔力充能。 */
	void BeginHeldManaChargeCycle();
	/** 只清理当前选中技能的受控流程，不结束角色姿势。 */
	void ClearHeldControlledSkill();
	/** 更新并广播可复制的进度，表现层不会提前激活伤害判定。 */
	void SetHeldChargeProgress(float InProgress);
	/** 属性变化时结算旧输出预算并及时采用新的魔力输出率。 */
	void HandleHeldAttributesChanged(const struct FLxTypedAttributeSnapshot& InSnapshot);
	/** 客户端收到施法状态或进度后通知本地界面。 */
	UFUNCTION(Category="技能|持续施法|网络", DisplayName="同步按住施法进度")
	void OnRep_HeldCastProgress();

	/** 是否仍然按住攻击键，缺蓝不会清除此状态。 */
	UPROPERTY(ReplicatedUsing=OnRep_HeldCastProgress, Transient, BlueprintReadOnly, Category="技能|持续施法", DisplayName="正在按住施法", meta=(AllowPrivateAccess="true"))
	bool bHoldingSkillCast = false;
	/** 当前选中的技能物品标签，和动画初始身份分别保存。 */
	UPROPERTY(ReplicatedUsing=OnRep_HeldCastProgress, Transient, BlueprintReadOnly, Category="技能|持续施法", DisplayName="按住施法技能标签", meta=(AllowPrivateAccess="true"))
	FGameplayTag HeldSkillId;
	/** 当前本次充能进度，限制为零到一。 */
	UPROPERTY(ReplicatedUsing=OnRep_HeldCastProgress, Transient, BlueprintReadOnly, Category="技能|持续施法", DisplayName="按住技能充能进度", meta=(AllowPrivateAccess="true"))
	float HeldChargeProgress = 0.f;
	/** 动画是否已经到达供能姿势。 */
	bool bHeldPoseReady = false;
	/** 本次持续技能是否已经支付过启动费用。 */
	bool bHeldSustainedStartupPaid = false;
	/** 当前是否正在更新供能，防止扣魔回调重入。 */
	bool bUpdatingHeldMana = false;
	/** 最近一次输出预算结算的游戏时间，单位为秒。 */
	double LastHeldManaGameTime = 0.0;
	/** 上次属性更新后生效的输出率，用于按变更时刻分段结算。 */
	double CachedHeldOutputRate = 0.0;
	/** 不足零点零一魔力的输出预算余量。 */
	double HeldOutputRemainder = 0.0;
	/** 本发技能已经实际供给的魔力。 */
	double HeldChargedMana = 0.0;
	/** 已预付的下一个维持时间片的魔力。 */
	double HeldMaintenanceCredit = 0.0;
	/** 不足零点零一的维持费用余量，跨时间片累计后再实际收费。 */
	double HeldMaintenanceCostRemainder = 0.0;
	/** 大帧跳后效果实际运行而尚未支付的维持费用，恢复时先结清再预付新片。 */
	double HeldOverdueMaintenanceMana = 0.0;
	/** 当前持续效果已经预付到的游戏时间，单位为秒。 */
	double HeldMaintenanceEndTime = 0.0;
	/** 本次按住期间完成的发射或持续启动次数。 */
	int32 HeldReleaseCount = 0;
	/** 技能选择发生变化时递增，阻止属性广播回调把旧供能写入新技能。 */
	uint32 HeldSelectionRevision = 0;
	/** 无魔力消耗技能最近一次释放的游戏时间，避免零费用形成无穷循环。 */
	double LastHeldFreeReleaseTime = -1.0;
	/** 按精确完成时刻或项目固定时间片唤醒的供能计时器。 */
	FTimerHandle HeldManaTimer;
	/** 执行已经到达服务端的技能物品释放输入。 */
	void HandleSkillItemReleaseInputFromServer(FGameplayTag InSkillItemIDTag, ELxSkillReleaseInputState InInputState,
		AActor* InTargetActor, FVector_NetQuantize InAimLocation, bool bInHasAimLocation,
		FVector_NetQuantizeNormal InAimDirection, bool bInHasAimDirection, FGuid InRuneSkillId);

	/** 在本机播放技能动作动画。 */
	void PlaySkillActionAnimation(FGuid InCastId, FGameplayTag InSkillId, ELxCharacterMotionType InMotionType);

	/** 在本机停止技能动作动画。 */
	void StopSkillActionAnimation();

	/** 根据技能对象反查所属技能物品标签，避免通过网络传递不可复制的 UObject。 */
	FGameplayTag ResolveSkillItemIDTag(const ULxSkill* InSkill) const;

	/** 在权威端执行已经通过网络入口校验的技能输入。 */
	bool HandleSkillReleaseInputAuthority(ULxSkill* InSkill, ELxSkillReleaseInputState InInputState,
		const FLxSkillCastContext& InCastContext);

	/** 开始等待动画通知，由实际播放进度决定执行点和结束点。 */
	void BeginAnimationSkillRelease(ULxSkill* InSkill, ELxPendingSkillReleaseExecution InExecutionType);

	/** 收到技能释放通知时，执行一次对应技能蓝图事件。 */
	void ExecuteAnimationSkillRelease();

	/** 收到技能结束通知时解除一次性技能占用，允许下一次释放。 */
	void CompleteAnimationSkillRelease();

	/** 使当前通知身份失效，可选择同时取消技能内部释放占用。 */
	void ClearAnimationSkillRelease(bool bCancelSkillTiming);

	FLxSkillCastContext NormalizeCastContext(const FLxSkillCastContext& InCastContext, UObject* SourceObject = nullptr) const;
	/** 跟踪当前技能的目标。远端玩家从本地选中的技能提供瞄准配置。 */
	void BeginSustainedAimTracking(ULxSkill* AimSkill = nullptr);
	void EndSustainedAimTracking();

	/** 最多每零点一秒上报最新瞄准，持续重发可在不可靠网络丢包后收敛到最新方向。 */
	void FlushHeldAimUpdate();

	/** 验证拥有玩家提交的瞄准数据，并使用权威角色锚点更新预备与持续技能流程。 */
	void HandleHeldAimInputFromServer(FGameplayTag InSkillItemIDTag, AActor* InTargetActor,
		FVector InAimLocation, FVector InAimDirection);

	/** 用最新瞄准点更新唯一释放上下文及当前受控技能，不重启充能或动作动画。 */
	void ApplyHeldAimUpdate(AActor* InTargetActor, const FVector& InAimLocation, const FVector& InAimDirection);

	/** 由客户端瞄准事件更新的最新数据，只保存待上报的目标与方向，不接受其释放起点。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="技能|持续施法|瞄准", DisplayName="待上报的按住施法瞄准")
	FLxSkillCastContext PendingHeldAimContext;

	/** 客户端是否已经取得可供按住施法上报的瞄准数据。 */
	bool bHasPendingHeldAim = false;

	/** 客户端限频发送瞄准数据的游戏时间计时器。 */
	FTimerHandle HeldAimUpdateTimer;

	/** 服务端最近一次接收瞄准更新的游戏时间，单位为秒，用于拒绝超频请求。 */
	double LastReceivedHeldAimTime = -1.0;

	/** 清理当前技能、技能物品和占用状态。 */
	void ResetSkillCastState();

	/** 更新技能占用状态，并同步通知统一角色行为控制组件。 */
	void SetSkillCastState(ELxSkillCastState InNewState);

	/** 接收持续计算出的玩家技能起点和方向，并更新当前持久技能单元。 */
	UFUNCTION()
	void HandleAimResultChanged(const FLxPlayerAimResult& AimResult);

	/** 接收技能命中词条事件，并转交给角色效果处理组件。 */
	UFUNCTION()
	void HandleSkillHitEntriesReady(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& SkillEntryPackages, const TArray<AActor*>& HitTargets);

	/** 将持续技能命中词条按可替换来源传递给效果处理组件。 */
	UFUNCTION()
	void HandlePersistentSkillHitEntriesReady(ULxSkill* SourceSkill, ALxSkillUnitActor* SourceSkillUnit,
		const TArray<FLxSkillEntryPackage>& SkillEntryPackages, const TArray<AActor*>& HitTargets);

	/** 将持续技能效果解除目标传递给效果处理组件。 */
	UFUNCTION()
	void HandleSkillEffectsRemoved(ULxSkill* SourceSkill, ALxSkillUnitActor* SourceSkillUnit,
		const TArray<AActor*>& EffectTargets);

	/** 当前技能释放组件的互斥占用状态。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="技能|释放组件|状态", DisplayName="技能释放状态", meta=(AllowPrivateAccess="true"))
	ELxSkillCastState SkillCastState = ELxSkillCastState::Idle;

	/** 当前占用技能释放组件的技能。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="技能|释放组件|状态", DisplayName="当前释放技能", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxSkill> CurrentCastingSkill = nullptr;

	/** 当前正在蓄力的技能。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxSkill> ChargingSkill = nullptr;

	/** 当前正在蓄力的技能物品。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxSkillItem> ChargingSkillItem = nullptr;

	/** 当前正在持续释放的技能。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxSkill> SustainedSkill = nullptr;

	/** 当前正在持续释放的技能物品。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxSkillItem> SustainedSkillItem = nullptr;

	/** 当前提供持续技能起点和方向变化的玩家瞄准组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerAimModule> SustainedAimComponent = nullptr;

	/** 最近一次释放上下文。 */
	UPROPERTY(Transient)
	FLxSkillCastContext CurrentCastContext;

	/** 当前等待动画执行的技能事件类型。 */
	ELxPendingSkillReleaseExecution PendingSkillReleaseExecution = ELxPendingSkillReleaseExecution::None;

	/** 当前权威端释放编号，取消或完成时立即失效。 */
	FGuid ActiveCastId;
	/** 最近一次确实产生技能效果的施放编号和时间，供演出冷却使用。 */
	FGuid LastSuccessfulCast;
	/** 权威端实际释放技能的世界时间。 */
	double LastSuccessfulTime = 0.00;

	/** 本次技能物品标签，与编号共同验证通知来源。 */
	FGameplayTag ActiveSkillId;
	/** 本次释放是否已经执行，阻止重叠、循环和混合空间的重复通知。 */
	bool bReleaseExecuted = false;
	/** 只由战斗组件调用，消费经过数据中转的动画通知。 */
	void HandleAnimationEvent(const FLxCharacterAnimationEvent& Event);

	/** 允许统一战斗组件调用模块的网络入口与本机动画处理。 */
	friend class ULxCharacterCombatComponent;
};
