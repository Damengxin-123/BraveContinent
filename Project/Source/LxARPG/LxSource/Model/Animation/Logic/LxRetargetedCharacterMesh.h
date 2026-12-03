#pragma once

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "LxRetargetedCharacterMesh.generated.h"

class UIKRetargeter;

/** 挂在共享动画网格下的可见角色网格，通过 IK 重定向复用父网格的姿势。 */
UCLASS(ClassGroup=(LxARPG), HideCategories=(Animation, Collision, Physics, Navigation),
	meta=(BlueprintSpawnableComponent, DisplayName="人形重定向网格"))
class LXARPG_API ULxRetargetedCharacterMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	/** 设置统一的运行时动画实例并关闭纯外观网格的碰撞。 */
	ULxRetargetedCharacterMesh();

	/** 设置为当前外观骨架制作的身体重定向配置。 */
	UPROPERTY(EditAnywhere, Category="人形动画", meta=(DisplayName="身体重定向配置"))
	TObjectPtr<UIKRetargeter> Retargeter;

	/** 按目标体型测量的步行动画原速，零值沿用玩家动作集的标定。 */
	UPROPERTY(EditAnywhere, Category="人形动画", meta=(DisplayName="步行动画参考速度（米/秒）", ClampMin="0.00"))
	float WalkReferenceMetersPerSecond = 0.00f;
};

/** 各个目标骨架共用的动画实例，姿势来自父组件正在播放的玩家动作。 */
UCLASS(NotBlueprintable, meta=(DisplayName="人形重定向动画实例"))
class LXARPG_API ULxRetargetedCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	/** 创建持有 IK 重定向节点的动画代理。 */
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	/** 释放当前实例的代理和运行时 IK 缓存。 */
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
