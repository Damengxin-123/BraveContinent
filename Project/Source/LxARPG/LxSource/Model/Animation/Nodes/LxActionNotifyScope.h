#pragma once

#include "Animation/BlendSpace.h"
#include "Animation/AnimNodeMessages.h"
#include "Animation/AnimInstanceProxy.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"

class ULxMotionSet;
class UAnimSequence;
struct FLxAnimNode_ActionPlayer;

/** 为序列、合成和混合空间通知保存原始播放身份。 */
class FLxActionEventContext : public UE::Anim::IAnimNotifyEventContextDataInterface
{
	DECLARE_NOTIFY_CONTEXT_INTERFACE(FLxActionEventContext)
public:
	/** 复制动作播放器在游戏线程取得的身份快照。 */
	explicit FLxActionEventContext(const FLxCharacterAnimationEvent& InEvent) : Event(InEvent) {}
	/** 不随动画实例当前信号改变的通知来源。 */
	FLxCharacterAnimationEvent Event;
};

/** 将动作身份写入原生资产播放器的通知上下文。 */
class FLxActionEventScope : public UE::Anim::IGraphMessage
{
	DECLARE_ANIMGRAPH_MESSAGE(FLxActionEventScope)
public:
	/** 保存当前动作的播放身份。 */
	explicit FLxActionEventScope(const FLxCharacterAnimationEvent& InEvent) : Event(InEvent) {}
	/** 每个通知持有独立的身份快照。 */
	virtual TUniquePtr<const UE::Anim::IAnimNotifyEventContextDataInterface> MakeUniqueEventContextData() const override;
private:
	/** 本作用域内播放器的通知来源。 */
	FLxCharacterAnimationEvent Event;
};

/** 标记来自关闭通知的动作播放器的事件，按播放来源过滤而不修改资源。 */
class FLxDisabledActionNotifyContext : public UE::Anim::IAnimNotifyEventContextDataInterface
{
	DECLARE_NOTIFY_CONTEXT_INTERFACE(FLxDisabledActionNotifyContext)
};

/** 把当前节点的通知开关传入原生播放器生成的事件上下文。 */
class FLxActionNotifyScope : public UE::Anim::IGraphMessage
{
	DECLARE_ANIMGRAPH_MESSAGE(FLxActionNotifyScope)
public:
	/** 为通知创建关闭标记，仅对本作用域内的播放器生效。 */
	virtual TUniquePtr<const UE::Anim::IAnimNotifyEventContextDataInterface> MakeUniqueEventContextData() const override;
};

/** 在游戏线程分发通知前移除被动作节点禁用的事件。 */
struct FLxActionAnimInstanceProxy : public FAnimInstanceProxy
{
	/** 每帧清空实际被动画图更新的播放器记录。 */
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	/** 记录最终动作链路选择的播放器，用实际播放进度判断结束。 */
	void RegisterActionPlayer(FLxAnimNode_ActionPlayer* Player) { UpdatedPlayers.AddUnique(Player); }
	/** 使用原生代理初始化全部动画运行状态。 */
	explicit FLxActionAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
	/** 过滤单次与状态通知，已有状态的结束清理由引擎继续执行。 */
	virtual void PostUpdate(UAnimInstance* Instance) const override;
private:
	/** 在共享动作图求值之后叠加腿部踏步和胸椎瞄准。 */
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;
	/** 在游戏线程采样运动、施法与瞄准，求值线程只消费快照。 */
	void UpdateMotionPose(UAnimInstance* Instance, float DeltaSeconds);
	/** 按原动画相位修正人类的重心、手臂及持械姿势。 */
	void ApplyHumanPose(FPoseContext& Output);
	/** 仅新建人类冒险者使用。 */
	bool bHuman = false;
	/** 女性采用较窄的摆臂和较轻的重心转移。 */
	bool bFemale = false;
	/** 当前基础移动。 */
	ELxCharacterMotionType BasePose = ELxCharacterMotionType::None;
	/** 当前战斗动作。 */
	ELxCharacterMotionType ActionPose = ELxCharacterMotionType::None;
	/** 是否使用长柄双手持握。 */
	bool bLongGrip = false;
	/** 主手为法杖。 */
	bool bStaff = false;
	/** 主手持械混合。 */
	float Carry = 0.f;
	/** 举盾混合。 */
	float Block = 0.f;
	/** 战斗姿势下盾牌已安装到手上。 */
	bool bShieldMounted = false;
	/** 沿握柄连续传输掌心方向，避免手腕在奇异点翻面。 */
	TOptional<FQuat> LastGrip[2];
	/** 本次动画采样时间间隔（秒）。 */
	float PoseDelta = 0.f;
	/** 指向准星混合。 */
	float Point = 0.f;
	/** 角色空间的瞄准偏航。 */
	float AimYaw = 0.f;
	/** 武器纵轴在右手骨骼中的朝向。 */
	FVector GripAxis = FVector::UpVector;
	/** 右掌与握柄接触位置（米）。 */
	FVector Palm = FVector::ZeroVector;
	/** 动画线程只访问骨骼名副本，不读取角色或配置。 */
	TArray<FName> SpineBones;
	/** 当前骨盆名称快照。 */
	FName PelvisName;
	/** 姿态层混出期间也保留资源。 */
	virtual void AddReferencedObjects(UAnimInstance* Instance, FReferenceCollector& Collector) override;
	/** 在游戏线程准备姿态层、瞄准角度与混合空间采样。 */
	void UpdateOverlay(UAnimInstance* Instance, float DeltaSeconds, const FRotator& Aim);
	/** 合成叠加或普通的上身姿态，不发送技能事件。 */
	void ApplyOverlay(FPoseContext& Output);
	/** 有效姿态或正在淡出的上一份资源。 */
	TObjectPtr<UAnimationAsset> Overlay;
	/** 复用混合空间样本缓存。 */
	TArray<FBlendSampleData> OverlaySamples;
	/** 姿态开始骨骼。 */
	FName OverlayBranch;
	/** 区分局部空间、网格旋转叠加和普通姿势。 */
	EAdditiveAnimationType OverlayType = AAT_None;
	/** 游戏线程获得的姿态权重。 */
	float OverlayAlpha = 0.00f;
	/** 姿态混出时长（秒）。 */
	float OverlayOut = 0.00f;
	/** 姿态播放位置（秒）。 */
	float OverlayTime = 0.00f;
	/** 上一次混合空间查找的三角形。 */
	int32 OverlayTriangle = INDEX_NONE;
	/** 当前动作集只用作游戏线程的变更检测。 */
	const ULxMotionSet* MotionSet = nullptr;
	/** 当前正在播放的转身序列，由动作集强引用。 */
	const UAnimSequence* Turn = nullptr;
	/** 当前踏步采样时间（秒）。 */
	float TurnTime = 0.0f;
	/** 单次九十度踏步剩余可吸收的旋转量。 */
	float StepDegreesLeft = 0.0f;
	/** 单次踏步方向，左负右正。 */
	float StepSign = 1.0f;
	/** 上一帧的角色水平朝向。 */
	float PreviousYaw = 0.0f;
	/** 角色胶囊已经旋转、脚步尚未完成的角度。 */
	float PendingYaw = 0.0f;
	/** 上身连续瞄准俯仰角。 */
	float AimPitch = 0.0f;
	/** 角色右向在网格局部空间中的方向。 */
	FVector MeshRight = FVector::RightVector;
	/** 仅在所属动画图更新任务内写入，主线程完成任务后读取。 */
	TArray<FLxAnimNode_ActionPlayer*> UpdatedPlayers;
};
