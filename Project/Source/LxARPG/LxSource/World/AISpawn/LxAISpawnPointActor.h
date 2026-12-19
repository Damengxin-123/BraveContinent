#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxAISpawnPointSaveData.h"
#include "LxARPG/LxSource/World/Scene/LxScenePointActor.h"
#include "LxAISpawnPointActor.generated.h"

class ALxAICharacter;
class ALxAIController;
enum class ELxHeat : uint8;
class UArrowComponent;
class USceneComponent;
class USphereComponent;
class UTextRenderComponent;
class ULxAISpawnPointSaveComponent;
struct FLxAISpawnPointSaveRecord;

/** 按列表顺序参与概率判定的一种怪物，首领使用独立角色类。 */
USTRUCT(BlueprintType, meta=(DisplayName="刷怪类型配置"))
struct LXARPG_API FLxAISpawnMonsterType
{
	GENERATED_BODY()

	/** 普通怪物的 AI 角色类型；未配置或抽象类型不参与创建。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪类型", meta=(DisplayName="普通AI角色"))
	TSubclassOf<ALxAICharacter> NormalCharacterClass;

	/** 升级成功后使用的首领角色类；未配置时始终创建普通角色。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪类型", meta=(DisplayName="Boss体型AI角色"))
	TSubclassOf<ALxAICharacter> BossCharacterClass;

	/** 此项在前面的类型均未命中时参与判定，100 表示必定命中。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪类型", meta=(DisplayName="创建概率（%）", ClampMin="0.0", ClampMax="100.0"))
	float SpawnProbabilityPercent = 100.0f;

	/** 类型被选中后独立判定是否升级为首领，默认 5%。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪类型", meta=(DisplayName="Boss升级概率（%）", ClampMin="0.0", ClampMax="100.0"))
	float BossUpgradeProbabilityPercent = 5.0f;
};

/** 放置在场景中的固定刷怪点，负责数量维护、归属注入和按标签保存怪物组成。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=("AI"), meta=(DisplayName="固定刷怪点"))
class LXARPG_API ALxAISpawnPointActor : public ALxScenePointActor
{
	GENERATED_BODY()

public:
	/** 创建醒目的范围、箭头、文字标记和专用存档组件。 */
	ALxAISpawnPointActor();
	/** 场景参数变化后刷新标记，支持未选中时观察刷怪范围。 */
	virtual void OnConstruction(const FTransform& Transform) override;
	/** 优先恢复存档，再开始周期检查；客户端不创建怪物。 */
	virtual void BeginPlay() override;
	/** 缓存数量后停止定时器并清理本点创建的角色。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 获取用于存档精确查询的刷怪点标签。 */
	UFUNCTION(BlueprintPure, Category="刷怪点", meta=(DisplayName="获取刷怪点ID"))
	FGameplayTag GetSpawnPointId() const { return SpawnPointId; }
	/** 查询当前共享决策周期，零代表没有活跃任务或已休眠。 */
	UFUNCTION(BlueprintPure, Category="刷怪点|时间调度", meta=(DisplayName="获取决策周期（秒）"))
	double GetDecisionPeriod() const { return DecisionPeriod; }
	/** 查看当前由本点统一分发决策的控制器数量。 */
	UFUNCTION(BlueprintPure, Category="刷怪点|时间调度", meta=(DisplayName="获取决策成员数量"))
	int32 GetDecisionMemberCount() const { return DecisionMembers.Num(); }
	/** 读取此营地赋予普通怪和首领的专属职业。 */
	FGameplayTag GetFieldProfession() const;
	/** 获取用于巡逻和逃跑的中心位置。 */
	UFUNCTION(BlueprintPure, Category="刷怪点", meta=(DisplayName="获取刷怪点中心"))
	FVector GetWorldCenter() const { return GetActorLocation(); }
	/** 获取不受 Actor 缩放影响的活动范围半径。 */
	UFUNCTION(BlueprintPure, Category="刷怪点", meta=(DisplayName="获取活动半径（厘米）"))
	float GetRangeRadiusCentimeters() const;
	/** 只计算仍存活且仍归属本点的怪物，不计死亡动画期间的尸体。 */
	UFUNCTION(BlueprintPure, Category="刷怪点", meta=(DisplayName="获取当前怪物数量"))
	int32 GetCurrentMonsterCount() const;
	/** 返回当前活怪列表，供蓝图调试与管理使用。 */
	UFUNCTION(BlueprintPure, Category="刷怪点", meta=(DisplayName="获取当前怪物"))
	TArray<ALxAICharacter*> GetLivingMonsters() const;
	/** 检查存活数量，将距基准数量的全部缺额提交到跨点共享的刷新队列。 */
	UFUNCTION(BlueprintCallable, Category="刷怪点", meta=(DisplayName="检查并补充怪物"))
	void CheckPopulation();
	/** 由场景怪物管理器刷新遮挡状态并触发到期的数量检查。 */
	void UpdateSceneSpawnPermission(bool bAllowed);
	/** 导出存活角色与尚待生成的完整存档数量，不导出位置或具体角色属性。 */
	bool CapturePopulation(FLxAISpawnPointSaveRecord& OutRecord) const;
	/** 校验存档组成并排队逐帧恢复。 */
	bool RestorePopulation(const FLxAISpawnPointSaveRecord& Record);
	/** 等价于逐项概率判定、整轮未命中则重试；合并空轮以避免低概率或全零概率死循环。 */
	static int32 SelectMonsterTypeIndex(const TArray<FLxAISpawnMonsterType>& Types, float ChanceRoll);

	/** 全场景唯一的稳定标签；更改此标签相当于使用另一份刷怪记录。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="刷怪点|标识", meta=(DisplayName="刷怪点标签ID", Categories="AI.刷怪点"))
	FGameplayTag SpawnPointId;
	/** 作为场景标记点使用，刷怪时机交给同关卡的场景怪物管理器。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|标识", meta=(DisplayName="由场景怪物管理器管理"))
	bool bManagedBySceneSpawner = false;
	/** 留空沿用普通刷怪。填写后，仅在附近有玩家正在执行指定任务时生成。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|任务", meta=(DisplayName="激活任务系列", Categories="任务"))
	FGameplayTag ActivationQuestSeriesId;
	/** 只接受指定波次或讨伐目标处于进行中的玩家。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|任务", meta=(DisplayName="激活任务", Categories="任务"))
	FGameplayTag ActivationQuestId;
	/** 只在夜间生成新怪，已入场的怪物与已保存怪群不受影响。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|任务", meta=(DisplayName="仅夜间生成"))
	bool bOnlySpawnAtNight = false;
	/** 每轮数量检查希望补足的活怪数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|数量", meta=(DisplayName="基准数量", ClampMin="0", ClampMax="4096"))
	int32 BaseMonsterCount = 5;
	/** 保留旧资产及蓝图的波动参数，普通刷新按基准数量补足。 */
	UPROPERTY(BlueprintReadWrite, Category="刷怪点|数量", meta=(DisplayName="旧版数量波动范围", DeprecatedProperty, DeprecationMessage="刷怪点按基准数量补足"))
	int32 MonsterCountVariation = 1;
	/** 每次检查之间的秒数；运行时修改后在下一轮调度时生效。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|数量", meta=(DisplayName="检查间隔（秒）", ClampMin="0.1", Units="s"))
	float CheckIntervalSeconds = 600.00f;
	/** 从上到下依次判定；靠前的 100% 项会阻止后续项出现。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|怪物", meta=(DisplayName="怪物类型列表", TitleProperty="NormalCharacterClass"))
	TArray<FLxAISpawnMonsterType> MonsterTypes;
	/** 怪物生成、刷怪点巡逻和返回刷怪点共用的范围，单位为米。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|范围", meta=(DisplayName="活动半径（米）", ClampMin="0.0", Units="m"))
	float RangeRadiusMeters = 10.0f;
	/** 开启后仅在可达导航区域生成；导航尚未准备好时留待下次检查。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|范围", meta=(DisplayName="在导航网格上生成"))
	bool bSpawnOnNavigation = true;
	/** 默认在运行时隐藏标记；关闭后保留范围、箭头和文字。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|标记", meta=(DisplayName="运行时隐藏标记"))
	bool bHideMarkerInGame = true;
	/** 标记颜色同时应用于范围、箭头和标题。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="刷怪点|标记", meta=(DisplayName="范围、箭头与文字颜色"))
	FColor MarkerColor = FColor::Red;
	/** 指定演出树后，本点仅维持一只首领。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="刷怪点|首领", meta=(DisplayName="首领演出行为树"))
	TObjectPtr<class ULxPerformanceTree> BossTree;
	/** 首领相对同类普通怪物的线性尺寸倍率。 */
	UPROPERTY(EditAnywhere, Category="刷怪点|首领", meta=(DisplayName="首领体型倍率", ClampMin="0.01"))
	float BossScale = 3.00f;
	/** 首领死亡后到下一次补充的秒数。 */
	UPROPERTY(EditAnywhere, Category="刷怪点|首领", meta=(DisplayName="首领刷新间隔", Units="s", ClampMin="0.10"))
	float BossRespawnSeconds = 1200.00f;
	/** 宝箱占用中心时，为大型首领指定旁边可达的守卫位置。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|首领", meta=(DisplayName="首领归位点"))
	TObjectPtr<class ALxAIPointActor> BossHome;
	/** 本点首领成功刷新时重新装填的场景宝箱。 */
	UPROPERTY(EditInstanceOnly, Category="刷怪点|首领", meta=(DisplayName="联动宝箱"))
	TObjectPtr<class ALxChestInteractionActor> BossChest;
	/** 本点独立的存档组件，始终以刷怪点标签索引。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="刷怪点|存档", meta=(DisplayName="刷怪点存档组件"))
	TObjectPtr<ULxAISpawnPointSaveComponent> SaveComponent;

private:
	friend class ALxAIController;
	/** 仅管理已接管、未暂停且仍属于本营地的控制器。 */
	TSet<TWeakObjectPtr<ALxAIController>> DecisionMembers;
	/** 所有活跃成员共享的决策调度句柄。 */
	uint64 DecisionJob = 0;
	/** 当前热点网格登记句柄。 */
	uint64 HeatWatch = 0;
	/** 区域距离决定的空闲周期，零表示休眠，单位秒。 */
	double IdlePeriod = 0.10;
	/** 同营地有战斗成员时，空闲成员仍按独立的距离周期执行。 */
	double NextIdleDecision = 0.00;
	/** 实际使用的周期；战斗、受击、返程时保留高频。 */
	double DecisionPeriod = 0.00;
	/** 控制器接管或退出时维护营地登记。 */
	void TrackDecision(ALxAIController* Controller, bool bActive);
	/** 热点改变时重新计算本组周期。 */
	void OnHeatChanged(ELxHeat Heat);
	/** 调整周期时保留同一个句柄，不创建重复循环。 */
	void SetDecisionPeriod(double Seconds);
	/** 逐个分发决策；空闲任务进入跨帧队列。 */
	void DispatchDecisions();

	/** 刷新编辑态与运行态标记设置。 */
	void RefreshMarker();
	/** 一次性定时器每轮重新读取间隔。 */
	void ScheduleNextCheck();
	/** 把待生成角色提交到当前世界的刷怪队列。 */
	void QueueSpawn();
	/** 处理当前刷怪点的一只待生成角色。 */
	void ProcessQueuedSpawn();
	/** 无正式存档的独立编辑器试玩可临时生成首领，加载存档后仍走原注册及恢复流程。 */
	bool IsBossPreviewWithoutSave() const;
	/** 检查当前是否处于允许普通补怪的游戏阶段。 */
	bool CanSpawnNewMonsters() const;
	/** 核对附近真实玩家的任务进度，避免其他波次提前刷新。 */
	bool HasActiveSpawnQuest() const;
	/** 创建单只角色，在构造脚本和 AI 启动前注入刷怪点，并可返回具体失败原因。 */
	ALxAICharacter* SpawnMonster(TSubclassOf<ALxAICharacter> CharacterClass, FString* OutFailure = nullptr, bool* bOutWaitingForNavigation = nullptr);
	/** 在持有更新保护期间恢复一只存档怪物，失败时保留待恢复数量。 */
	bool SpawnSavedMonster();
	/** 检查对象存活、世界与归属。 */
	bool IsLivingMember(const ALxAICharacter* Character) const;
	/** 删除本次事务创建或点位结束时的怪物以及对应控制器。 */
	void DestroyMonsters(const TArray<TWeakObjectPtr<ALxAICharacter>>& Characters);
	/** 不参与碰撞的根节点。 */
	UPROPERTY(VisibleAnywhere, Category="刷怪点|标记", meta=(DisplayName="场景根组件"))
	TObjectPtr<USceneComponent> SceneRoot;
	/** 不需要选中也能看到的球形边界。 */
	UPROPERTY(VisibleAnywhere, Category="刷怪点|标记", meta=(DisplayName="活动范围标记"))
	TObjectPtr<USphereComponent> RangeMarker;
	/** 指示点位朝向的醒目箭头。 */
	UPROPERTY(VisibleAnywhere, Category="刷怪点|标记", meta=(DisplayName="刷怪点箭头"))
	TObjectPtr<UArrowComponent> DirectionMarker;
	/** 显示点位用途和标签的场景文字。 */
	UPROPERTY(VisibleAnywhere, Category="刷怪点|标记", meta=(DisplayName="刷怪点文字"))
	TObjectPtr<UTextRenderComponent> LabelMarker;
	/** 由本点创建的角色弱引用，不延长已销毁角色生命周期。 */
	TArray<TWeakObjectPtr<ALxAICharacter>> SpawnedMonsters;
	/** 已通过数据校验但尚未生成的存档数量，保存与切档回滚时必须完整计入。 */
	TArray<FLxAISpawnPopulationEntry> PendingPopulation;
	/** 当前普通补怪轮次尚未生成的数量。 */
	int32 PendingNewMonsters = 0;
	/** 同一次排队只保留一个刷怪点条目。 */
	bool bSpawnQueued = false;
	/** 切档时保留旧群体，直到新存档的首只怪物成功落地。 */
	bool bReplacingPopulation = false;
	/** 待生成角色出现真正的构造失败时禁止采集，成功完成剩余恢复后才解除。 */
	bool bPendingPopulationFailed = false;
	/** 上一只首领已经生成，消失后启动重生计时。 */
	bool bBossWasAlive = false;
	/** 权威世界时间中的重生截止时刻，负值表示没有等待。 */
	double BossDueAt = -1.00;
	/** 数量检查定时器句柄。 */
	uint64 PopulationTimer = 0;
	/** 场景怪物管理器当前是否允许这个标记生成怪物。 */
	bool bSceneSpawnAllowed = false;
	/** 受场景管理时，下一次允许数量检查的世界时间。 */
	double NextScenePopulationCheckTime = 0.0;
	/** 防止蓝图初始化回调或读档递归触发另一轮创建。 */
	bool bUpdatingPopulation = false;
	/** 恢复或注册失败时禁止普通补怪覆盖旧存档组成。 */
	bool bPopulationReady = false;
	/** 已恢复的空记录也必须等到下一周期才能参与补怪。 */
	bool bRestoredPopulation = false;
};
