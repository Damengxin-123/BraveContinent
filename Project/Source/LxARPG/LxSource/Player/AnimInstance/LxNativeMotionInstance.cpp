#include "LxNativeMotionInstance.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxActionNotifyScope.h"
#include "Components/SkeletalMeshComponent.h"

/** 原生图只在游戏线程装配，求值期间由引擎独占节点。 */
struct FLxNativeMotionProxy final : public FLxActionAnimInstanceProxy
{
	/** 绑定成员节点，资源由动画实例的反射属性持有。 */
	explicit FLxNativeMotionProxy(ULxNativeMotionInstance* Instance)
		: FLxActionAnimInstanceProxy(Instance), Graph(*Instance) {}

	/** 保留旧图对人形骨架的规约，非人形缺少脊椎分支时使用全身。 */
	virtual FAnimNode_Base* GetCustomRootNode() override
	{
		Graph.Base.BindNative(false);
		Graph.Action.BindNative(true);
		Graph.Layer.BindNative(Graph.Base, Graph.Action);
		Graph.Stack.BindNative(Graph.Layer);
		Graph.Grip.Source.SetLinkNode(&Graph.Stack);
		auto* Mesh = Graph.GetSkelMeshComponent();
		Graph.Layer.BoneFilter.BranchFilters.Reset();
		if (Mesh)
		{
			static const FName Spines[] = { TEXT("spine_01"), TEXT("spine"), TEXT("spine_1"), TEXT("spine01"), TEXT("上半身") };
			for (FName Name : Spines)
			{
				if (Mesh->GetBoneIndex(Name) == INDEX_NONE) continue;
				auto& Branch = Graph.Layer.BoneFilter.BranchFilters.AddDefaulted_GetRef();
				Branch.BoneName = Name;
				Branch.BlendDepth = 1;
				break;
			}
		}
		bUseGrip = Mesh && Mesh->GetBoneIndex(TEXT("hand_r")) != INDEX_NONE && Mesh->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE;
		if (bUseGrip) return &Graph.Grip;
		return &Graph.Stack;
	}

	/** 原生类没有动画蓝图反射列表，显式提交游戏线程快照。 */
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FLxActionAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		Graph.Base.PreUpdate(Instance);
		Graph.Action.PreUpdate(Instance);
		if (bUseGrip) Graph.Grip.PreUpdate(Instance);
	}
private:
	/** 节点所属实例与代理生命周期一致。 */
	ULxNativeMotionInstance& Graph;
	/** 仅持有双手骨骼的角色应用握持。 */
	bool bUseGrip = false;
};

FAnimInstanceProxy* ULxNativeMotionInstance::CreateAnimInstanceProxy()
{
	return new FLxNativeMotionProxy(this);
}
