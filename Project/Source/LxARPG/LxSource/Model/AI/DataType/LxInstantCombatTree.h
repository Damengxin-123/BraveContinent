#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LxAIPerceptionConfig.h"
#include "LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"
#include "LxInstantCombatTree.generated.h"

class UEdGraph;

/** 由 AI 感知、角色状态或指令结果产生的输入。 */
UENUM(BlueprintType, meta=(DisplayName="即时战斗事件"))
enum class ELxInstantEvent : uint8
{
	Initialize UMETA(DisplayName="初始化"),
	EnemyFound UMETA(DisplayName="发现敌人"),
	EnemyLost UMETA(DisplayName="敌人失效"),
	ChaseExceeded UMETA(DisplayName="追击超距"),
	Attacked UMETA(DisplayName="受到攻击"),
	AttackObserved UMETA(DisplayName="发现敌人攻击"),
	SkillEffectObserved UMETA(DisplayName="发现技能效果威胁"),
	AreaDamage UMETA(DisplayName="受到范围伤害"),
	ConsumableObserved UMETA(DisplayName="发现敌人使用消耗品"),
	LowHealth UMETA(DisplayName="发现自身低生命值"),
	LowMana UMETA(DisplayName="发现自身低魔力值"),
	Death UMETA(DisplayName="发现自身死亡"),
	CommandFinished UMETA(DisplayName="指令完成"),
	CommandFailed UMETA(DisplayName="指令失败"),
	/** 仇恨目标开始施放非普攻技能。 */
	SkillCastObserved UMETA(DisplayName="发现敌人施放技能"),
	/** 玩家打开由角色提供的交互。 */
	InteractionTriggered UMETA(DisplayName="外部－触发交互"),
	/** 跟随队长或离队超距后回队。 */
	CompanionFollow UMETA(DisplayName="跟随队长"),
	/** 队友或守护中的召唤物发现协战目标。 */
	CompanionAssist UMETA(DisplayName="发现协战目标"),
	/** 守护中没有敌人时跟随队长。 */
	SummonGuard UMETA(DisplayName="守护队长"),
	/** 主人要求留在原地。 */
	SummonStay UMETA(DisplayName="原地待命"),
	/** 主人指定导航目的地。 */
	SummonMove UMETA(DisplayName="前往指定位置"),
	/** 主人指定敌人，仍受离队距离限制。 */
	SummonAttack UMETA(DisplayName="攻击指定目标"),
	/** 主人要求不计离队距离持续战斗。 */
	SummonFightToDeath UMETA(DisplayName="死战"),
	/** 主人要求就地或到达指定目标后自爆。 */
	SummonDetonate UMETA(DisplayName="执行自爆")
};

/** 由明确的状态操作维持的持久标识。 */
UENUM(BlueprintType, meta=(DisplayName="即时战斗状态"))
enum class ELxInstantState : uint8
{
	Default UMETA(DisplayName="默认"),
	Combat UMETA(DisplayName="战斗"),
	Flee UMETA(DisplayName="逃跑"),
	Dead UMETA(DisplayName="死亡"),
	AnyLiving UMETA(DisplayName="任意存活状态")
};

/** 决策图和执行流程可用的节点。 */
UENUM(BlueprintType, meta=(DisplayName="即时战斗节点类型"))
enum class ELxInstantNodeKind : uint8
{
	Distance UMETA(DisplayName="判断敌人距离"),
	MainHand UMETA(DisplayName="判断主手武器"),
	OffHand UMETA(DisplayName="判断副手装备"),
	ConsumableAvailable UMETA(DisplayName="检查消耗品"),
	Random UMETA(DisplayName="随机分支"),
	Loop UMETA(DisplayName="循环"),
	Interrupt UMETA(DisplayName="打断"),
	Command UMETA(DisplayName="行为指令"),
	/** 检查正在执行的唯一指令，供事件针对当前时机选路。 */
	CurrentInstruction UMETA(DisplayName="判断当前指令"),
	/** 使用正式承伤规则查询自身无敌。 */
	SelfInvulnerable UMETA(DisplayName="自身是否无敌")
};

/** 同一时刻仅执行一条的角色指令。 */
UENUM(BlueprintType, meta=(DisplayName="即时战斗指令"))
enum class ELxInstantCommand : uint8
{
	Wait UMETA(DisplayName="等待"),
	Alert UMETA(DisplayName="警戒"),
	Approach UMETA(DisplayName="接近敌人"),
	Melee UMETA(DisplayName="单次近战攻击"),
	AttackSkill UMETA(DisplayName="释放技能攻击"),
	Shield UMETA(DisplayName="释放盾牌防御"),
	DefenseSkill UMETA(DisplayName="释放技能防御"),
	Dodge UMETA(DisplayName="避开攻击"),
	Consumable UMETA(DisplayName="使用消耗品"),
	FleePoint UMETA(DisplayName="逃跑到指定位置"),
	FleeAway UMETA(DisplayName="向远离敌人方向逃跑"),
	Die UMETA(DisplayName="死亡"),
	/** 复用关卡刷怪点范围，在该点导航范围内选择巡逻位置。 */
	PatrolSpawn UMETA(DisplayName="刷怪点巡逻"),
	/** 脱战时返回本角色所属的刷怪点范围。 */
	ReturnToSpawn UMETA(DisplayName="返回刷怪点"),
	/** 不依赖盾牌的定时护甲防御。 */
	ShellGuard UMETA(DisplayName="硬壳防御"),
	/** 在标记点附近选择一个可达位置并导航一次。 */
	WanderPoint UMETA(DisplayName="随机点闲逛"),
	/** 沿标记路线前进一个点。 */
	WanderRoute UMETA(DisplayName="路线闲逛"),
	/** 朝向正在交互的玩家，直到交互结束。 */
	Interact UMETA(DisplayName="进行交互"),
	/** 持续执行防御塔已配置的晶石光束攻击。 */
	TowerBeam UMETA(DisplayName="防御塔光束攻击"),
	/** 按阶段血线和独立冷却执行技能。 */
	PerformancePhase UMETA(DisplayName="阶段技能循环"),
	/** 以指令距离为跟随间距，持续跟随队长。 */
	FollowLeader UMETA(DisplayName="跟随队长"),
	/** 接近当前协战或指定目标，使用指定技能或普攻。 */
	CompanionAttack UMETA(DisplayName="伙伴攻击"),
	/** 原地等待新指令。 */
	HoldPosition UMETA(DisplayName="原地待命"),
	/** 前往主人指定的位置。 */
	MoveToOrder UMETA(DisplayName="前往指定位置"),
	/** 抵达自爆目标后提交当前指令，等待服务端复核。 */
	DetonateAtOrder UMETA(DisplayName="到位自爆")
};

/** 一条事件先执行状态流，再执行决策流。 */
USTRUCT(BlueprintType, meta=(DisplayName="事件入口"))
struct LXARPG_API FLxInstantEventRoute
{
	GENERATED_BODY()

	/** 本路由处理的 AI 事件。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="输入"))
	ELxInstantEvent Event = ELxInstantEvent::Initialize;

	/** 以指定状态节点开始，空值跳过状态决策。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="状态入口"))
	FName StateEntry;

	/** 以指定决策节点开始，空值结束此次决策。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="行为决策入口"))
	FName DecisionEntry;
};

/** 显式进入或退出一种状态。 */
USTRUCT(BlueprintType, meta=(DisplayName="状态改变节点"))
struct LXARPG_API FLxInstantStateNode
{
	GENERATED_BODY()

	/** 状态节点唯一标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="节点标识"))
	FName Id;

	/** 要进入或退出的状态，任意存活仅供退出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="状态"))
	ELxInstantState State = ELxInstantState::Default;

	/** 启用表示进入，关闭表示退出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="进入状态"))
	bool bEnter = true;

	/** 此状态操作后的下一节点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="下一节点"))
	FName Next;
};

/** 单条可抽取分支。 */
USTRUCT(BlueprintType, meta=(DisplayName="随机分支设置"))
struct LXARPG_API FLxInstantRandomBranch
{
	GENERATED_BODY()

	/** 抽中后进入的节点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="目标节点"))
	FName Next;

	/** 本分支的概率，所有分支总和应为一。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="概率", ClampMin="0.00", ClampMax="1.00"))
	float Probability = 0.50f;
};

/** 演出阶段内独立计时的技能。 */
USTRUCT(BlueprintType)
struct LXARPG_API FLxPerformanceSkill
{
	GENERATED_BODY()
	/** 使用角色已有的武器普攻，留空技能时采用默认连击。 */
	UPROPERTY(EditAnywhere, Category="演出", meta=(DisplayName="使用武器普攻"))
	bool bBasicAttack = false;
	/** 选择技能背包中的技能物品。 */
	UPROPERTY(EditAnywhere, Category="演出", meta=(DisplayName="技能", Categories="物品.技能"))
	FGameplayTag Skill;
	/** 从本次施放至下一次可用的时间。 */
	UPROPERTY(EditAnywhere, Category="演出", meta=(DisplayName="冷却时间", Units="s", ClampMin="0.00"))
	float Cooldown = 2.00f;
	/** 进入阶段后首次可用的时间。 */
	UPROPERTY(EditAnywhere, Category="演出", meta=(DisplayName="首次延迟", Units="s", ClampMin="0.00"))
	float Delay = 0.00f;
	/** 原地施法的有效距离。 */
	UPROPERTY(EditAnywhere, Category="演出", meta=(DisplayName="释放距离", Units="m", ClampMin="0.01"))
	float Range = 8.00f;
};

/** 供决策或执行流程引用的配置节点。 */
USTRUCT(BlueprintType, meta=(DisplayName="即时战斗流程节点"))
struct LXARPG_API FLxInstantFlowNode
{
	GENERATED_BODY()

	/** 流程内的唯一节点标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="节点标识"))
	FName Id;

	/** 节点的用途。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="节点类型"))
	ELxInstantNodeKind Kind = ELxInstantNodeKind::Command;

	/** 条件为真、距离为近、指令完成时的后继，循环或打断时引用执行配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="下一节点"))
	FName Next;

	/** 条件为假、距离为中或指令失败时的后继。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="否／中／失败"))
	FName Otherwise;

	/** 距离为远时转向此节点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="远", EditCondition="Kind == ELxInstantNodeKind::Distance", EditConditionHides))
	FName Far;

	/** 近和中的默认分界，可在节点内覆盖。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="近距离分界", Units="m", ClampMin="0.00", EditCondition="Kind == ELxInstantNodeKind::Distance", EditConditionHides))
	float NearMeters = 2.00f;

	/** 中和远的默认分界，可在节点内覆盖。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="远距离分界", Units="m", ClampMin="0.00", EditCondition="Kind == ELxInstantNodeKind::Distance", EditConditionHides))
	float FarMeters = 6.00f;

	/** 装备、消耗品或指令使用的技能标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="类型或技能标签"))
	FGameplayTag Tag;

	/** 随机节点可抽取的分支。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="随机分支", EditCondition="Kind == ELxInstantNodeKind::Random", EditConditionHides))
	TArray<FLxInstantRandomBranch> Branches;

	/** 循环技能。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="循环技能", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	TArray<FLxPerformanceSkill> Rotation;
	/** 进入下一阶段的生命比例。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="进入下一阶段的生命比例", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	float ExitHealth = 0.00f;
	/** 阶段入场技能。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="阶段入场技能", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	FGameplayTag OpeningSkill;
	/** 入场技能默认作用于自身，关闭后锁定当前敌人。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="入场技能以自身为目标", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	bool bOpeningOnSelf = true;
	/** 残血反应技能。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="残血反应技能", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	FLxPerformanceSkill Reaction;
	/** 残血敌人生命比例。 */
	UPROPERTY(EditAnywhere, Category="演出阶段", meta=(DisplayName="残血敌人生命比例", EditCondition="Command == ELxInstantCommand::PerformancePhase", EditConditionHides))
	float ReactionHealth = 0.25f;
	/** 本节点下发或判断的指令类型。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="指令类型", EditCondition="Kind == ELxInstantNodeKind::Command || Kind == ELxInstantNodeKind::CurrentInstruction", EditConditionHides))
	ELxInstantCommand Command = ELxInstantCommand::Wait;

	/** 令配置的远程技能走角色远程攻击动作通道。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="使用远程攻击动作",
		EditCondition="Kind == ELxInstantNodeKind::Command && Command == ELxInstantCommand::AttackSkill", EditConditionHides))
	bool bUseRangedAttackMotion = false;

	/** 硬壳防御期间增加的护甲，结束时释放。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="硬壳防御护甲加成", ClampMin="0.00",
		EditCondition="Kind == ELxInstantNodeKind::Command && Command == ELxInstantCommand::ShellGuard", EditConditionHides))
	float ShellArmorBonus = 60.00f;

	/** 指令执行期间是否接受一次性流程打断。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="允许被打断", EditCondition="Kind == ELxInstantNodeKind::Command", EditConditionHides))
	bool bCanInterrupt = true;

	/** 指令的接近、释放或闪避距离。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="指令距离", Units="m", ClampMin="0.01", EditCondition="Kind == ELxInstantNodeKind::Command", EditConditionHides))
	float DistanceMeters = 1.90f;

	/** 等待、格挡或移动的时限；移动超时回报失败。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="指令时间", Units="s", ClampMin="0.01", EditCondition="Kind == ELxInstantNodeKind::Command", EditConditionHides))
	float DurationSeconds = 3.00f;

	/** 无法执行时等待多久再退出指令。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="失败等待", Units="s", ClampMin="0.00", EditCondition="Kind == ELxInstantNodeKind::Command", EditConditionHides))
	float FailureWaitSeconds = 0.25f;

	/** 定点逃跑的世界位置，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="即时战斗", meta=(DisplayName="逃跑位置", Units="m", EditCondition="Kind == ELxInstantNodeKind::Command && Command == ELxInstantCommand::FleePoint", EditConditionHides))
	FVector DestinationMeters = FVector::ZeroVector;

	/** 随机闲逛所用的场景导航点标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC行为", meta=(DisplayName="导航点ID", Categories="AI.点位", EditCondition="Command == ELxInstantCommand::WanderPoint", EditConditionHides))
	FGameplayTag WanderPointId;
	/** 路线闲逛所用的场景导航路线标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC行为", meta=(DisplayName="导航路线ID", Categories="AI.路线", EditCondition="Command == ELxInstantCommand::WanderRoute", EditConditionHides))
	FGameplayTag WanderRouteId;
};

/** 事件、状态和行为指令的共享配置，角色分别持有运行实例。 */
UCLASS(Abstract, BlueprintType, meta=(DisplayName="角色事件行为树"))
class LXARPG_API ULxEventBehaviorTree : public UDataAsset
{
	GENERATED_BODY()
public:
	/** 各事件连接的状态入口和行为决策入口。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="事件", meta=(DisplayName="事件入口", TitleProperty="Event"))
	TArray<FLxInstantEventRoute> Events;
	/** 明确的进入与退出操作。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="状态", meta=(DisplayName="状态节点", TitleProperty="Id"))
	TArray<FLxInstantStateNode> StateNodes;
	/** 在执行前选择循环或打断的规则。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="决策", meta=(DisplayName="决策节点", TitleProperty="Id"))
	TArray<FLxInstantFlowNode> DecisionNodes;
	/** 循环或一次性流程所使用的指令、分支和后继。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="执行", meta=(DisplayName="执行节点", TitleProperty="Id"))
	TArray<FLxInstantFlowNode> BehaviorNodes;
#if WITH_EDITORONLY_DATA
	/** 节点布局和画布，运行时只使用上面的配置。 */
	UPROPERTY()
	TObjectPtr<UEdGraph> EditorGraph;
#endif
	/** 校验节点标识、参数与连线。 */
	UFUNCTION(BlueprintCallable, Category="AI|行为树", meta=(DisplayName="验证角色事件行为树"))
	virtual bool ValidateConfiguration(FText& Error) const;
	/** 查询此类型可使用的事件入口。 */
	bool SupportsEvent(ELxInstantEvent Event) const;
	/** 查询此类型可使用的判断或流程节点。 */
	bool SupportsNode(ELxInstantNodeKind Kind) const;
	/** 查询此类型可使用的行为指令。 */
	bool SupportsCommand(ELxInstantCommand Command) const;
};

/** 共享的即时战斗配置，角色分别拥有独立运行状态。 */
UCLASS(BlueprintType, meta=(DisplayName="即时战斗行为树"))
class LXARPG_API ULxInstantCombatTree : public ULxEventBehaviorTree
{
	GENERATED_BODY()

public:
	/** 用于生成输入的感知规则。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="感知", meta=(DisplayName="感知配置"))
	FLxAIPerceptionConfig Perception;
	/** 受击来源的记忆保留时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="感知", meta=(DisplayName="受击记忆时间", Units="s", ClampMin="0.01"))
	float DamageMemorySeconds = 4.00f;
	/** 战斗状态起点到当前位置超过此距离时产生追击超距事件。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="感知", meta=(DisplayName="最大追击距离", Units="m", ClampMin="0.00"))
	float ChaseLimitMeters = 22.00f;
	/** 权威技能动作的实际播放倍率，动画通知随之决定命中时机。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="执行", meta=(DisplayName="攻击和施法播放倍率", ClampMin="0.10", ClampMax="3.00"))
	float AttackAnimationRate = 1.00f;
	/** 低生命值事件触发比例。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="感知", meta=(DisplayName="低生命值比例", ClampMin="0.00", ClampMax="1.00"))
	float LowHealthRatio = 0.30f;
	/** 低魔力值事件触发比例。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="感知", meta=(DisplayName="低魔力值比例", ClampMin="0.00", ClampMax="1.00"))
	float LowManaRatio = 0.20f;
	/** 校验战斗参数以及共享图结构。 */
	virtual bool ValidateConfiguration(FText& Error) const override;
};

/** 采用固定阶段和原地技能轮转的角色事件行为树。 */
UCLASS(BlueprintType, meta=(DisplayName="演出行为树"))
class LXARPG_API ULxPerformanceTree : public ULxEventBehaviorTree
{
	GENERATED_BODY()
public:
	/** 以自己的归位点为圆心计算追击边界；零表示沿用原地演出。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="追击与归位", meta=(DisplayName="追击范围", Units="m", ClampMin="0.00"))
	float ChaseRadiusMeters = 18.00f;
	/** 距离标记点多近时可以开始回复。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="追击与归位", meta=(DisplayName="归位容差", Units="m", ClampMin="0.01"))
	float HomeToleranceMeters = 0.50f;
	/** 连续使用回复技能的最短间隔。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="追击与归位", meta=(DisplayName="回复施放间隔", Units="s", ClampMin="0.10"))
	float RecoverySeconds = 1.00f;
	/** 到达标记点后对自身使用的治疗配方。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="追击与归位", meta=(DisplayName="归位回复符文"))
	FLxRuneSkillStage RecoveryRune;
	/** 验证追击设置及回复符文的兼容性。 */
	virtual bool ValidateConfiguration(FText& Error) const override;
	/** 建立默认阶段和死亡入口。 */
	ULxPerformanceTree();
	/** 用于发现敌人的感知参数。 */
	UPROPERTY(EditAnywhere, Category="感知", meta=(DisplayName="感知配置"))
	FLxAIPerceptionConfig Perception;
};

/** NPC 的共享行为配置，包括交互打断和整树免伤设置。 */
UCLASS(BlueprintType, meta=(DisplayName="NPC行为树"))
class LXARPG_API ULxNpcBehaviorTree : public ULxEventBehaviorTree
{
	GENERATED_BODY()
public:
	/** 创建可直接运行的默认等待循环与交互打断入口。 */
	ULxNpcBehaviorTree();
	/** 该树作为角色当前树时是否免疫全部伤害。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="NPC行为", meta=(DisplayName="免疫全部伤害"))
	bool bImmuneToDamage = true;
};

/** 伙伴的决策图由队伍关系与主人指令驱动，不复用角色原树的仇恨和巡逻。 */
UCLASS(Abstract, BlueprintType, meta=(DisplayName="伙伴行为树"))
class LXARPG_API ULxCompanionBehaviorTree : public ULxEventBehaviorTree
{
	GENERATED_BODY()
public:
	/** 守护状态只在队长周围此范围内迎敌，越界即回防。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|协战", meta=(DisplayName="守护半径（米）", Units="m", ClampMin="1.00", Delta="0.01"))
	float GuardRadiusMeters = 5.00f;
	/** 召唤物主动攻击与队友协战的索敌范围。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|协战", meta=(DisplayName="协战范围", Units="m", ClampMin="0.10"))
	float AssistRadiusMeters = 12.00f;
	/** 伙伴主动索敌和追击时允许离开队长的最大距离；死战单独执行。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|协战", meta=(DisplayName="最大离队距离", Units="m", ClampMin="1.00"))
	float LeashMeters = 20.00f;
	/** 角色没有可用普攻动作和技能时的基础近身伤害，设为零可禁用。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|协战", meta=(DisplayName="无攻击动作时的近身伤害", ClampMin="0.00"))
	float UnarmedDamage = 8.00f;
	/** 校验伙伴图的必需入口与协战参数。 */
	virtual bool ValidateConfiguration(FText& Error) const override;
};

/** 队友在队伍中主动跟随和协战，退队后使用自己的原行为树。 */
UCLASS(BlueprintType, meta=(DisplayName="队友行为树"))
class LXARPG_API ULxTeammateBehaviorTree : public ULxCompanionBehaviorTree
{
	GENERATED_BODY()
public:
	/** 创建默认的跟随、协战和死亡流程。 */
	ULxTeammateBehaviorTree();
};

/** 召唤物按主人切换的状态主动索敌或近身守护，并可执行临时指令。 */
UCLASS(BlueprintType, meta=(DisplayName="召唤物行为树"))
class LXARPG_API ULxSummonBehaviorTree : public ULxCompanionBehaviorTree
{
	GENERATED_BODY()
public:
	/** 创建包含所有召唤物指令入口的默认图。 */
	ULxSummonBehaviorTree();
};
