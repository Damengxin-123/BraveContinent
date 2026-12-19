#pragma once

#include "LxAnimInstanceBase.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxAnimNode_ActionPlayer.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxAnimNode_EquipmentGrip.h"
#include "LxNativeMotionInstance.generated.h"

/** 不配置共享动画蓝图时，直接复用项目动作播放器、分层、堆栈和持械修正。 */
UCLASS(Transient, NotBlueprintable, DisplayName="默认运动动画实例")
class LXARPG_API ULxNativeMotionInstance final : public ULxAnimInstanceBase
{
	GENERATED_BODY()
public:
	/** 组装当前实例私有的原生节点，保留蓝图动画实例相同的通知通道。 */
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
private:
#if WITH_DEV_AUTOMATION_TESTS
	/** 仅允许播放回归用例核对实际节点状态。 */
	friend class FLxMotionPlaybackTest;
#endif
	friend struct FLxNativeMotionProxy;
	/** 基础步态播放器。 */
	UPROPERTY(Transient)
	FLxAnimNode_ActionPlayer Base;
	/** 技能或独占动作播放器。 */
	UPROPERTY(Transient)
	FLxAnimNode_ActionPlayer Action;
	/** 按骨骼分层或全身覆盖。 */
	UPROPERTY(Transient)
	FLxAnimNode_ActionLayer Layer;
	/** 上一动作向下一动作过渡。 */
	UPROPERTY(Transient)
	FLxAnimNode_ActionStack Stack;
	/** 沿用人形装备握持修正。 */
	UPROPERTY(Transient)
	FLxAnimNode_EquipmentGrip Grip;
};
