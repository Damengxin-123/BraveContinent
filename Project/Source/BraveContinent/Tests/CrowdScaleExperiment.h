#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstanceDataTypes.h"
#include "MassArchetypeTypes.h"
#include "MassEntityQuery.h"
#include "CrowdScaleExperiment.generated.h"

class UAnimSequence;
class UAnimRuntimeTransformProviderData;
class UCameraComponent;
class UInstancedSkinnedMeshComponent;
class UInstancedStaticMeshComponent;
class USkeletalMesh;
class USplineComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FMassEntityManager;

/** 实验中的角色行为。 */
UENUM()
enum class ECrowdExperimentMode : uint8
{
	Pedestrians UMETA(DisplayName = "固定路线行人"),
	Monsters UMETA(DisplayName = "索敌攻击怪物")
};

/** Mass 实体的实验位姿与对应的蒙皮实例。 */
USTRUCT()
struct FCrowdExperimentPose : public FMassFragment
{
	GENERATED_BODY()

	/** 实体位置，进入 UE 变换时使用引擎厘米坐标。 */
	FVector Position = FVector::ZeroVector;
	/** 绕竖直轴的朝向，单位为度。 */
	double Yaw = 0.0;
	/** 实例化蒙皮网格上的实例编号。 */
	FPrimitiveInstanceId Instance;
	/** 远处角色在顶点动画静态网格上的实例编号。 */
	FPrimitiveInstanceId FarInstance;
	/** 已提交给远处顶点动画实例的动作编号。 */
	int32 FarClip = INDEX_NONE;
	/** 当前实例使用的动画轨道。 */
	int32 Track = INDEX_NONE;
	/** 当前播放序列在轨道提供器中的编号。 */
	int32 Clip = INDEX_NONE;
	/** 当前动作的播放进度，单位为秒。 */
	float AnimationTimeS = 0.00f;
	/** 是否已经记录过这个实体的移动。 */
	bool bMoved = false;
};

/** 行人的闭合路线及当前进度。 */
USTRUCT()
struct FCrowdExperimentRoute : public FMassFragment
{
	GENERATED_BODY()

	/** 闭合路径的圆心，使用引擎厘米坐标。 */
	FVector Center = FVector::ZeroVector;
	/** 闭合路径半径，单位为米。 */
	float RadiusM = 0.00f;
	/** 当前路径相位，单位为弧度。 */
	double Angle = 0.0;
	/** 路径相位每秒的变化量，负数表示反向。 */
	double AngularSpeed = 0.0;
	/** 选用的场景样条索引，无效时使用测试环道。 */
	int32 SplineIndex = INDEX_NONE;
	/** 样条往返或循环的相位，使用引擎厘米。 */
	double SplinePhaseCm = 0.0;
};

/** 怪物独立维护的索敌、攻击与冷却状态。 */
USTRUCT()
struct FCrowdExperimentCombat : public FMassFragment
{
	GENERATED_BODY()

	/** 当前敌对目标在实验目标列表中的编号。 */
	int32 TargetIndex = INDEX_NONE;
	/** 距离下次重新索敌的剩余秒数。 */
	float SearchLeftS = 0.00f;
	/** 当前攻击动画已经过的秒数，负数表示空闲。 */
	float AttackElapsedS = -1.00f;
	/** 距离可再次攻击的剩余秒数。 */
	float CooldownLeftS = 0.00f;
	/** 是否已经统计过该怪物成功锁敌。 */
	bool bAcquired = false;
	/** 是否已经统计过该怪物实际命中过目标。 */
	bool bHasHit = false;
	/** 是否已经统计过该怪物在远景时成功锁敌。 */
	bool bAcquiredAsFar = false;
	/** 是否已经统计过该怪物在远景时实际命中。 */
	bool bHitAsFar = false;
};

/** 可承受引擎伤害事件的实验目标。 */
UCLASS(NotBlueprintable, NotPlaceable)
class ACrowdExperimentTarget : public AActor
{
	GENERATED_BODY()

public:
	/** 创建可见的承伤目标。 */
	ACrowdExperimentTarget();

	/** 扣除真实生命值并返回本次实际承伤。 */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	/** 当前生命值，用于索敌和核对实际扣血。 */
	float GetHealth() const { return Health; }

private:
	/** 目标的可见标记。 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Marker;

	/** 保证目标在一轮压力测试中存活的生命值。 */
	float Health = 1000000.00f;
};

/** 只在实验关卡中创建和更新大批角色，汇总行为及帧耗时。 */
UCLASS(NotBlueprintable, HideCategories = (Collision, Replication, Input, HLOD, Physics, Networking, Cooking),
	meta = (DisplayName = "群体角色实验"))
class ACrowdScaleExperiment : public AActor
{
	GENERATED_BODY()

public:
	/** 创建群体表现组件和观测镜头。 */
	ACrowdScaleExperiment();

	/** 创建目标、Mass 实体与动画实例。 */
	virtual void BeginPlay() override;

	/** 批量推进实验行为与采样。 */
	virtual void Tick(float DeltaSeconds) override;

	/** 释放本实验创建的 Mass 实体。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 初始化蒙皮实例的动画轨道提供器。 */
	bool PrepareAnimation();
	/** 按固定采样率生成一段动画的共享骨骼姿势。 */
	bool BakeClip(const UAnimSequence& Clip);
	/** 按实验类型批量创建实体并绑定蒙皮实例。 */
	bool SpawnPopulation(FMassEntityManager& Manager);
	/** 收集具有可用长度的场景样条，并为均匀分配行人累加长度。 */
	bool PreparePedestrianPaths();
	/** 按当前相位沿场景样条定位行人的位置和朝向。 */
	void EvaluatePedestrianPath(const FCrowdExperimentRoute& Route, FCrowdExperimentPose& Pose) const;
	/** 在怪物场地中生成分散的真实承伤目标。 */
	bool SpawnTargets();
	/** 分块更新沿闭合路线步行的行人。 */
	void UpdatePedestrians(FMassExecutionContext& Context, float DeltaSeconds);
	/** 分块更新索敌、追击和攻击。 */
	void UpdateMonsters(FMassExecutionContext& Context, float DeltaSeconds);
	/** 返回感知距离内最近的存活敌人。 */
	int32 FindNearestTarget(const FVector& Position) const;
	/** 必要时切换实例动画，攻击从动作起点开始播放。 */
	void PlayClip(FCrowdExperimentPose& Pose, int32 Clip, float PositionS = 0.00f);
	/** 将动作进度映射到当前应使用的共享轨道。 */
	int32 ResolveTrack(const FCrowdExperimentPose& Pose) const;
	/** 动作进入新采样帧时更新实例的骨骼姿势。 */
	void UpdateAnimation(FCrowdExperimentPose& Pose);
	/** 将实体位姿同步到该角色唯一的蒙皮实例。 */
	void UpdateInstance(const FCrowdExperimentPose& Pose);
	/** 建立远处实例并接续实体当前动作的进度。 */
	bool AddFarInstance(FCrowdExperimentPose& Pose);
	/** 提交远景材质使用的动作编号和播放相位。 */
	void SetFarAnimation(FCrowdExperimentPose& Pose);
	/** 依据实际镜头距离切换显示，并同步有变化的动画或位姿。 */
	void UpdateRepresentation(FCrowdExperimentPose& Pose, bool bTransformChanged);
	/** 判断该编号是否对应一个存活目标。 */
	bool IsTargetAlive(int32 Index) const;
	/** 汇总本轮实际完成的行为及计时。 */
	void WriteResult();
	/** 在窗口和日志中显示可复核的当前实验数据。 */
	void ShowStatus();
	/** 读取试玩玩家的镜头，或实验固定镜头的位置。 */
	FVector GetRepresentationViewLocation() const;

	/** 实验使用的角色行为。 */
	UPROPERTY(EditAnywhere, Category = "实验", meta = (DisplayName = "实验类型"))
	ECrowdExperimentMode Mode = ECrowdExperimentMode::Pedestrians;

	/** 要生成的 Mass 实体和蒙皮实例数。 */
	UPROPERTY(EditAnywhere, Category = "实验", meta = (DisplayName = "角色数量", ClampMin = "1", ClampMax = "8192"))
	int32 Population = 2048;

	/** 试玩模式采用紧凑布置和玩家镜头，供玩家自由走动观察。 */
	UPROPERTY(EditAnywhere, Category = "实验", meta = (DisplayName = "可游玩预览"))
	bool bInteractivePreview = false;

	/** 行人使用的场景路线，读取每个 Actor 的样条组件。 */
	UPROPERTY(EditAnywhere, Category = "实验", meta = (DisplayName = "行人样条路线",
		EditCondition = "Mode == ECrowdExperimentMode::Pedestrians", EditConditionHides))
	TArray<TObjectPtr<AActor>> PedestrianPathActors;

	/** 所有实例共享的角色骨骼网格。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "角色网格"))
	TObjectPtr<USkeletalMesh> CharacterMesh;

	/** 带有简化骨骼网格 LOD 的行人资产，供混合版本使用。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "分级行人蒙皮网格",
		EditCondition = "Mode == ECrowdExperimentMode::Pedestrians", EditConditionHides))
	TObjectPtr<USkeletalMesh> LodPedestrianMesh;

	/** 行人步行或怪物追击时播放的循环动画。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "移动动画"))
	TObjectPtr<UAnimSequence> MoveAnimation;

	/** 远处行人的简化静态网格及顶点动画材质。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "远景行人网格",
		EditCondition = "Mode == ECrowdExperimentMode::Pedestrians", EditConditionHides))
	TObjectPtr<UStaticMesh> FarPedestrianMesh;

	/** 从观测镜头到行人的切换距离，单位为米。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "远景切换距离（米）", ClampMin = "1.00",
		EditCondition = "Mode == ECrowdExperimentMode::Pedestrians", EditConditionHides))
	float FarPedestrianDistanceM = 176.00f;

	/** 远处怪物的静态网格和行走、待机、攻击顶点动画。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "远景怪物网格",
		EditCondition = "Mode == ECrowdExperimentMode::Monsters", EditConditionHides))
	TObjectPtr<UStaticMesh> FarMonsterMesh;

	/** 减面后重新烘焙的远景怪物网格，原网格供实验对照。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "简化远景怪物网格",
		EditCondition = "Mode == ECrowdExperimentMode::Monsters", EditConditionHides))
	TObjectPtr<UStaticMesh> SimplifiedFarMonsterMesh;

	/** 从观测镜头到怪物的切换距离，单位为米。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "远景怪物切换距离（米）", ClampMin = "1.00",
		EditCondition = "Mode == ECrowdExperimentMode::Monsters", EditConditionHides))
	float FarMonsterDistanceM = 176.00f;

	/** 等待和攻击冷却时播放的循环动画。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "待机动画", EditCondition = "Mode == ECrowdExperimentMode::Monsters", EditConditionHides))
	TObjectPtr<UAnimSequence> IdleAnimation;

	/** 怪物一次出手时播放的动画。 */
	UPROPERTY(EditAnywhere, Category = "外观", meta = (DisplayName = "攻击动画", EditCondition = "Mode == ECrowdExperimentMode::Monsters", EditConditionHides))
	TObjectPtr<UAnimSequence> AttackAnimation;

	/** 观测整组实验的镜头。 */
	UPROPERTY(VisibleAnywhere, Category = "外观", meta = (DisplayName = "观测镜头"))
	TObjectPtr<UCameraComponent> Overview;

	/** 使用同一组件批量渲染实验角色。 */
	UPROPERTY()
	TObjectPtr<UInstancedSkinnedMeshComponent> Instances;

	/** 批量绘制远处角色，保留组件原名以沿用关卡中已保存的配置。 */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FarPedestrianInstances;

	/** 此轮实验是否启用远景顶点动画。 */
	bool bUseFarRepresentation = false;

	/** 当前模式的远景初始距离和滞回边界，使用引擎厘米坐标的平方。 */
	double FarInitialDistanceSq = 0.0;
	/** 实例退出远景时与镜头的距离平方。 */
	double FarExitDistanceSq = 0.0;
	/** 实例进入远景时与镜头的距离平方。 */
	double FarEnterDistanceSq = 0.0;
	/** 本帧供全部实体共用的观测镜头位置，使用引擎厘米坐标。 */
	FVector RepresentationViewLocation = FVector::ZeroVector;
	/** 镜头移动时，静止实体也要重新检查显示距离。 */
	bool bRepresentationViewMoved = false;

	/** 当前关卡本轮采用的行人样条。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineComponent>> PedestrianPaths;
	/** 每条有效样条在分配区间内的末端距离，使用引擎厘米。 */
	TArray<double> PedestrianPathEndsCm;

	/** 是否使用前一次混合配置进行对照取样。 */
	bool bOriginalHybrid = false;

	/** 将共享骨骼姿势提交给实例化蒙皮渲染器。 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimRuntimeTransformProviderData> AnimationProvider;

	/** 每段动画的逐帧姿势，以及用于循环或截断的时长。 */
	struct FCachedClip
	{
		/** 此动画采样帧对应的姿势轨道。 */
		TArray<int32> Tracks;
		/** 动画原始时长，单位为秒。 */
		float LengthS = 0.00f;
	};
	/** 移动、待机与攻击的共享姿势缓存。 */
	TArray<FCachedClip> CachedClips;

	/** 本组怪物的候选敌对目标。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ACrowdExperimentTarget>> Targets;

	/** 本 Actor 持有的实体句柄，以及只包含本组实体的查询范围。 */
	TArray<FMassEntityHandle> Entities;
	/** 预先计算的实体块范围，整个实验期间保持稳定。 */
	FMassArchetypeEntityCollection EntityCollection;
	/** 用于读取和修改位姿及当前行为分片。 */
	FMassEntityQuery Query;

	/** 预热结束后的真实帧间隔采样，单位毫秒。 */
	TArray<double> FrameMs;
	/** 预热结束后的 Mass 更新和实例提交耗时，单位毫秒。 */
	TArray<double> BatchMs;
	/** 已生成后的真实开始时间。 */
	double StartTime = 0.0;
	/** 上一次 Tick 的真实时间。 */
	double LastFrameTime = 0.0;
	/** 下次刷新的运行统计时间。 */
	double NextStatusTime = 0.0;
	/** 实验所有目标的初始总生命。 */
	double InitialHealth = 0.0;
	/** 全程测得的最大偏离路线距离，单位米。 */
	double MaxRouteErrorM = 0.0;
	/** 至少移动过一次的角色数。 */
	int32 MovedCount = 0;
	/** 至少锁定过一次敌人的怪物数。 */
	int32 AcquiredCount = 0;
	/** 至少造成过一次真实伤害的怪物数。 */
	int32 AttackersWithHit = 0;
	/** 开始攻击的累计次数。 */
	int32 AttackCount = 0;
	/** 引擎承伤事件成功扣血的累计次数。 */
	int32 HitCount = 0;
	/** 远景中至少成功锁定过一次敌人的怪物数。 */
	int32 FarAcquiredCount = 0;
	/** 远景中至少对目标造成过一次真实伤害的怪物数。 */
	int32 FarAttackersWithHit = 0;
	/** 远景怪物实际命中并扣血的累计次数。 */
	int32 FarHitCount = 0;
	/** 远景怪物分别开始播放行走、待机、攻击的次数。 */
	int32 FarMonsterClipStarts[3] = {};
	/** 动画轨道和实例变换写入失败次数。 */
	int32 InstanceErrors = 0;
	/** 已成功切换实例的骨骼姿势次数。 */
	int32 AnimationFrameChanges = 0;
	/** 是否已写出本轮采样结果。 */
	bool bReported = false;
	/** 是否已将本地玩家切换到观测镜头。 */
	bool bViewReady = false;
};
