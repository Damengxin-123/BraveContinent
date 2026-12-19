#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAITypes.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIBehaviorTreeAsset.h"
#include "LxARPG/LxSource/Model/AI/LxAIControlAnalysis.h"
#include "LxAIController.generated.h"

class ALxAICharacter;
class ALxBaseCharacter;
class UAIPerceptionComponent;
class UAISenseConfig_Damage;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class ULxAIBehaviorTreeExecutor;
class ULxInstantCombatRuntime;
class ULxCombatInteractionTree;
class ULxCharacterDataTransactionComponent;
class ALxSkillUnitActor;
class ALxAreaSkillUnitActor;
class ALxRaySkillUnitActor;
class ALxContinuousRaySkillUnitActor;
struct FLxSkillDetectionResult;
struct FLxSkillUnitResult;
enum class ELxCombatReaction : uint8;
struct FAIStimulus;

/** 当前 AI 独立维护的单个感知目标记录。 */
struct FLxAITargetMemoryRecord
{
	TWeakObjectPtr<ALxBaseCharacter> TargetCharacter;
	FVector SightLocation = FVector::ZeroVector;
	FVector HearingLocation = FVector::ZeroVector;
	FVector OtherLocation = FVector::ZeroVector;
	double SightTime = 0.0;
	double HearingTime = 0.0;
	double OtherTime = 0.0;
	bool bHasSight = false;
	bool bHasHearing = false;
	bool bHasOther = false;
};

/** 四入口分析决策变化时广播。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxAIAnalysisDecisionChanged, FLxAIAnalysisDecision);
/** 当前运行叶行为变化时广播。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxAIBehaviorActionChanged, ELxAIBehaviorAction);

/** 使用 AI 行为树资产完成感知、分析和叶行为执行的控制器。 */
UCLASS(Blueprintable, DisplayName="AI自动控制器")
class LXARPG_API ALxAIController : public AAIController
{
	GENERATED_BODY()
public:
	/** 创建并配置 AI 感知组件。 */
	ALxAIController();
	/** 战斗、受击、返程及伙伴行为不可被距离调度暂停。 */
	bool NeedsFastDecision() const;
	/** 返回菜单时终止当前行为和移动，保留角色实例及已恢复的单位数据。 */
	void SuspendForMainMenu();
	/** 在场景管理器要求时暂停空闲 AI，重新开放时恢复原控制配置。 */
	void SetSceneBehaviorPaused(bool bPaused);
	/** 独立记录玩家距离休眠，不覆盖区域管理器的暂停要求。 */
	void SetNpcDistancePaused(bool bPaused);
	/** 查询场景管理器是否已暂停此 AI。 */
	bool IsSceneBehaviorPaused() const { return bSceneBehaviorPaused; }
	/** 驾驶时临时停止决策并交出动作控制，独立于场景休眠。 */
	void SetDriveBehaviorPaused(bool bPaused);
	/** 驾驶期间由座位决定转向，场景休眠不取得转向权。 */
	bool IsDriveBehaviorPaused() const { return DrivePauseStart.IsSet(); }
	/** 驾驶暂停所有行为；场景休眠只作用于未入队角色。 */
	bool IsBehaviorPaused() const { return ((bSceneBehaviorPaused || bNpcDistancePaused) && !bCompanionBehavior) || DrivePauseStart.IsSet(); }
	/** 停止旧行为并按角色的当前配置建立运行实例。 */
	void ReloadCharacterBehavior();
	/** 查询是否需要将蓝图回调内的切树延迟到当前指令结束更新。 */
	bool IsUpdatingCharacterBehavior() const { return bUpdatingCharacterBehavior; }
	/** 排队处理已经通过交互范围和节点校验的玩家交互。 */
	void NotifyNpcInteraction(AActor* Player);
	/** 获取当前 AI 私有感知记忆数量。 */
	UFUNCTION(BlueprintPure, Category="AI|感知", DisplayName="获取AI目标记忆数量")
	int32 GetTargetMemoryCount() const { return TargetMemory.Num(); }
	/** 将单向感知结果写入当前 AI。 */
	UFUNCTION(BlueprintCallable, Category="AI|感知", DisplayName="报告AI感知目标")
	void ReportPerceivedTarget(AActor* InTargetActor, ELxAIPerceptionSource InPerceptionSource, bool bInMarkAsHostile = false);
	/** 有效承伤后立即触发一次受击分析。 */
	UFUNCTION(BlueprintCallable, Category="AI|分析", DisplayName="通知AI受到攻击")
	void NotifyReceivedAttack();
	/** 确认被范围单元击中时，保存可在效果销毁后执行的撤离位置。 */
	void NotifyAreaDamage(const ALxAreaSkillUnitActor& Area);
	/** 主动结束当前一次性受击响应。 */
	UFUNCTION(BlueprintCallable, Category="AI|分析", DisplayName="完成AI受击响应")
	void CompleteAttackedResponse();
	/** 获取当前分析决策。 */
	UFUNCTION(BlueprintPure, Category="AI|分析", DisplayName="获取AI分析决策")
	FLxAIAnalysisDecision GetCurrentAnalysisDecision() const;
	/** 获取当前角色的分析会话，供蓝图订阅仇恨目标动作。 */
	UFUNCTION(BlueprintPure, Category="AI|分析", meta=(DisplayName="获取AI分析会话"))
	ULxAIControlAnalysis* GetAnalysisSession() const { return AnalysisSession; }
	/** 获取当前角色独占执行的即时战斗实例。 */
	UFUNCTION(BlueprintPure, Category="AI|事件行为树", meta=(DisplayName="获取事件行为树运行实例"))
	ULxInstantCombatRuntime* GetInstantCombatRuntime() const { return InstantCombat; }
	/** 获取当前叶行为；节点标识无效时表示当前没有叶行为。 */
	UFUNCTION(BlueprintPure, Category="AI|行为树", DisplayName="获取当前行为树行为")
	ELxAIBehaviorAction GetCurrentBehaviorAction() const;
	/** 获取当前叶节点标识。 */
	UFUNCTION(BlueprintPure, Category="AI|行为树", DisplayName="获取当前行为树节点标识")
	FGuid GetCurrentBehaviorActionNodeId() const;

	/** AI分析决策变化，仅供 C++ 监听。 */
	FOnLxAIAnalysisDecisionChanged OnAIAnalysisDecisionChanged;
	/** AI行为树行为变化，仅供 C++ 监听。 */
	FOnLxAIBehaviorActionChanged OnAIBehaviorActionChanged;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 取得角色自己的归位点，供追击边界和返程共用。 */
	FVector GetPerformanceHome(const ALxAICharacter& Self) const;
	/** 推进归位导航与抵达后的符文回复。 */
	void AdvanceHomeRecovery(ALxAICharacter& Self, const class ULxPerformanceTree& Configuration, const FVector& Home);
	/** 无标记点及刷怪点时采用接管角色的位置。 */
	FVector PlacedHome = FVector::ZeroVector;
	/** 已脱战，满血归位前忽略新的目标。 */
	bool bReturningHome = false;
	/** 允许再次请求导航或施放回复技能的世界时间。 */
	double NextHomeRequest = 0.00;
	/** 供本次控制会话重复使用的符文技能物品。 */
	UPROPERTY(Transient)
	TObjectPtr<class ULxSkillItem> RecoveryItem;
	/** 释放当前行为、计时器和角色动作绑定。 */
	void ResetCharacterBehavior();
	/** 推进 NPC 树并派发初始化、交互和死亡事件。 */
	void AdvanceNpcBehavior(ALxAICharacter& Npc);
	/** 按队长关系和有效命令推进唯一的伙伴行为树。 */
	void AdvanceCompanionBehavior(ALxAICharacter& Self);
	/** 伙伴模式不使用普通仇恨、巡逻或战斗打断。 */
	bool bCompanionBehavior = false;
	/** 离队过远时先回到队长附近再参与协战。 */
	bool bReturningToLeader = false;
	/** 自动协战目标的下一次查找时间（秒）。 */
	double NextAssistSearch = 0.00;
	/** 防止行为节点的同步回调释放仍在运行的执行器。 */
	bool bUpdatingCharacterBehavior = false;
	/** 等待当前行为允许打断的有效交互者。 */
	TWeakObjectPtr<AActor> PendingNpcInteractor;
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* InActor, FAIStimulus InStimulus);
	void RunAnalysisDecision();
	/** 将目标、资源和追击变化转换为即时战斗输入。 */
	void AdvanceInstantCombat(ALxAICharacter& Self, AActor* NearestEnemy, const FVector& Location);
	/** 将控制系统已取得的攻击、用药和技能效果事实发给即时决策。 */
	void DeliverInstantStimuli();
	/** 暂停即时战斗实例并释放指令。 */
	void SuspendInstantCombat();
	/** 选择该角色当前使用的感知参数。 */
	const FLxAIPerceptionConfig* GetPerceptionSettings(float& DamageSeconds) const;

	/** 根据目标记忆、阵营与自动控制状态同步动作订阅。 */
	void SyncHostileMotion(const TWeakObjectPtr<AActor>& Key, ALxBaseCharacter* Target);
	/** 将动作通知合并到下一次可安全处理的更新。 */
	void QueueCombatReaction();
	/** 处理动作信号触发的反应更新。 */
	void UpdateCombatReactionFromSignal();
	/** 更新战斗反应，返回是否暂时占用角色行动。 */
	bool UpdateCombatReaction();
	/** 接收 AI 视觉的技能效果出现和丢失事件。 */
	void HandleSkillEffectSight(ALxSkillUnitActor& Effect, const FAIStimulus& Stimulus);
	/** 对已经看见的范围效果，复用其目标进入事件更新撤离反应。 */
	void HandleObservedAreaEnter(ALxSkillUnitActor* Effect, const FLxSkillDetectionResult& Result);
	/** 范围效果失效或离开视野时解除监听。 */
	void ForgetObservedArea(ALxAreaSkillUnitActor* Area);
	/** 范围效果结束、取消时解除监听。 */
	void HandleObservedAreaFinished(ALxSkillUnitActor* Effect, const FLxSkillUnitResult& Result);
	/** 同步决策中的交战状态与持械，并在脱战时取消原移动。 */
	void UpdateCombatEngagement(bool bEngaged);
	/** 记录已看见的持续射线并订阅原有检测结果。 */
	void ObserveContinuousRay(ALxContinuousRaySkillUnitActor& Ray, const ALxAICharacter& Self,
		const FVector& StimulusLocation);
	/** 根据持续射线本来就要计算的命中列表，识别从未覆盖到覆盖的变化。 */
	void HandleContinuousRayDetection(ALxRaySkillUnitActor* Ray, const FLxSkillDetectionResult& Result);
	/** 持续射线结束或取消时解除订阅。 */
	void HandleContinuousRayFinished(ALxSkillUnitActor* Effect, const FLxSkillUnitResult& Result);
	/** 失去视线或离场时解除对指定射线的订阅。 */
	void ForgetContinuousRay(ALxRaySkillUnitActor* Ray);
	/** 将已经确认危险的视觉效果交给下一次战斗反应处理。 */
	void QueueVisualSkillReaction(const ALxAICharacter& Self, ALxSkillUnitActor& Effect,
		const FVector& StimulusLocation, const FVector& Escape);
	/** 消费本次视觉刺激，尝试配置的防御动作。 */
	bool TryVisualSkillReaction(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
		const ULxCombatInteractionTree& Tree, double Now);
	/** 结束离开范围效果时短暂接管的导航。 */
	void FinishAreaRetreat();
	/** 复用导航和闪避发起一次范围撤离，不依赖范围单元继续存活。 */
	bool StartAreaRetreat(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
		const FVector& Destination, double Now);
	/** 本角色动作释放占用后，重新处理尚有效的待响应危险。 */
	void HandleOwnActionChanged(const FLxCharacterMotionSignal& Signal);
	/** 从仇恨记忆读取消耗品动作，并接近至普攻距离。 */
	bool UpdateConsumableReaction(ALxAICharacter& Self, ULxCharacterDataTransactionComponent& Equipment,
		const ULxCombatInteractionTree& Tree, double Now);
	/** 清除本次趁机进攻的移动、朝向占用与动作编号。 */
	void FinishConsumableReaction();
	/** 停止本控制器发起的举盾并清空动作订阅。 */
	void ClearCombatReaction(bool bClearObservations = true);
	void ResetPerceptionForPawnChange();
	void StorePerceivedTarget(AActor* InTargetActor, ELxAIPerceptionSource InSource, const FVector& InLocation, bool bMarkAsHostile);
	void ApplyPerceptionConfiguration();
	void RefreshActivePerceptionMemory();
	void PruneTargetMemory();
	ELxAITargetRelation ResolveTargetRelation(const ALxBaseCharacter* InTargetCharacter) const;
	ALxAICharacter* GetAICharacter() const;
	FVector GetLatestRememberedLocation(const FLxAITargetMemoryRecord& InRecord) const;
	/** 将执行器的叶行为变化转发给蓝图监听者。 */
	void HandleLeafChanged(ELxAIBehaviorAction InAction);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|感知", DisplayName="AI感知组件", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UAIPerceptionComponent> AIPerceptionComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|感知", DisplayName="视觉感知配置", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UAISenseConfig_Sight> SightConfig;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|感知", DisplayName="听觉感知配置", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|感知", DisplayName="伤害感知配置", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;
	TMap<TWeakObjectPtr<AActor>, FLxAITargetMemoryRecord> TargetMemory;
	TSet<TWeakObjectPtr<AActor>> DynamicHostileTargets;
	friend class ALxAISpawnPointActor;
	friend class ALxAICharacter;
	/** 自动决策开启意图，与驾驶、场景休眠分开记录。 */
	bool bDecisionEnabled = false;
	/** 有归属的怪物由刷怪点统一调度。 */
	TWeakObjectPtr<class ALxAISpawnPointActor> DecisionPoint;
	/** 从普通角色批次进入适当的决策队列。 */
	void ScheduleIndependentDecision();
	/** 被攻击或感知到敌人后，本轮不得等待低频队列。 */
	bool bDecisionWakeRequested = false;
	/** 已经入队的普通决策，避免积压与切树后执行。 */
	uint64 PendingDecision = 0;
	/** 处理暂停、接管及伙伴转换引起的调度归属变更。 */
	void RefreshDecisionSchedule();
	/** 重置行为或完成死亡节点时取消所有已排期决策。 */
	void StopDecisionSchedule();
	/** 由营地或独立调度入口决定是否立即执行。 */
	void DispatchDecision(bool bUrgent);
	/** 消费一项排队决策，重新检查控制权。 */
	void ExecuteQueuedDecision();
	/** 受到攻击或感知敌人时立即恢复小队的正常周期。 */
	void WakeDecisions();
	/** 延迟到下一次计时器处理的动作信号。 */
	FTimerHandle CombatReactionTimer;
	/** 正在响应的仇恨目标和对应的动作编号。 */
	TWeakObjectPtr<AActor> ReactionTarget;
	/** 用于确认正在格挡的攻击尚未结束。 */
	FGuid ReactionCast;
	/** 来自视觉发现的格挡保持到投射物离开视线、销毁或举盾超时。 */
	TWeakObjectPtr<ALxSkillUnitActor> BlockingProjectile;
	/** 已经分析过的视觉效果，避免对同一个单元反复计算。 */
	TSet<TWeakObjectPtr<ALxSkillUnitActor>> SeenSkillEffects;
	/** 正在等待本次 AI 更新消费的危险效果。 */
	TWeakObjectPtr<ALxSkillUnitActor> PendingVisualSkill;
	/** 视觉刺激给出的世界位置。 */
	FVector PendingVisualLocation = FVector::ZeroVector;
	/** 一条在视野内的持续射线及其上次覆盖状态。 */
	struct FObservedContinuousRay
	{
		/** 技能自身的周期检测结果订阅。 */
		FDelegateHandle Detection;
		/** 技能结束或取消事件订阅。 */
		FDelegateHandle Finished;
		/** 上次检测是否覆盖当前角色。 */
		bool bCovered = false;
	};
	/** 只保存当前角色已发现的持续射线。 */
	TMap<TWeakObjectPtr<ALxRaySkillUnitActor>, FObservedContinuousRay> ObservedContinuousRays;
	/** 已算出的侧闪方向或范围外的目标位置。 */
	FVector PendingVisualEscape = FVector::ZeroVector;
	/** 离开范围效果的导航截止时间，零表示未接管。 */
	double AreaRetreatUntil = 0.0;
	/** 最近一次确认范围受击的撤离目的地。 */
	FVector DamageRetreatDestination = FVector::ZeroVector;
	/** 待处理的范围受击反应截止时间。 */
	double DamageRetreatExpiresAt = 0.0;
	/** 短时保留视觉刺激，动作占用时到期放弃。 */
	double PendingVisualExpiresAt = 0.0;
	/** 当前接管行动的反应。 */
	ELxCombatReaction ActiveReaction{};
	/** 按世界时间计算的最长举盾截止时间。 */
	double BlockUntil = 0.0;
	/** 这次趁机进攻所选的仇恨目标。 */
	TWeakObjectPtr<AActor> ConsumableTarget;
	/** 已经开始的普攻编号，用来判断何时恢复常规行为。 */
	FGuid ConsumableAttackCast;
	/** 当前接近最晚可以持续到的世界时间。 */
	double ConsumableApproachUntil = 0.0;
	/** 接近和攻击期间由本反应持有一个独立的朝向引用。 */
	bool bHasConsumableFacingRequest = false;
	/** 这次接近是否已经提交过导航请求。 */
	bool bIssuedConsumableMove = false;
	UPROPERTY(Transient)
	TObjectPtr<ULxAIControlAnalysis> AnalysisSession;
	UPROPERTY(Transient)
	TObjectPtr<ULxAIBehaviorTreeExecutor> BehaviorTreeExecutor;
	/** 角色选择即时战斗资产时拥有的独占执行实例。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxInstantCombatRuntime> InstantCombat;
	/** 上次发给即时战斗的敌人标识。 */
	TWeakObjectPtr<AActor> InstantEnemy;
	/** 本次受击的感知来源。 */
	TWeakObjectPtr<AActor> InstantAttacker;
	/** 瞬发范围消失前计算的撤离目的地。 */
	TOptional<FVector> InstantAreaEscape;
	/** 正在等待处理的受击事实。 */
	bool bInstantAttacked = false;
	/** 当前是否已上报低生命。 */
	bool bInstantLowHealth = false;
	/** 当前是否已上报低魔力。 */
	bool bInstantLowMana = false;
	/** 休眠后需重新发初始化。 */
	bool bInstantSuspended = false;
	double LastAnalysisTime = 0.0;
	/** 当前决策是否要求持续持械。 */
	bool bCombatEngaged = false;
	/** 战斗反应暂时接管时保留待执行的常规分支切换。 */
	bool bRestartExecutionAfterReaction = false;
	/** 追击超距后暂不重新追逐的目标，离开记忆或再次造成伤害时解除。 */
	TWeakObjectPtr<AActor> DisengagedEnemy;
	/** 正在视野内、可通过已有重叠事件更新的危险区域。 */
	TSet<TWeakObjectPtr<ALxAreaSkillUnitActor>> ObservedAreas;
	/** 按区域及距离两项合并结果切换决策、感知和移动。 */
	void ApplyScenePause(bool bPaused);
	/** 由全局 NPC 管理器控制的玩家距离休眠。 */
	bool bNpcDistancePaused = false;
	/** 场景遮挡引起的暂时休眠状态。 */
	bool bSceneBehaviorPaused = false;
	/** 驾驶暂停开始的世界时间（秒），用于保留等待和巡逻进度。 */
	TOptional<double> DrivePauseStart;
};
