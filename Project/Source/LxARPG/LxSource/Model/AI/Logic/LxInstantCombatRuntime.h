#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "../DataType/LxInstantCombatTree.h"
#include "LxInstantCombatRuntime.generated.h"

class ALxAICharacter;
class ULxItemSlotData;
class FLxNpcPathRequest;

/** 本轮决策收到的感知事实，距离判断使用事件位置或最后已知位置。 */
struct FLxInstantStimulus
{
	/** 事件关联目标，可能在指令结束前失效。 */
	TWeakObjectPtr<AActor> Target;
	/** 感知目标位置，采用世界坐标。 */
	FVector Location = FVector::ZeroVector;
	/** 对应威胁的逃离方向或撤离点。 */
	FVector Escape = FVector::ZeroVector;
	/** 与技能效果关联的敌人最后感知位置，供侧跳保持面向。 */
	TOptional<FVector> FacingLocation;
	/** 逃离信息是否是世界目的地。 */
	bool bEscapeIsPoint = false;
};

/** 当前指令的生命周期。 */
enum class ELxInstantInstructionResult : uint8 { Running, Completed, Failed, Cancelled };

/** 独立持有状态、循环和当前指令的角色运行实例。 */
UCLASS(BlueprintType, meta=(DisplayName="事件行为树运行实例"))
class LXARPG_API ULxInstantCombatRuntime : public UObject
{
	GENERATED_BODY()
public:
	/** 建立角色实例并运行初始化入口。 */
	void Initialize(ALxAICharacter& InSelf, const ULxEventBehaviorTree& InTree);
	/** 停止运行并释放行为对移动、朝向和动作的占用。 */
	void Reset();
	/** 暂停期间释放指令持有的朝向，取消无法暂停的战斗动作。 */
	void PauseForDriving();
	/** 恢复指令计时，不改变技能本身的冷却时间。 */
	void ResumeAfterDriving(double Seconds);
	/** 更新持续存在的最近仇恨目标。 */
	void SetEnemy(AActor* Target, const FVector& Location);
	/** 按事件入口执行状态与行为决策。 */
	void Dispatch(ELxInstantEvent Event, const FLxInstantStimulus& Stimulus = {});
	/** 推进唯一一条当前指令及其流程。 */
	void Advance();
	/** 新伙伴指令优先替换旧循环，完成结果由控制器在指令栈退出后提交。 */
	TOptional<bool> AdvanceCompanionTask(ELxInstantEvent Event, uint32 OrderId, AActor* Target);
	/** 读取当前持久状态。 */
	UFUNCTION(BlueprintPure, Category="AI|事件行为树", meta=(DisplayName="获取当前行为树状态"))
	ELxInstantState GetState() const { return State; }
	/** 读取执行区的当前节点标识。 */
	UFUNCTION(BlueprintPure, Category="AI|即时战斗", meta=(DisplayName="获取当前指令节点"))
	FName GetInstructionNode() const { return InstructionNode; }
	/** 读取当前指令运行编号，空值代表无指令。 */
	UFUNCTION(BlueprintPure, Category="AI|即时战斗", meta=(DisplayName="获取当前指令编号"))
	FGuid GetInstructionId() const { return InstructionId; }
	/** 查询一次性打断流程是否已接管。 */
	UFUNCTION(BlueprintPure, Category="AI|即时战斗", meta=(DisplayName="正在执行打断流程"))
	bool IsInterrupting() const { return bInterrupting; }
	/** 读取当前状态进入时的世界位置。 */
	FVector GetStateOrigin() const { return StateOrigin; }
	/** 查询当前指令类型，供既有 NPC 调试面板读取。 */
	ELxInstantCommand GetCommand() const;
	/** 当前执行区是否接受一次新的打断。 */
	bool CanInterrupt() const;

/** 同步感知到的最低生命敌人。 */
	void SetWeakEnemy(AActor* Target, float Ratio) { WeakEnemy = Target; WeakRatio = Ratio; }
private:
	/** 执行跟随、目标导航、协战或定点自爆。 */
	ELxInstantInstructionResult UpdateCompanionInstruction(const FLxInstantFlowNode& Node, double Now);
	/** 当前任务的入口，限制召唤物按主人的意图行动。 */
	ELxInstantEvent CompanionEvent = ELxInstantEvent::Initialize;
	/** 当前任务的指令号，即使同一入口也可改选位置和目标。 */
	uint32 CompanionOrderId = 0;
	/** 仅由到位和不可达等结果写入，禁止指令执行中途销毁自身。 */
	TOptional<bool> CompanionResult;
	/** 无武器角色下一次基础攻击的时间（秒）。 */
	double NextNaturalAttack = 0.00;
	/** 导航暂不可达时，限制伙伴重试频率。 */
	double NextPathAttempt = 0.00;
	/** 推进阶段入场、血线与技能轮转。 */
	ELxInstantInstructionResult UpdatePhase(const FLxInstantFlowNode& Node, double Now);
	/** 感知范围内最低生命比例的敌人。 */
	TWeakObjectPtr<AActor> WeakEnemy;
	/** 最低敌方生命比例。 */
	float WeakRatio = 1.00f;
	/** 下一个优先检查的循环项。 */
	int32 RotationIndex = 0;
	/** 当前阶段入场技能是否已经播放。 */
	bool bOpeningDone = false;
	/** 等待释放通知的技能配置。 */
	FLxPerformanceSkill PendingSkill;
	/** 同一角色跨阶段保留的技能可用时间。 */
	TMap<FGameplayTag, double> ReadyTimes;
	/** 本阶段内曾触及的最低生命比例。 */
	float PhaseMinimumHealth = 1.00f;
	/** 原子地应用显式状态退出与进入序列。 */
	bool ApplyStateFlow(FName Entry);
	/** 执行无副作用的分支直到找到循环、打断或指令。 */
	const FLxInstantFlowNode* SelectNode(FName Entry, const TArray<FLxInstantFlowNode>& Nodes,
		const FLxInstantStimulus& Stimulus) const;
	/** 读取目标角色当前可用的消耗品槽。 */
	ULxItemSlotData* FindConsumable(FGameplayTag Tag) const;
	/** 计算指令当前适用的目标位置。 */
	FVector ResolveLocation(const FLxInstantStimulus& Stimulus) const;
	/** 更新角色状态的默认持械及指令临时覆盖。 */
	void ApplyWeaponStance();
	/** 下发执行区的唯一一条指令。 */
	void BeginInstruction(const FLxInstantFlowNode& Node, double Now);
	/** 推进移动、等待或角色动作并返回结果。 */
	ELxInstantInstructionResult UpdateInstruction(const FLxInstantFlowNode& Node, double Now);
	/** 提交一次 NPC 群体寻路请求，等待路径后再开始计算移动时限。 */
	ELxInstantInstructionResult UpdateNpcMove(const FLxInstantFlowNode& Node, double Now);
	/** 释放排队请求或结束本条指令正在跟随的路径。 */
	void ReleaseNpcPath();
	/** 结束当前指令，清理由该指令占用的资源。 */
	void EndInstruction(ELxInstantInstructionResult Result);
	/** 检查行动上下文的目标是否仍有效。 */
	bool HasActionTarget() const;
	/** 获取实例已初始化的角色。 */
	ALxAICharacter* GetSelf() const;

	/** 持有共享配置，供运行实例读取。 */
	UPROPERTY(Transient)
	TObjectPtr<const ULxEventBehaviorTree> Tree;
	/** 当前受控角色，离场后自动失效。 */
	TWeakObjectPtr<ALxAICharacter> Self;
	/** 当前持续生效的状态。 */
	ELxInstantState State = ELxInstantState::Default;
	/** 状态明确进入时记录的位置。 */
	FVector StateOrigin = FVector::ZeroVector;
	/** 控制器最新同步的仇恨目标。 */
	FLxInstantStimulus Enemy;
	/** 当前阶段最后一次导航追击的目标。 */
	TWeakObjectPtr<AActor> ChaseTarget;
	/** 本循环收到的输入。 */
	FLxInstantStimulus LoopInput;
	/** 本次一次性流程收到的输入。 */
	FLxInstantStimulus InterruptInput;
	/** 当前指令实际使用的事件上下文。 */
	FLxInstantStimulus ActionInput;
	/** 当前循环入口。 */
	FName LoopEntry;
	/** 活动流程接下来要执行的节点。 */
	FName Cursor;
	/** 活动指令的配置节点。 */
	FName InstructionNode;
	/** 活动指令编号。 */
	FGuid InstructionId;
	/** 归属于当前指令的动画编号。 */
	FGuid OwnedCast;
	/** 当前指令开始的时间。 */
	double InstructionStart = 0.00;
	/** 失败等待结束时间。 */
	double FailureUntil = 0.00;
	/** 举盾动作的截止时间，从实际开始举盾时计算。 */
	double ActionDeadline = 0.00;
	/** 下次推进派发的指令结果。 */
	TOptional<ELxInstantEvent> PendingOutcome;
	/** 结果事件携带的感知上下文。 */
	FLxInstantStimulus OutcomeInput;
	/** 当前导航的请求目的地。 */
	FVector MoveDestination = FVector::ZeroVector;
	/** 当前 NPC 指令的寻路句柄，指令结束后异步结果无法再启动角色。 */
	TSharedPtr<FLxNpcPathRequest> NpcPath;
	/** 选定目标时锁定的路线，确保只推进实际走过的路线。 */
	FGameplayTag ActiveNpcRoute;
	/** 记录本实例沿各条路线走到哪个点，成功抵达才推进。 */
	TMap<FGameplayTag, int32> NextWanderRoutePoint;
	/** 一次性的打断流程正在接管。 */
	bool bInterrupting = false;
	/** 当前指令持有移动请求。 */
	bool bOwnsMove = false;
	/** 当前指令持有朝向引用。 */
	bool bOwnsFacing = false;
	/** 当前指令持有举盾请求。 */
	bool bOwnsBlock = false;
	/** 当前指令持有不依赖装备的硬壳防御及护甲效果。 */
	bool bOwnsShellGuard = false;
	/** 当前技能持有一个显式的远程动作覆盖。 */
	bool bOwnsRangedMotion = false;
	/** 当前动作临时覆盖状态的持械规则。 */
	bool bWeaponOverride = false;
	/** 当前指令已进入失败等待。 */
	bool bFailureWaiting = false;
};
