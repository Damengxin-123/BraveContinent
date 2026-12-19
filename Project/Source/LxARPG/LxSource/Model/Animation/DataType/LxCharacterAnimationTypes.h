#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxCharacterAnimationTypes.generated.h"

/**
 * 角色运动行为类型。
 * 只描述角色当前发生了什么行为，不直接绑定具体动画资源。
 */
UENUM(BlueprintType, meta=(DisplayName="角色运动类型"))
enum class ELxCharacterMotionType : uint8
{
	None UMETA(DisplayName="无"),
	Idle UMETA(DisplayName="闲置"),
	Move UMETA(DisplayName="低速移动"),
	Run UMETA(DisplayName="高速移动"),
	JumpStart UMETA(DisplayName="跳跃"),
	Airborne UMETA(DisplayName="滞空"),
	JumpEnd UMETA(DisplayName="跳跃结束"),
	Attack UMETA(DisplayName="近战攻击"),
	Skill UMETA(DisplayName="技能"),
	Hurt UMETA(DisplayName="受击"),
	Dead UMETA(DisplayName="倒地"),
	// 新类型追加到末尾，保留已有蓝图与动画资产的序列化数值。
	MediumMove UMETA(DisplayName="中速移动"),
	Alert UMETA(DisplayName="警惕"),
	RangedAttack UMETA(DisplayName="远程攻击"),
	Defend UMETA(DisplayName="防御"),
	/** 自由飞行基础运动，独立于技能动作通道。 */
	Flying UMETA(DisplayName="飞行"),
	/** 徒手交替出拳与向后闪避，追加以兼容已有资产。 */
	LeftPunch UMETA(DisplayName="左拳"),
	RightPunch UMETA(DisplayName="右拳"),
	Backstep UMETA(DisplayName="后撤闪避"),
	/** 在动作通道播放的消耗品使用动作。 */
	UseConsumable UMETA(DisplayName="使用消耗品"),
	/** 保持面向目标的左、右侧跳，追加以兼容旧动作编号。 */
	SideHopLeft UMETA(DisplayName="左侧跳闪避"),
	SideHopRight UMETA(DisplayName="右侧跳闪避"),
	/** 休息表现。 */
	Rest UMETA(DisplayName="休息"),
	/** 坐下表现。 */
	Seated UMETA(DisplayName="坐下"),
	/** 起身表现。 */
	GetUp UMETA(DisplayName="起身"),
	/** 击倒表现。 */
	KnockDown UMETA(DisplayName="击倒"),
	/** 击飞表现。 */
	Launched UMETA(DisplayName="击飞"),
	/** 眩晕表现。 */
	Stunned UMETA(DisplayName="眩晕"),
	/** 冰冻表现。 */
	Frozen UMETA(DisplayName="冰冻"),
	/** 出生表现。 */
	Birth UMETA(DisplayName="出生"),
	/** 复活表现。 */
	Revive UMETA(DisplayName="复活"),
	/** 采集表现。 */
	Gather UMETA(DisplayName="采集"),
	/** 挖矿表现。 */
	Mine UMETA(DisplayName="挖矿"),
	/** 伐木表现。 */
	Chop UMETA(DisplayName="伐木"),
	/** 下落表现。 */
	Fall UMETA(DisplayName="下落"),
	/** 骑乘表现。 */
	Ride UMETA(DisplayName="骑乘"),
	/** 驾驶表现。 */
	Drive UMETA(DisplayName="驾驶"),
	/** 瞄准表现。 */
	Aim UMETA(DisplayName="瞄准"),
	/** 战斗架势表现。 */
	CombatReady UMETA(DisplayName="战斗架势"),
	/** 蓄力表现。 */
	Charging UMETA(DisplayName="蓄力"),
	/** 持续施法表现。 */
	Sustaining UMETA(DisplayName="持续施法"),
	/** 拉弓表现。 */
	BowDraw UMETA(DisplayName="拉弓"),
	/** 举盾表现。 */
	ShieldRaised UMETA(DisplayName="举盾"),
	/** 施法表现。 */
	Casting UMETA(DisplayName="施法"),
	/** 单手持握表现。 */
	OneHand UMETA(DisplayName="单手持握"),
	/** 双手持握表现。 */
	TwoHand UMETA(DisplayName="双手持握")
};

namespace LxCharacterMotion
{
	/** 识别共用动作占用的后撤与左右侧跳。 */
	inline bool IsDodge(ELxCharacterMotionType Motion)
	{
		return Motion == ELxCharacterMotionType::Backstep || Motion == ELxCharacterMotionType::SideHopLeft ||
			Motion == ELxCharacterMotionType::SideHopRight;
	}

	/** 识别由上半身继续播放、同时允许下半身移动的攻击动作。 */
	inline bool IsAttack(ELxCharacterMotionType Motion)
	{
		return Motion == ELxCharacterMotionType::Attack || Motion == ELxCharacterMotionType::RangedAttack
			|| Motion == ELxCharacterMotionType::LeftPunch || Motion == ELxCharacterMotionType::RightPunch;
	}
}

/**
 * 角色运动信号。
 * 由外部行为组件主动发送给运动分析组件，携带行为类型和可选运动参数。
 */
USTRUCT(BlueprintType, meta=(DisplayName="角色运动信号"))
struct LXARPG_API FLxCharacterMotionSignal
{
	GENERATED_BODY()

	/** 当前动作对应的技能物品ID；无效表示通用动作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|动作", meta=(DisplayName="技能ID", Categories="物品.技能"))
	FGameplayTag SkillId;

	/** 由权威端生成的本次技能释放编号；基础动画和普通行为为空。 */
	UPROPERTY(BlueprintReadWrite, Category="角色动画|动作", meta=(DisplayName="技能释放编号"))
	FGuid CastId;

	/** 当前角色运动行为类型。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|运动信号", DisplayName="运动类型")
	ELxCharacterMotionType MotionType = ELxCharacterMotionType::None;

	/** 当前运动输入方向或行为方向。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|运动信号", DisplayName="运动方向")
	FVector MotionDirection = FVector::ZeroVector;

	/** 当前运动速度或外部希望动画参考的速度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|运动信号", DisplayName="运动速度")
	float MotionSpeed = 0.0f;

	/** 旧式武器与格挡请求携带的专用蒙太奇，仅供内部动画解析。 */
	UPROPERTY()
	TObjectPtr<class UAnimMontage> Montage;
	/** 权威端已经计算最终倍率，客户端只用该值驱动动作。 */
	UPROPERTY()
	bool bResolvedRate = false;

	/** 由服务器取样的动作起始时刻，负值表示本地生成。 */
	UPROPERTY()
	float StartSeconds = -1.00f;

	/** 当前运动信号是否希望保持循环表现。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|运动信号", DisplayName="是否循环")
	bool bLoop = true;
};

/**
 * 角色动画播放信号。
 * 由动画处理组件生成，动画实例只消费该信号并驱动蓝图播放。
 */
USTRUCT(BlueprintType, meta=(DisplayName="角色动画播放信号"))
struct LXARPG_API FLxCharacterAnimationSignal
{
	GENERATED_BODY()

	/** 当前动作对应的技能物品ID；无效表示通用动作。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|动作", meta=(DisplayName="技能ID", Categories="物品.技能"))
	FGameplayTag SkillId;

	/** 保留运动信号中的释放编号，通知回传时必须使用播放时的编号。 */
	UPROPERTY(BlueprintReadWrite, Category="角色动画|动作", meta=(DisplayName="技能释放编号"))
	FGuid CastId;

	/** 当前需要播放的动画类型。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|动画信号", DisplayName="动画类型")
	ELxCharacterMotionType AnimationType = ELxCharacterMotionType::None;

	/** 当前动画播放速率。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|动画信号", DisplayName="播放速率")
	float PlayRate = 1.0f;

	/** 当前动画是否循环播放。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色动画|动画信号", DisplayName="是否循环")
	bool bLoop = true;

	/** 保持当前技能动作姿势，只停止动作播放器推进，基础移动和骨骼刷新继续执行。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|动画信号", DisplayName="保持技能动作姿势")
	bool bHoldPose = false;
};

/** 动画蓝图收集的单次通知，携带产生通知的播放来源，而非接收时的当前动作。 */
USTRUCT(BlueprintType, meta=(DisplayName="角色动画通知"))
struct LXARPG_API FLxCharacterAnimationEvent
{
	GENERATED_BODY()

	/** 通知语义；技能释放触发实际行为，技能结束解除本次动画占用。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|通知", meta=(DisplayName="通知名称"))
	FName NotifyName;

	/** 产生通知时的技能物品标签。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|通知", meta=(DisplayName="技能ID"))
	FGameplayTag SkillId;

	/** 产生通知的释放编号，用于拒绝取消后、过期和其他播放实例的通知。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|通知", meta=(DisplayName="技能释放编号"))
	FGuid CastId;

	/** 产生通知的运动实例，也用于没有施法编号的基础步态。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|通知", meta=(DisplayName="运动实例编号"))
	FGuid MotionId;
	/** 基础动画通知不能执行技能。 */
	UPROPERTY(BlueprintReadOnly, Category="角色动画|通知", meta=(DisplayName="是否动作通道"))
	bool bActionChannel = false;

	/** 提供统一的技能执行通知名称。 */
	static FName ReleaseName() { return TEXT("技能释放"); }
	/** 提供统一的技能动画结束通知名称。 */
	static FName FinishName() { return TEXT("技能结束"); }
};

/** 模块之间逐层传递动画通知，仅供原生代码绑定。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxCharacterAnimationEvent, const FLxCharacterAnimationEvent&);
