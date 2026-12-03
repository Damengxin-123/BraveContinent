#pragma once

#include "CoreMinimal.h"
#include "BCCharacterTypes.generated.h"

/** UI 和动画共同读取的实际运动状态，不等同于玩家请求。 */
UENUM(BlueprintType, meta=(DisplayName="角色运动状态"))
enum class EBCMotionState : uint8
{
	Idle UMETA(DisplayName="站立"),
	Walking UMETA(DisplayName="步行"),
	Running UMETA(DisplayName="跑步"),
	Sprinting UMETA(DisplayName="冲刺"),
	Falling UMETA(DisplayName="腾空"),
	/** 生命耗尽，运动和技能均停止。 */
	Dead UMETA(DisplayName="死亡")
};

/** 单个角色的只读展示快照；位置和速度使用米制。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色数据快照"))
struct BRAVECONTINENT_API FBCCharacterSnapshot
{
	GENERATED_BODY()
	/** 角色显示名称。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="角色名称"))
	FText CharacterName;
	/** 当前生命。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="当前生命"))
	float Health = 0.00f;
	/** 生命上限。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="生命上限"))
	float MaxHealth = 0.00f;
	/** 当前法力。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="当前法力"))
	float Mana = 0.00f;
	/** 法力上限。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="法力上限"))
	float MaxMana = 0.00f;
	/** 当前体力。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="当前体力"))
	float Stamina = 0.00f;
	/** 体力上限。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="体力上限"))
	float MaxStamina = 0.00f;
	/** 角色的水平实际速度，单位米每秒。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="实际速度", Units="m/s"))
	float SpeedMetersPerSecond = 0.00f;
	/** 当前步态允许的最大速度，单位米每秒。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="目标速度", Units="m/s"))
	float TargetSpeedMetersPerSecond = 0.00f;
	/** 世界位置，已由引擎厘米转换为米。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="世界位置", Units="m"))
	FVector PositionMeters = FVector::ZeroVector;
	/** 当前运动状态。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="运动状态"))
	EBCMotionState Motion = EBCMotionState::Idle;
	/** 是否因体力耗尽而等待恢复。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="体力耗尽"))
	bool bExhausted = false;
	/** 当前存活状态。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="是否存活"))
	bool bAlive = true;
	/** 由内容组件生成的简易数据展示。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="角色内容摘要"))
	FText ContentText;
	/** 当前攻击或施法状态。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="攻击摘要"))
	FText CombatText;
	/** 当前可用交互提示。 */
	UPROPERTY(BlueprintReadOnly, Category="角色数据", meta=(DisplayName="交互提示"))
	FText InteractionText;
};

/** C++ 消费者以句柄订阅快照，蓝图展示通过控件事件接收。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FBCSnapshotChanged, const FBCCharacterSnapshot&);
