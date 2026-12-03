#include "LxRetargetedCharacterMesh.h"

#include "Animation/AnimInstanceProxy.h"
#include "AnimNodes/AnimNode_RetargetPoseFromMesh.h"
#include "Engine/CollisionProfile.h"

namespace
{
	/** 将官方 IK 重定向节点作为纯原生动画图的输出节点。 */
	class FLxRetargetedCharacterAnimProxy final : public FAnimInstanceProxy
	{
	public:
		/** 使用同一套代理逻辑支持任意已配置的人形目标骨架。 */
		explicit FLxRetargetedCharacterAnimProxy(UAnimInstance* Instance)
			: FAnimInstanceProxy(Instance)
		{
		}

		/** 从挂接的玩家动画网格读取姿势，在动画工作线程评估前缓存。 */
		virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
			const auto* Mesh = CastChecked<ULxRetargetedCharacterMesh>(Instance->GetOwningComponent());
			Node.IKRetargeterAsset = Mesh->Retargeter;
			if (Node.IKRetargeterAsset) Node.PreUpdate(Instance);
		}

	protected:
		/** 返回该实例唯一的姿势输出节点。 */
		virtual FAnimNode_Base* GetCustomRootNode() override { return &Node; }

	private:
		/** 复制挂接父网格的姿势，保留目标骨架的绑定姿势和体型。 */
		FAnimNode_RetargetPoseFromMesh Node;
	};
}

ULxRetargetedCharacterMesh::ULxRetargetedCharacterMesh()
{
	SetAnimInstanceClass(ULxRetargetedCharacterAnimInstance::StaticClass());
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetCanEverAffectNavigation(false);
}

FAnimInstanceProxy* ULxRetargetedCharacterAnimInstance::CreateAnimInstanceProxy()
{
	return new FLxRetargetedCharacterAnimProxy(this);
}

void ULxRetargetedCharacterAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
