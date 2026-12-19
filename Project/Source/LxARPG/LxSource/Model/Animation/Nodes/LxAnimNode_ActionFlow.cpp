#include "LxAnimNode_ActionFlow.h"
#include "LxActionNotifyScope.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "UObject/UnrealType.h"

FLxAnimNode_ActionSource* FLxAnimNode_ActionSource::ResolveSource(FPoseLink& Link, const FAnimationBaseContext& Context)
{
	FAnimNode_Base* Linked = Link.GetLinkNode();
	const IAnimClassInterface* Class = Context.AnimInstanceProxy->GetAnimClassInterface();
	if (!Linked || !Class) return nullptr;
	for (const FStructProperty* Property : Class->GetAnimNodeProperties())
	{
		if (Property->Struct->IsChildOf(StaticStruct()) &&
			Property->ContainerPtrToValuePtr<void>(Context.AnimInstanceProxy->GetAnimInstanceObject()) == Linked)
			return static_cast<FLxAnimNode_ActionSource*>(Linked);
	}
	return nullptr;
}

void FLxAnimNode_ActionCache::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	ActiveIndex = INDEX_NONE;
	Sources.Reset(Actions.Num());
	for (FPoseLink& Action : Actions)
	{
		Action.Initialize(Context);
		Sources.Add(ResolveSource(Action, Context));
	}
}

void FLxAnimNode_ActionCache::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	for (FPoseLink& Action : Actions) Action.CacheBones(Context);
}

int32 FLxAnimNode_ActionCache::SelectAction() const
{
	int32 Selected = INDEX_NONE;
	int32 Priority = MIN_int32;
	for (int32 Index = 0; Index < Sources.Num(); ++Index)
	{
		if (!Sources[Index]) continue;
		const FLxActionPoseState State = Sources[Index]->GetActionState();
		if (State.bActive && State.Priority > Priority)
		{
			Selected = Index;
			Priority = State.Priority;
		}
	}
	return Selected != INDEX_NONE ? Selected : bHoldLastAction ? ActiveIndex : INDEX_NONE;
}

FLxActionPoseState FLxAnimNode_ActionCache::GetActionState() const
{
	const int32 Selected = SelectAction();
	return Sources.IsValidIndex(Selected) && Sources[Selected] ? Sources[Selected]->GetActionState() : FLxActionPoseState();
}

void FLxAnimNode_ActionCache::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	const int32 Selected = SelectAction();
	const bool bRestart = Selected != ActiveIndex;
	ActiveIndex = Selected;
	if (Actions.IsValidIndex(ActiveIndex) && Sources[ActiveIndex])
	{
		Sources[ActiveIndex]->SetCachePlayback(bHoldLastAction, bRestart);
		Actions[ActiveIndex].Update(Context);
	}
}

void FLxAnimNode_ActionCache::Evaluate_AnyThread(FPoseContext& Output)
{
	if (Actions.IsValidIndex(ActiveIndex)) Actions[ActiveIndex].Evaluate(Output);
	else Output.ResetToRefPose();
}

void FLxAnimNode_ActionCache::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(FString::Printf(TEXT("动作缓存：%d"), ActiveIndex));
	if (Actions.IsValidIndex(ActiveIndex)) Actions[ActiveIndex].GatherDebugData(DebugData);
}

void FLxAnimNode_ActionLayer::BindNative(FLxAnimNode_ActionSource& Base, FLxAnimNode_ActionSource& Action)
{
	BasePose.SetLinkNode(&Base);
	BaseTransition.BindNative(Base);
	ActionPose.SetLinkNode(&Action);
	NativeAction = &Action;
}

void FLxAnimNode_ActionLayer::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	bFullBody = false;
	Additive = AAT_None;
	ActiveBranch = NAME_None;
	BaseTransition.Source = BasePose;
	Layer.BasePose = FPoseLink();
	Layer.BasePose.SetLinkNode(&BaseTransition);
	Layer.BlendPoses = { ActionPose };
	Layer.BlendWeights = { 0.0f };
	Layer.LayerSetup = { BoneFilter };
	Layer.bMeshSpaceRotationBlend = bMeshSpaceRotationBlend;
	Layer.Initialize_AnyThread(Context);
	ActionSource = NativeAction ? NativeAction : ResolveSource(Layer.BlendPoses[0], Context);
}

void FLxAnimNode_ActionLayer::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Layer.CacheBones_AnyThread(Context);
	RefreshMask(Context.AnimInstanceProxy->GetRequiredBones(), ActiveBranch);
}

void FLxAnimNode_ActionLayer::RefreshMask(const FBoneContainer& Bones, FName Bone)
{
	ActiveBranch = Bone;
	FInputBlendPose Filter = BoneFilter;
	if (!Bone.IsNone() && Bones.GetPoseBoneIndexForBoneName(Bone) != INDEX_NONE)
	{
		Filter.BranchFilters.Reset();
		auto& Branch = Filter.BranchFilters.AddDefaulted_GetRef();
		Branch.BoneName = Bone;
		Branch.BlendDepth = 1;
	}
	Layer.LayerSetup = { Filter };
	Layer.InvalidatePerBoneBlendWeights();
	ActionBoneWeights.Reset();
	if (Filter.BranchFilters.IsEmpty() || !Bones.GetSkeletonAsset()) return;

	TArray<FPerBoneBlendWeight> SkeletonWeights;
	FAnimationRuntime::CreateMaskWeights(SkeletonWeights, { Filter }, Bones.GetSkeletonAsset());
	ActionBoneWeights.SetNumZeroed(Bones.GetCompactPoseNumBones());
	for (int32 Index = 0; Index < ActionBoneWeights.Num(); ++Index)
	{
		const int32 SkeletonIndex = Bones.GetSkeletonIndex(FCompactPoseBoneIndex(Index));
		if (SkeletonWeights.IsValidIndex(SkeletonIndex))
			ActionBoneWeights[Index] = SkeletonWeights[SkeletonIndex].BlendWeight;
	}
	if (!ActionBoneWeights.ContainsByPredicate([](float Weight) { return Weight > ZERO_ANIMWEIGHT_THRESH; })) ActionBoneWeights.Reset();
}

FLxActionPoseState FLxAnimNode_ActionLayer::GetActionState() const
{
	const FLxActionPoseState ActionState = ActionSource ? ActionSource->GetActionState() : FLxActionPoseState();
	if (!ActionState.bActive) return {};
	auto State = ActionState;
	State.bUseBoneBlend = !bFullBody && Additive == AAT_None;
	return State;
}

void FLxAnimNode_ActionLayer::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	const FLxActionPoseState State = ActionSource ? ActionSource->GetActionState() : FLxActionPoseState();
	const bool bWasFullBody = bFullBody;
	if (State.bActive && State.bUseBoneBlend && State.BranchBone != ActiveBranch)
		RefreshMask(Context.AnimInstanceProxy->GetRequiredBones(), State.BranchBone);
	Additive = State.bActive ? State.Additive : AAT_None;
	AdditiveWeight = FMath::Clamp(State.Weight, 0.00f, 1.00f);
	bFullBody = State.bActive && Additive == AAT_None && (!State.bUseBoneBlend || ActionBoneWeights.IsEmpty());
	if (Additive != AAT_None)
	{
		if (bWasFullBody) BaseTransition.ResetTransitionHistory();
		Layer.BasePose.Update(Context);
		Layer.BlendPoses[0].Update(Context.FractionalWeightAndRootMotion(AdditiveWeight, 0.00f));
	}
	else if (bFullBody)
	{
		// 全身动作遮挡期间也推进步态，避免恢复时从旧的脚步开始。
		const auto HiddenContext = Context.FractionalWeightAndRootMotion(0.0f, 0.0f);
		{
			UE::Anim::TScopedGraphMessage<FLxActionNotifyScope> Scope(HiddenContext);
			Layer.BasePose.Update(HiddenContext);
		}
		Layer.BlendPoses[0].Update(Context);
	}
	else
	{
		if (bWasFullBody) BaseTransition.ResetTransitionHistory();
		Layer.BlendWeights[0] = State.bActive ? 1.0f : 0.0f;
		Layer.Update_AnyThread(Context);
	}
}

void FLxAnimNode_ActionLayer::Evaluate_AnyThread(FPoseContext& Output)
{
	if (bFullBody) Layer.BlendPoses[0].Evaluate(Output);
	else if (Additive != AAT_None)
	{
		Layer.BasePose.Evaluate(Output);
		FPoseContext Offset(Output, true);
		Layer.BlendPoses[0].Evaluate(Offset);
		FAnimationPoseData Data(Output);
		FAnimationRuntime::AccumulateAdditivePose(Data, FAnimationPoseData(Offset), AdditiveWeight, Additive);
		Output.Pose.NormalizeRotations();
	}
	else Layer.Evaluate_AnyThread(Output);
}

void FLxAnimNode_ActionLayer::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(bFullBody ? TEXT("动作混合：全身覆盖") : TEXT("动作混合：骨骼分层"));
	Layer.GatherDebugData(DebugData);
}

void FLxActionPoseSnapshot::Store(const FPoseContext& Pose)
{
	Bones.Reset(Pose.Pose.GetNumBones());
	for (FCompactPoseBoneIndex Index : Pose.Pose.ForEachBoneIndex()) Bones.Add(Pose.Pose[Index]);
	Curve.CopyFrom(Pose.Curve);
	Attributes.CopyFrom(Pose.CustomAttributes);
	Age = 0.0f;
}

void FLxActionPoseSnapshot::Restore(FPoseContext& Pose) const
{
	Pose.Pose.CopyBonesFrom(Bones);
	Pose.Curve.CopyFrom(Curve);
	Pose.CustomAttributes.CopyFrom(Attributes);
}

void FLxAnimNode_ActionStack::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
	ActionSource = NativeSource ? NativeSource : FLxAnimNode_ActionSource::ResolveSource(Source, Context);
	ResetTransitionHistory();
}

void FLxAnimNode_ActionStack::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
	ResetTransitionHistory();
}

void FLxAnimNode_ActionStack::ResetTransitionHistory()
{
	Stack.Reset();
	LastInput = {};
	LastOutput = {};
	bHasKey = false;
	LastOut = -1.00f;
	LastDepth = 0;
	bPendingTransition = false;
	bLastFullBody = false;
	bPendingFullBodyTransition = false;
}

void FLxAnimNode_ActionStack::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	Source.Update(Context);
	const FLxActionPoseState State = ActionSource ? ActionSource->GetActionState() : FLxActionPoseState();
	const bool bCurrentFullBody = State.bActive && !State.bUseBoneBlend;
	if (bHasKey && State.Key != LastKey)
	{
		bPendingTransition = true;
		const float Duration = State.bActive ? State.BlendIn : LastOut;
		PendingDuration = Duration >= 0.00f ? Duration : BlendTime;
		const int32 Depth = State.bActive ? State.Depth : LastDepth;
		PendingDepth = FMath::Clamp(Depth > 0 ? Depth : MaxBlendDepth, 1, 8);
		bPendingFullBodyTransition |= bLastFullBody || bCurrentFullBody;
	}
	LastKey = State.Key;
	LastOut = State.BlendOut;
	LastDepth = State.Depth;
	bLastFullBody = bCurrentFullBody;
	bHasKey = true;
	for (FLxActionPoseSnapshot& Pose : Stack) Pose.Age += FMath::Max(0.0f, Context.GetDeltaTime());
	// 新一层已经完成时，其之前的历史对最终结果也没有贡献。
	for (int32 Index = Stack.Num() - 1; Index >= 0; --Index)
	{
		if (Stack[Index].Age >= Stack[Index].Duration)
		{
			Stack.RemoveAt(0, Index + 1);
			break;
		}
	}
}

void FLxAnimNode_ActionStack::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	const bool bCompatible = LastInput.Bones.Num() == Output.Pose.GetNumBones() && !LastInput.Bones.IsEmpty();
	if (bPendingTransition && bCompatible && FMath::IsFinite(PendingDuration) && PendingDuration > SMALL_NUMBER)
	{
		if (Stack.Num() >= PendingDepth)
		{
			Stack.Reset();
			Stack.Add(LastOutput);
		}
		else Stack.Add(LastInput);
		auto& Entry = Stack.Last();
		Entry.Age = 0.00f;
		Entry.Duration = PendingDuration;
		Entry.bActionBonesOnly = !bPendingFullBodyTransition;
		if (Entry.bActionBonesOnly && ActionSource)
			Entry.Mask.Append(ActionSource->GetActionBoneWeights().GetData(), ActionSource->GetActionBoneWeights().Num());
	}
	else if (bPendingTransition || !bCompatible) Stack.Reset();
	bPendingTransition = false;
	bPendingFullBodyTransition = false;
	LastInput.Store(Output);
	if (!Stack.IsEmpty())
	{
		FPoseContext Accumulated(Output), Target(Output), Blended(Output);
		Stack[0].Restore(Accumulated);
		TArray<float> TargetBoneWeights;
		for (int32 Index = 0; Index < Stack.Num(); ++Index)
		{
			if (Index + 1 < Stack.Num()) Stack[Index + 1].Restore(Target);
			else LastInput.Restore(Target);
			const auto& ActionWeights = Stack[Index].Mask;
			const float Linear = FMath::Clamp(Stack[Index].Age / Stack[Index].Duration, 0.0f, 1.0f);
			const float Alpha = Linear * Linear * (3.0f - 2.0f * Linear);
			FAnimationPoseData ResultData(Blended);
			if (Stack[Index].bActionBonesOnly && ActionWeights.Num() == Output.Pose.GetNumBones())
			{
				TargetBoneWeights.SetNumUninitialized(ActionWeights.Num());
				for (int32 Bone = 0; Bone < ActionWeights.Num(); ++Bone)
					TargetBoneWeights[Bone] = 1.0f - (1.0f - Alpha) * ActionWeights[Bone];
				FAnimationRuntime::BlendTwoPosesTogetherPerBone(FAnimationPoseData(Accumulated),
					FAnimationPoseData(Target), TargetBoneWeights, ResultData);
			}
			else FAnimationRuntime::BlendTwoPosesTogether(FAnimationPoseData(Accumulated), FAnimationPoseData(Target), 1.0f - Alpha, ResultData);
			Accumulated = Blended;
		}
		Output = Accumulated;
	}
	LastOutput.Store(Output);
}

void FLxAnimNode_ActionStack::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(FString::Printf(TEXT("动作姿势混合堆栈：%d 层"), Stack.Num()));
	Source.GatherDebugData(DebugData);
}
