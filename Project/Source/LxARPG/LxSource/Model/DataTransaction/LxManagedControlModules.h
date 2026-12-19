#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIMovementConfig.h"
#include "LxCharacterFlightTypes.h"
#include "LxManagedControlModules.generated.h"

class ULxCharacterMovementControlComponent;
class ULxCharacterDataTransactionComponent;
class ACharacter;
class ALxSceneSpawner;

/** 移动模块通过拥有者获取角色和事务，不持有动画组件。 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, DisplayName="移动控制模块基类")
class LXARPG_API ULxManagedControlBase : public UObject
{
	GENERATED_BODY()
public:
	/** 允许移动参数通过组件的注册子对象列表复制。 */
	virtual bool IsSupportedForNetworking() const override { return true; }
	/** 返回所属角色所在的世界。 */
	virtual UWorld* GetWorld() const override;
protected:
	/** 移动控制组件。 */
	ULxCharacterMovementControlComponent* Manager() const;
	/** 当前宿主。 */
	AActor* GetOwner() const;
	/** 物理移动对应的角色。 */
	ACharacter* GetCharacterOwner() const;
	/** 跨模块的事务接口。 */
	ULxCharacterDataTransactionComponent* Transaction() const;
};
/** 运动档位、区域修正、冲刺及导航代理尺寸。 */
UCLASS(EditInlineNew, DefaultToInstanced, meta=(DisplayName="角色基础运动模块"))
class LXARPG_API ULxManagedLocomotionModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
	friend class ULxCharacterMovementControlComponent;
	friend class ULxCharacterDataTransactionComponent;
public:
	/** 读取体型并计算初始速度。 */
	void Initialize();
	/** 追踪缩放与环境变化。 */
	void Advance(float DeltaTime);
	/** 依据新属性和行为状态更新移动执行器。 */
	void ApplySpeed() const;
	/** 根据控制器朝向执行二维移动输入。 */
	void HandleMoveInput(const FVector2D& InMoveValue);

	/** 依据实际水平速度选择动画档位。 */
	ELxCharacterMotionType ResolveGroundMotionType(float HorizontalSpeed) const;
	/** 玩家与AI共用的速度档位，最终速度仍叠加角色属性和Buff。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_SprintRequested, Category="角色|运动|移动速度", meta=(DisplayName="移动速度配置"))
	FLxAIMovementConfig MovementConfig;

	/** 校验并更新共用速度配置，立即刷新最大移动速度。 */
	bool SetMovementConfig(const FLxAIMovementConfig& InConfig);
	/** 按当前请求档位从本组件配置获取倍率。 */
	float GetMovementSpeedMultiplier() const;
	/** 获取不含移动速度加成的高速档基准值，单位米每秒。 */
	float GetHighSpeedThreshold() const;
	/** 按住时请求中速，松开时恢复低速；本地即时响应并同步服务端。 */
	void SetSprintRequested(bool bRequested);
	/** 查询当前是否按住冲刺。 */
	bool IsSprintRequested() const { return bSprintRequested; }
	/** 复制冲刺状态供远端动画和移动速度计算使用。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 重新计算角色运行时网格体与胶囊体尺寸，并将胶囊体尺寸同步到导航代理。 */
	void RefreshRuntimeBodyNavigation();

	/** 获取当前骨骼网格体的世界空间包围盒尺寸。 */
	FVector GetRuntimeMeshBoundsSize() const { return RuntimeMeshBoundsSize; }

	/** 获取当前用于寻路的缩放后导航代理半径。 */
	float GetRuntimeNavigationAgentRadius() const { return RuntimeNavigationAgentRadius; }

	/** 获取当前用于寻路的缩放后导航代理高度。 */
	float GetRuntimeNavigationAgentHeight() const { return RuntimeNavigationAgentHeight; }
private:
	/** 根据行为树或玩家冲刺状态选择速度档位。 */
	ELxCharacterMotionType GetRequestedMovementGait() const;
	/** 重新计算属性速度，随后更新运动信号。 */
	void RefreshMovementSettings();
	/** 速度配置或冲刺复制到达后刷新本机速度和动画。 */
	UFUNCTION(Category="角色|运动|网络", meta=(DisplayName="同步冲刺状态"))
	void OnRep_SprintRequested();
	/** 当前冲刺输入状态，退出控制和死亡时清理。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_SprintRequested)
	bool bSprintRequested = false;
	/** 沿用当前关卡管理器中的城内范围缓存。 */
	TWeakObjectPtr<ALxSceneSpawner> PatrolRegion;
	/** 定期核对角色所在区域和局部天气。 */
	float TerrainEffectsCheckRemaining = 0.00f;
	/** 佩戴巡行指环且在野外时为真。 */
	bool bPatrolSpeedActive = false;
	/** 未服御寒药剂时，强降雪降低地面步速。 */
	bool bSevereSnowSlow = false;
	/** 当前骨骼网格体的世界空间包围盒完整尺寸。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="角色|运动|体型导航", DisplayName="运行时网格体尺寸",
		meta=(AllowPrivateAccess="true"))
	FVector RuntimeMeshBoundsSize = FVector::ZeroVector;

	/** 当前缩放后胶囊体对应的导航代理半径。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="角色|运动|体型导航", DisplayName="运行时导航代理半径",
		meta=(Units="m"))
	float RuntimeNavigationAgentRadius = 0.0f;

	/** 当前缩放后胶囊体对应的导航代理完整高度。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="角色|运动|体型导航", DisplayName="运行时导航代理高度",
		meta=(Units="m"))
	float RuntimeNavigationAgentHeight = 0.0f;

	/** 上一次完成导航尺寸同步时的角色整体缩放。 */
	FVector LastNavigationOwnerScale = FVector::ZeroVector;
};

/** 由运行时来源持有飞行，结束时恢复原移动参数。 */
UCLASS(meta=(DisplayName="角色飞行控制模块"))
class LXARPG_API ULxManagedFlightModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
	friend class ULxCharacterMovementControlComponent;
	friend class ULxCharacterDataTransactionComponent;
public:
	/** 查询飞行开关。 */
	bool IsFlying() const { return FlightState.bActive; }
	/** 复制服务端飞行配置及状态。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 服务端开始飞行，同来源重复请求保持幂等，不抢占其他来源。 */
	bool StartFlight(const FLxCharacterFlightConfig& Config, UObject* Source);
	/** 停止指定来源的飞行，空来源表示强制清理。 */
	void StopFlight(UObject* Source = nullptr);
	/** 处理来源失效、死亡以及外部移动模式切换。 */
	void TickModule();
	/** 应用服务端或复制到达的状态并保存、恢复原运动参数。 */
	void ApplyState(const FLxCharacterFlightState& State);
	/** 查询当前飞行是否由指定对象拥有。 */
	bool IsOwnedBy(const UObject* Source) const;
	/** 结束角色生命周期时恢复参数并解除来源。 */
	void ShutdownModule();
private:
	/** 当前飞行来源和参数的同步状态。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_FlightState)
	FLxCharacterFlightState FlightState;
	/** 在客户端应用和恢复飞行参数。 */
	UFUNCTION()
	void OnRep_FlightState();
	/** 弱引用不会延长技能流程的生命周期。 */
	TWeakObjectPtr<UObject> FlightSource;
	/** 当前是否已经应用飞行参数。 */
	bool bApplied = false;
	/** 进入飞行前的引擎最大飞行速度，内部使用厘米每秒。 */
	float SavedFlySpeed = 0.00f;
	/** 进入飞行前的引擎加速度，内部使用厘米每平方秒。 */
	float SavedAcceleration = 0.00f;
	/** 进入飞行前的引擎飞行制动，内部使用厘米每平方秒。 */
	float SavedBraking = 0.00f;
};

/** 跳跃与空中控制模块。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="跳跃与空中控制模块")
class LXARPG_API ULxManagedAirControlModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
public:
	/** 执行跳跃按下或释放输入。 */
	void HandleJumpInput(bool bPressed);

	/** 推进离地识别窗口。 */
	void Advance(float Seconds);
	/** 地面起跳只消费一次，飞行不触发跳跃动作。 */
	bool ConsumeJump();
private:
	/** 跳跃输入发出后等待角色真正离地的最长时间。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|采样", DisplayName="跳跃起步识别时间",
		meta=(ClampMin="0.0", Units="s"))
	float JumpStartRecognitionDuration = 0.25f;
	/** 跳跃输入后剩余的起步识别时间，用于区分主动跳跃和从高处自然下落。 */
	float PendingJumpStartRemaining = 0.0f;
};

/** 朝向控制模块。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="朝向控制模块")
class LXARPG_API ULxManagedFacingModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
public:
	/** 执行玩家视角输入。 */
	void HandleLookInput(const FVector2D& InLookValue);
	/** 增加朝向控制请求；存在请求时移动输入不再改变角色朝向。 */
	void AddFacingControlRequest();

	/** 释放朝向控制请求；最后一个请求释放后延迟恢复自由朝向。 */
	void RemoveFacingControlRequest(float InHoldDuration = -1.0f);

	/** 刷新一次没有长期引用的战斗朝向保持时间。 */
	void RefreshFacingControl(float InHoldDuration = -1.0f);

	/** 更新当前需要角色朝向的世界方向。 */
	void SetDesiredFacingDirection(FVector InWorldDirection);

	/** 玩家攻击读取屏幕中心的水平朝向，非玩家保留自身出招方向。 */
	FVector GetAttackFacingDirection() const;

	/** 判断当前是否由行为系统控制角色朝向。 */
	bool IsFacingControlActive() const;

	/** 增加移动转向锁，保留给不需要强制朝向的行为约束使用。 */
	void AddMoveRotationLock();

	/** 移除移动转向锁。 */
	void RemoveMoveRotationLock();

	/** 判断移动输入当前是否允许旋转角色。 */
	bool CanRotateByMoveInput() const;

	/** 每帧更新 AI 朝向所有权和当前视角。 */
	void Advance(float DeltaTime);
	/** 卸载时恢复 AI 原始旋转设置并清理控制请求。 */
	void Shutdown();
	/** 攻击开始和结束时立即对齐。 */
	void OnAttackChanged(bool bAttacking);
	/** 根据移动输入方向更新自由移动朝向。 */
	void UpdateMoveFacing(const FVector& InMoveDirection, float DeltaTime);
private:
	/** 缓存拥有者。 */
	void CacheOwnerCharacter();
	/** 查询运动系统发布的标签。 */
	bool HasBehaviorState(FGameplayTag Tag) const;
	/** 通知表现系统朝向控制是否激活。 */
	void SetBehaviorStateActive(FGameplayTag Tag, bool bActive);
	/** 当前持有者。 */
	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;
	/** 当前动作是否限制移动转向。 */
	bool bAttackMotionActive = false;
	/** 更新当前行为控制的角色朝向。 */
	void UpdateFacingControl(float DeltaTime);

	/** AI由行为组件独占旋转，暂停引擎自动转向；离开AI控制时恢复原设置。 */
	void UpdateAIRotationOwnership();
	/** 普通移动输入驱动角色转向的插值速度。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|朝向", DisplayName="移动转向速度",
		meta=(ClampMin="0.0"))
	float MoveTurnSpeed = 5.0f;

	/** 战斗、瞄准和技能状态驱动角色转向的插值速度。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|朝向", DisplayName="行为朝向速度",
		meta=(ClampMin="0.0"))
	float BehaviorFacingTurnSpeed = 12.0f;

	/** 最后一个朝向请求结束后继续保持战斗朝向的时间。 */
	UPROPERTY(EditAnywhere, Category="角色|行为控制|朝向", DisplayName="战斗朝向保持时间",
		meta=(ClampMin="0.0", Units="s"))
	float DefaultFacingControlHoldDuration = 0.45f;
	/** 移动转向锁计数。 */
	int32 MoveRotationLockCount = 0;

	/** 当前朝向控制请求计数。 */
	int32 FacingControlRequestCount = 0;

	/** 所有朝向请求释放后剩余的保持时间。 */
	float FacingControlHoldRemaining = 0.0f;

	/** 当前期望角色朝向的世界方向。 */
	FVector DesiredFacingDirection = FVector::ZeroVector;

	/** 是否已经接管当前AI角色的旋转。 */
	bool bOwnsAIRotation = false;
	/** 接管前角色是否跟随控制器偏航，交还控制时恢复。 */
	bool bSavedUseControllerRotationYaw = false;
	/** 接管前移动组件是否自动朝移动方向转身。 */
	bool bSavedOrientRotationToMovement = false;
	/** 接管前移动组件是否自动朝控制器方向转身。 */
	bool bSavedUseControllerDesiredRotation = false;
};

/** 导航移动模块。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="导航移动模块")
class LXARPG_API ULxManagedNavigationModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
public:
	/** 通过 AI 控制器寻路到目标角色，可按双方中心距离判断到达。 */
	bool RequestMoveToActor(AActor* InTargetActor, float InAcceptanceRadius,
		bool bIncludeCollisionRadii = true);

	/** 通过AI控制器请求寻路移动到世界位置。 */
	bool RequestMoveToLocation(FVector InTargetLocation, float InAcceptanceRadius);

	/** 沿人工设置的路线直接前往目标点，不要求路径点位于导航网格。 */
	bool RequestMoveToLocationDirect(FVector InTargetLocation, float InAcceptanceRadius);

	/** 停止玩家或AI当前正在执行的移动。 */
	void StopActiveMovement();

	/** 判断AI路径跟随当前是否仍在移动。 */
	bool IsNavigationMoving() const;
};

/** 特殊位移模块。 */
UCLASS(EditInlineNew, DefaultToInstanced, DisplayName="特殊位移模块")
class LXARPG_API ULxManagedDisplacementModule final : public ULxManagedControlBase
{
	GENERATED_BODY()
public:
	/** 实际移动能力和现有位移源共同决定可否接收动画根运动。 */
	bool AllowsAnimationRoot() const;
	/** 按移动限制提交闪避根运动。 */
	bool Move(FVector Direction, FVector Facing, float Seconds, float Meters, bool bSide);
	/** 回收本次位移和朝向请求。 */
	void Stop();
	/** 在服务端施加以米每秒表示的击退速度。 */
	bool Launch(FVector Velocity, bool bOverrideXY, bool bOverrideZ);
	/** 处理休息时的胶囊碰撞。 */
	void SetSeated(bool bActive);
	/** 按座位和角色网格对齐位置。 */
	void AlignRestSeat(class ALxRestSeat* Seat);
	/** 恢复安全站立位置。 */
	void RestoreStanding(const FTransform& StandingTransform);
private:
	/** 缓存原始碰撞状态。 */
	TOptional<ECollisionEnabled::Type> StandingCollision;
	/** 当前运动源编号。 */
	uint16 RootId = 0;
	/** 本次位移占有的朝向。 */
	bool bFacing = false;
};
