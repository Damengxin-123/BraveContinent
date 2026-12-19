#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Skill/DataType/SkillUnit/LxSkillUnitResult.h"
#include "LxSkillFlowExecution.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxEquipment;

class ULxSkillFeedbackSubsystem;
class ULxSkill;
struct FLxSkillCastContext;
class ULxSkillUnitGroup;
class ALxSkillFlowExecution;
/** 开关流程停止时解除技能释放模块中的后台记录。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxToggleFlowStopped, ALxSkillFlowExecution*);

/** 一次事件传递的独立结果，排队期间保持目标引用。 */
USTRUCT(meta=(DisplayName="技能流程待执行节点"))
struct FLxSkillFlowTask
{
	GENERATED_BODY()
	/** 需要执行的节点。 */
	UPROPERTY(VisibleAnywhere, meta=(DisplayName="节点标识", Category="流程"))
	FGuid NodeId;
	/** 当前这次事件产生的结果。 */
	UPROPERTY(VisibleAnywhere, meta=(DisplayName="前置结果", Category="流程"))
	FLxSkillUnitResult Result;
	/** 标记来自充能预备入口的任务，避免启动持续效果后重新生成预备维持单元。 */
	UPROPERTY(VisibleAnywhere, meta=(DisplayName="充能预备任务", Category="流程"))
	bool bManaChargePreparation = false;
};

/** 世界持有的单次流程实例，角色结束释放后仍保留自主单元的后续流程。 */
UCLASS(NotBlueprintable, Transient, meta=(DisplayName="技能流程执行实例"))
class LXARPG_API ALxSkillFlowExecution : public AActor
{
	GENERATED_BODY()
public:
	/** 启用事件队列处理，不复制控制实例到客户端。 */
	ALxSkillFlowExecution();
	/** 从技能创建独立上下文和配置快照。 */
	bool Initialize(ULxSkill* Source);
	/** 查询该次施法是否使用事务战斗路径，供武器窗口核对。 */
	bool UsesCombatTransaction() const { return bTransactionCast; }
	/** 开启独立后台流程；不占用普通技能释放状态。 */
	bool StartToggle();
	/** 结算已运行时间并执行关闭分支，重复停止无副作用。 */
	void StopToggle(bool bSettleMana = true);
	/** 查询开关是否仍然开启。 */
	bool IsToggleActive() const { return bToggleActive; }
	/** 开关停止事件。 */
	FOnLxToggleFlowStopped OnToggleStopped;
	/** 接收角色事件，只对维持单元转发停止或取消通知。 */
	void SendEvent(ELxSkillFlowEvent Event, float Power = 1.0f);
	/** 更新维持单元的瞄准，自主单元保持自身运动。 */
	void UpdateAim(const FTransform& Transform);
	/** 保存实际释放时选中的目标和瞄准点，后续阶段继续使用同一次施法的目标。 */
	void CaptureReleaseTarget(const FLxSkillCastContext& Context);
	/** 将实际注入进度只传递给充能预备分支中的维持单元美术。 */
	void UpdateManaChargeProgress(float Progress);
	/** 处理排队节点，并在所有单元结束后清理实例。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 世界结束时解绑事件，不主动销毁自主单元。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 返回本次仍在运行的单元组，供调试与自动化验证。 */
	TArray<ULxSkillUnitGroup*> GetActiveGroups() const;
	/** 消费一次经过武器扫掠去重的接触，结算本节点并分发命中分支。 */
	void HandleWeaponHit(const FLxSkillUnitResult& Result, float WeaponDamage);
	/** 接收窗口结束或撤销，撤销时丢弃该窗口的结束分支。 */
	void FinishWeaponWindow(bool bCompleted, FVector EndLocation);
	/** 接收实际应用到生命或护盾的暴击，关联原始施法。 */
	void ReportCritical(AActor* Target);
private:
	/** 来源在流程创建时固定，角色同时拥有两套组件时不混用。 */
	bool bTransactionCast = false;
	/** 只在事务施法时读取新角色数据。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> CombatTransaction;
	/** 依据本次施法的来源检查存活状态和持续魔力。 */
	bool CanMaintainToggle() const;
	/** 本次释放开始时装备的主手物品。 */
	TWeakObjectPtr<ULxEquipment> SourceWeapon;
	/** 当前执行中的武器节点，在窗口关闭前保持流程存活。 */
	FGuid WeaponNodeId;
	/** 每次碎岩重击只允许雷鸣战锤触发一条连锁。 */
	bool bHammerChainTriggered = false;
	/** 应用节点命中词条并把真实接触结果送给后续节点。 */
	void DispatchNodeHit(const ULxSkillFlowNode& Node, const FLxSkillUnitResult& Result, bool bPreparation);
	/** 接收本次施法结果的世界子系统，关卡卸载后自动失效。 */
	TWeakObjectPtr<ULxSkillFeedbackSubsystem> FeedbackSystem;
	/** 独立于技能物品和角色动画的施法身份。 */
	FGuid FeedbackId;
	/** 已经激活了能够产生攻击命中的正式单元。 */
	bool bAttemptedHit = false;
	/** 施法被取消时抑制打空奖励。 */
	bool bFeedbackCancelled = false;
	/** 处理有上限的待执行队列，允许关闭操作在返回前完成。 */
	void ProcessPendingTasks();
	/** 按游戏时间结算后台魔力，保留不足百分位的余量。 */
	void SettleToggleMana();
	/** 在异常销毁或停止时解除本流程的飞行来源。 */
	void ReleaseOwnedFlight();
	/** 本流程是否仍维持开关效果。 */
	bool bToggleActive = false;
	/** 当前是否正在扣魔，避免属性通知造成重入。 */
	bool bSettlingToggleMana = false;
	/** 开关流程启动时复制的每秒消耗。 */
	float ToggleManaPerSecond = 0.00f;
	/** 上次扣魔结算的游戏时间，单位秒。 */
	double LastToggleManaTime = 0.00;
	/** 不足零点零一魔力的累计余量。 */
	double ToggleManaRemainder = 0.00;
	/** 是否曾成功取得飞行控制权。 */
	bool bOwnsFlight = false;
	/** 查找本次释放复制的节点配置。 */
	const ULxSkillFlowNode* FindNode(const FGuid& Id) const;
	/** 将后续节点与当前结果加入队列，避免同步命中造成递归执行。 */
	void Enqueue(const TArray<FGuid>& Links, const FLxSkillUnitResult& Result, bool bManaChargePreparation = false);
	/** 停止本次充能的维持表现，同时保留已经创建的自主流程和持续释放控制。 */
	void CompleteManaChargePreparation();
	/** 更新一个预备组的无碰撞美术参数，保留单元判定范围。 */
	void UpdateGroupManaChargeVisuals(ULxSkillUnitGroup* Group);
	/** 创建并激活一个节点对应的技能单元组。 */
	void Execute(const FLxSkillFlowTask& Task);
	/** 接收一次命中结果，应用词条并启动对应后续流程。 */
	UFUNCTION(Category="技能|流程", meta=(DisplayName="接收流程单元命中"))
	void OnHit(ULxSkillUnitGroup* Group, const FLxSkillUnitResult& Result);
	/** 单元自行完成后继续结束分支并解除引用。 */
	void OnFinished(ULxSkillUnitGroup* Group, const FLxSkillUnitResult& Result);
	/** 仅用于复用现有单元创建与词条投递逻辑，永不接收下一次释放上下文。 */
	UPROPERTY(Transient, VisibleAnywhere, meta=(DisplayName="本次技能上下文", Category="运行"))
	TObjectPtr<ULxSkill> Worker;
	/** 静态配置的本次快照。 */
	UPROPERTY(Transient, VisibleAnywhere, meta=(DisplayName="节点快照", Category="运行"))
	TArray<TObjectPtr<ULxSkillFlowNode>> Nodes;
	/** 本次施放中已触发首次有效命中出口的阶段。 */
	TSet<FGuid> TriggeredFirstHitNodes;
	/** 活跃组到其配置节点的对应关系。 */
	UPROPERTY(Transient, VisibleAnywhere, meta=(DisplayName="活跃单元组", Category="运行"))
	TMap<TObjectPtr<ULxSkillUnitGroup>, FGuid> Groups;
	/** 来自充能预备分支的组，用于进度反馈与充满后的精确清理。 */
	UPROPERTY(Transient, VisibleAnywhere, meta=(DisplayName="充能预备单元组", Category="运行"))
	TSet<TObjectPtr<ULxSkillUnitGroup>> ManaChargePreparationGroups;
	/** 待执行的事件任务。 */
	UPROPERTY(Transient, VisibleAnywhere, meta=(DisplayName="待执行节点", Category="运行"))
	TArray<FLxSkillFlowTask> Pending;
	/** 是否仍接受本次释放的维持通知。 */
	bool bControlOpen = true;
	/** 限时飞行的结束时刻（世界秒）。 */
	double RuneFlightEnd = 0.00;
	/** 是否仍允许预备分支创建维持单元。 */
	bool bManaChargePreparationActive = false;
	/** 缓存实际充能比例，使排队创建的美术也从正确进度开始。 */
	float ManaChargeProgress = 0.00f;
	/** 世界退出后不再执行后续分支。 */
	bool bShuttingDown = false;
};
