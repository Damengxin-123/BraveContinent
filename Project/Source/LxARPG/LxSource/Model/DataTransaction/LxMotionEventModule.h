#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionProfile.h"
#include "LxMotionEventModule.generated.h"

class ULxCharacterMovementManagementComponent;

/** 可靠广播与持续复制共用一份动作状态，补齐中途加入和重新进入相关范围的角色。 */
USTRUCT()
struct FLxMotionSync
{
	GENERATED_BODY()
	/** 原始动作及服务端结算的倍率和开始时间。 */
	UPROPERTY()
	FLxCharacterMotionSignal Signal;
	/** 同一角色动作、保持、恢复、结束共享递增编号。 */
	UPROPERTY()
	uint32 Revision = 0;
	/** 非负时锁住指定的归一化姿势。 */
	UPROPERTY()
	float HeldPosition = -1.00f;
};

/** 从动画原始时间轴读取的单次业务标记。 */
struct FLxMotionMarker
{
	/** 原始动画时间（秒），不受外部播放倍率影响。 */
	float Seconds = 0.00f;
	/** 动画通知的语义。 */
	FName Name;
};

/** 接收实际播放器事件，缺少求值时由权威端按相同动画标记推进。 */
UCLASS(DefaultToInstanced, EditInlineNew, DisplayName="运动事件模块")
class LXARPG_API ULxMotionEventModule final : public UObject
{
	GENERATED_BODY()
public:
	/** 只在换动作或资源时建立事件时间轴。 */
	void Observe(const FLxMotionPlayback& Plan);
	/** 按通道、状态编号和施法编号验证通知后分发。 */
	void Submit(const FLxCharacterAnimationEvent& Event);
	/** 服务端无姿势刷新或专服时推进事件，缺失释放标记不会生成技能。 */
	void Advance(float Seconds);
	/** 查询真实播放进度或无渲染时的时钟进度。 */
	float Progress() const;
	/** 回收当前动作的全部事件。 */
	void Reset();
private:
	/** 读取宿主。 */
	ULxCharacterMovementManagementComponent* Owner() const;
	/** 只识别项目的技能、近战窗口与格挡事件。 */
	bool IsGameplayMarker(FName Name) const;
	/** 展开序列与组合动画的原生通知。 */
	void Collect(const class UAnimSequenceBase* Sequence, float Offset, float TimeScale, float From, float To, int32 Depth);
	/** 自动补齐仅服务端缺失的动画通知。 */
	void Emit(FName Name);
	/** 正在处理的状态编号。 */
	FGuid Id;
	/** 当前资源仅用于检测同一编号下的资源切换。 */
	TWeakObjectPtr<UAnimationAsset> Asset;
	/** 当前技能自定义释放通知。 */
	FName Release;
	/** 已消费的单次业务通知。 */
	TSet<FName> Consumed;
	/** 当前动作的时间轴标记。 */
	TArray<FLxMotionMarker> Markers;
	/** 下一个待到达的时间轴位置。 */
	int32 Next = 0;
	/** 无求值时按动作速率累计的动画时间（秒）。 */
	float Clock = 0.00f;
	/** 上次收到有效动作求值后的等待时间（秒）。 */
	float Missing = 0.00f;
	/** 上次处理的动画实例求值序号。 */
	uint32 Evaluation = 0;
	/** 持续时间为零时使用的实际经过时间（秒）。 */
	float Elapsed = 0.00f;
	/** 是否已打开近战通知窗口，可支持同次动作的多个独立窗口。 */
	bool bWindowOpen = false;
	/** 当前动作是否已完整结束。 */
	bool bFinished = false;
};
