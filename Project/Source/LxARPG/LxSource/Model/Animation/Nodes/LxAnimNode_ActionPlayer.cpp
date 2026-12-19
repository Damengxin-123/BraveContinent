#include "LxAnimNode_ActionPlayer.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "LxActionNotifyScope.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"

FLxActionPoseState FLxAnimNode_ActionPlayer::GetActionState() const
{
	auto State = PoseState;
	State.bActive = bMatched;
	State.Priority = SkillId.IsValid() ? 2 : (bUseMotionSetActions ? 0 : 1);
	State.Key = HashCombine(HashCombine(PointerHash(this), GetTypeHash(RequestId)), GetTypeHash(State.bUseBoneBlend));
	State.Key = HashCombine(HashCombine(State.Key, PointerHash(SelectedAsset.Get())), GetTypeHash(State.BranchBone));
	return State;
}

void FLxAnimNode_ActionPlayer::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	CompletedCastId.Invalidate();
	NotifySource = FLxCharacterAnimationEvent();
	bWasMatched = false;
	bHasPlayed = false;
	bRelevantLastFrame = false;
	bCachePlaybackLastFrame = false;
	bContinueFromCache = false;
	bRestartFromCache = false;
	MontageRequestId = INDEX_NONE;
	OwnedMontageInstanceId = INDEX_NONE;
	LastRequestId = INDEX_NONE;
	SelectedAsset = Animation;
	SelectedSequence = Cast<UAnimSequenceBase>(Animation);
    bSequenceChanged = false;
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		MontageSlot.SlotName = Montage->SlotAnimTracks.IsEmpty() ? NAME_None : Montage->SlotAnimTracks[0].SlotName;
		MontageSlot.Initialize_AnyThread(Context);
	}
	else if (UBlendSpace* Blend = Cast<UBlendSpace>(Animation))
	{
		BlendPlayer.SetBlendSpace(Blend);
		BlendPlayer.Initialize_AnyThread(Context);
	}
	else
	{
		SequencePlayer.SetSequence(Cast<UAnimSequenceBase>(Animation));
		SequencePlayer.Initialize_AnyThread(Context);
	}
}

void FLxAnimNode_ActionPlayer::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	if (Cast<UAnimMontage>(SelectedAsset)) MontageSlot.CacheBones_AnyThread(Context);
	else if (Cast<UBlendSpace>(SelectedAsset)) BlendPlayer.CacheBones_AnyThread(Context);
	else SequencePlayer.CacheBones_AnyThread(Context);
}

void FLxAnimNode_ActionPlayer::StopOwnedMontage(UAnimInstance* Instance)
{
	if (auto* Old = Instance->GetMontageInstanceForID(OwnedMontageInstanceId); Old && Old->Montage && Old->IsActive())
	{
		if (Old == Instance->GetActiveInstanceForMontage(Old->Montage))
			Instance->Montage_Stop(0.00f, Old->Montage);
	}
	OwnedMontageInstanceId = MontageRequestId = INDEX_NONE;
}

void FLxAnimNode_ActionPlayer::PreUpdate(const UAnimInstance* InAnimInstance)
{
	const auto* Instance = Cast<ULxAnimInstanceBase>(InAnimInstance);
	bMatched = false;
	if (!Instance) return;
	const auto& Plan = bAttackChannel ? Instance->ActionPlayback : Instance->BasePlayback;
	const auto& Signal = bAttackChannel ? Instance->CurrentActionAnimationSignal : Instance->CurrentBaseAnimationSignal;
	const bool bPlan = Plan.Signal.AnimationType == Signal.AnimationType && Plan.Signal.CastId == Signal.CastId &&
		Plan.Signal.SkillId == Signal.SkillId && (Plan.StateId.IsValid() || Plan.Asset || Plan.bBlocked);
	const bool bFromSet = bPlan && Plan.Asset && !Plan.bFromGraph;
	// 专用节点优先；通用节点也能接收动作集中新增、图中没有单独引脚的动作。
	const bool bAccept = bNativeReceiver || (bUseMotionSetActions && bAttackChannel && bFromSet) ||
		Instance->MatchesMotion(bAttackChannel, MotionType, SkillId);
	UAnimationAsset* Desired = bPlan && Plan.Asset ? Plan.Asset.Get() : Animation.Get();
	bMatched = Signal.AnimationType != ELxCharacterMotionType::None && bAccept && Desired && !(bPlan && Plan.bBlocked)
		&& Desired->GetSkeleton() == InAnimInstance->CurrentSkeleton;
	auto* MutableInstance = const_cast<UAnimInstance*>(InAnimInstance);
	if (bMatched)
	{
		const bool bNew = SelectedAsset != Desired;
		const bool bNotify = bReceiveAnimationNotifies && (!bPlan || Plan.Style.bReceiveNotifies);
		if (bNew || bAllowNotifies != bNotify)
		{
			if (OwnedMontageInstanceId != INDEX_NONE) StopOwnedMontage(MutableInstance);
			SilentMontage = nullptr;
			if (bNew)
			{
				SelectedAsset = Desired;
				SelectedSequence = Cast<UAnimSequenceBase>(Desired);
				bSequenceChanged = true;
				if (auto* Montage = Cast<UAnimMontage>(Desired))
				{
					const FName Slot = Montage->SlotAnimTracks.IsEmpty() ? NAME_None : Montage->SlotAnimTracks[0].SlotName;
					if (Slot != MontageSlot.SlotName || !Animation || !Animation->IsA<UAnimMontage>())
					{
						MontageSlot.SlotName = Slot;
						bNewSlot = true;
					}
				}
			}
		}
		bAllowNotifies = bNotify;
		bHoldPose = Signal.bHoldPose;
		bAllowRoot = bPlan && Plan.bApplyRootMotion;
		bUseGraphInput = !bPlan || Plan.bFromGraph;
		ManualPosition = bPlan ? Plan.Position : -1.00f;
		ResolvedInput = Plan.BlendInput;
		SeekTime = bPlan ? Plan.StartPosition : 0.00f;
		AutomaticPlayRate = FMath::IsFinite(Signal.PlayRate) ? Signal.PlayRate : 1.00f;
		if (bHoldPose || ManualPosition >= 0.00f) AutomaticPlayRate = 0.00f;
		bLoop = Signal.bLoop || (!bPlan && Signal.AnimationType == ELxCharacterMotionType::Defend);
		RequestId = bAttackChannel ? Instance->ActionAnimationPlayRequestId : 0;
		NotifySource.MotionId = bPlan ? Plan.StateId : FGuid();
		NotifySource.bActionChannel = bAttackChannel;
		NotifySource.SkillId = bAttackChannel ? Signal.SkillId : FGameplayTag();
		NotifySource.CastId = bAttackChannel ? Signal.CastId : FGuid();
		PoseState = {};
		PoseState.bUseBoneBlend = bAttackChannel && bUseBoneBlend;
		if (bPlan)
		{
			PoseState.bUseBoneBlend = bAttackChannel && Plan.Style.Layer == ELxMotionLayer::UpperBody;
			PoseState.BranchBone = Plan.Style.BranchBone;
			PoseState.BlendIn = Plan.Style.BlendIn;
			PoseState.BlendOut = Plan.Style.BlendOut;
			PoseState.Depth = Plan.MaxDepth;
			PoseState.Weight = Plan.Style.OverlayWeight;
			if (bAttackChannel && Plan.bAdditive && !Desired->IsA<UAnimMontage>())
			{
				const auto* Blend = Cast<UBlendSpace>(Desired);
				PoseState.Additive = Blend ? (Blend->IsValidAdditiveType(AAT_RotationOffsetMeshSpace) ? AAT_RotationOffsetMeshSpace : AAT_LocalSpaceBase)
					: SelectedSequence->GetAdditiveAnimType();
			}
		}
	}
	if (UAnimMontage* Montage = Cast<UAnimMontage>(SelectedAsset))
	{
		// 原生蒙太奇操作仅允许在游戏线程执行；图首次相关后一帧开始播放。
		if (!bAllowNotifies && (bMatched || bCachePlaybackLastFrame || SilentMontage))
		{
			if (!SilentMontage)
			{
				// 仅复制蒙太奇描述；底层序列继续共享，避免复制压缩动画数据。
				SilentMontage = DuplicateObject<UAnimMontage>(Montage, MutableInstance,
					MakeUniqueObjectName(MutableInstance, UAnimMontage::StaticClass(), TEXT("静默动作")));
				SilentMontage->SetFlags(RF_Transient);
				// 编辑器复制会从数据模型重建时长，动态蒙太奇必须保留实际组合时长。
				SilentMontage->SetCompositeLength(Montage->GetPlayLength());
				SilentMontage->Notifies.Reset();
				SilentMontage->RefreshCacheData();
			}
			Montage = SilentMontage;
		}
		FAnimMontageInstance* Active = MutableInstance->GetActiveInstanceForMontage(Montage);
		const bool bOwnsActive = Active && Active->GetInstanceID() == OwnedMontageInstanceId;
		if ((bMatched || bCachePlaybackLastFrame) && bRelevantLastFrame)
		{
			if (MontageRequestId != RequestId)
			{
				// 同动作新请求替换自己拥有的旧实例，避免两个实例重复通知或争用插槽。
				if (bOwnsActive) MutableInstance->Montage_Stop(0.0f, Montage);
				const float StartTime = ManualPosition >= 0.00f ? ManualPosition * Montage->GetPlayLength() : SeekTime;
				if (MutableInstance->Montage_Play(Montage, AutomaticPlayRate, EMontagePlayReturnType::MontageLength, StartTime, false) > 0.0f)
				{
					Active = MutableInstance->GetActiveInstanceForMontage(Montage);
					OwnedMontageInstanceId = Active ? Active->GetInstanceID() : INDEX_NONE;
					if (Active && !bAllowRoot) Active->PushDisableRootMotion();
					if (ULxAnimInstanceBase* ActionInstance = Cast<ULxAnimInstanceBase>(MutableInstance))
						ActionInstance->RegisterActionMontageSource(OwnedMontageInstanceId, NotifySource);
					// 缓存保持非循环蒙太奇的末帧，直到信号或上游选择发生变化。
					if (Active && (bCachePlaybackLastFrame || bHoldPose)) Active->bEnableAutoBlendOut = false;
					if (!bAllowNotifies && OwnedMontageInstanceId != INDEX_NONE)
						if (ULxAnimInstanceBase* ActionInstance = Cast<ULxAnimInstanceBase>(MutableInstance))
							ActionInstance->DisableActionMontageNotifies(OwnedMontageInstanceId);
				}
				MontageRequestId = RequestId;
			}
			else if (bOwnsActive)
			{
				if (bHoldPose) Active->bEnableAutoBlendOut = false;
				if (ManualPosition >= 0.00f) MutableInstance->Montage_SetPosition(Montage, ManualPosition * Montage->GetPlayLength());
				MutableInstance->Montage_SetPlayRate(Montage, AutomaticPlayRate);
			}
		}
		else
		{
			if (bOwnsActive) MutableInstance->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
			MontageRequestId = INDEX_NONE;
			OwnedMontageInstanceId = INDEX_NONE;
		}
	}
	bRelevantLastFrame = false;
}

void FLxAnimNode_ActionPlayer::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	if (!bNativeReceiver) GetEvaluateGraphExposedInputs().Execute(Context);
	UE::Anim::TScopedGraphMessage<FLxActionEventScope> EventScope(Context, NotifySource);
	if (bAllowNotifies) UpdatePlayer(Context);
	else
	{
		UE::Anim::TScopedGraphMessage<FLxActionNotifyScope> Scope(Context);
		UpdatePlayer(Context);
	}
	bContinueFromCache = false;
	bRestartFromCache = false;
}

void FLxAnimNode_ActionPlayer::UpdatePlayer(const FAnimationUpdateContext& Context)
{
	if (Context.AnimInstanceProxy->GetAnimInstanceObject()->IsA<ULxAnimInstanceBase>())
		static_cast<FLxActionAnimInstanceProxy*>(Context.AnimInstanceProxy)->RegisterActionPlayer(this);
	bRelevantLastFrame = Context.GetFinalBlendWeight() > ZERO_ANIMWEIGHT_THRESH;
	bCachePlaybackLastFrame = bContinueFromCache;
	const bool bPlaying = bMatched || (bContinueFromCache && bHasPlayed);
	if (Cast<UAnimMontage>(SelectedAsset))
	{
		if (bNewSlot)
		{
			MontageSlot = FAnimNode_Slot();
			const auto* Asset = CastChecked<UAnimMontage>(SelectedAsset);
			if (!Asset->SlotAnimTracks.IsEmpty()) MontageSlot.SlotName = Asset->SlotAnimTracks[0].SlotName;
			MontageSlot.Initialize_AnyThread(FAnimationInitializeContext(Context.AnimInstanceProxy));
			bNewSlot = false;
		}
		MontageSlot.Update_AnyThread(Context);
	}
	else if (bPlaying)
	{
		const bool bRestart = bRestartFromCache || !bWasMatched || LastRequestId != RequestId || bSequenceChanged;
		if (Cast<UBlendSpace>(SelectedAsset))
		{
			BlendPlayer.SetBlendSpace(CastChecked<UBlendSpace>(SelectedAsset));
			BlendPlayer.SetPosition(bUseGraphInput ? BlendPosition : ResolvedInput);
			BlendPlayer.SetPlayRate(AutomaticPlayRate);
			BlendPlayer.SetLoop(bLoop);
			if (bRestart) BlendPlayer.Initialize_AnyThread(FAnimationInitializeContext(Context.AnimInstanceProxy));
			if (ManualPosition >= 0.00f) BlendPlayer.SetAccumulatedTime(ManualPosition);
			else if (bRestart && SeekTime > 0.00f && SelectedAsset->GetPlayLength() > 0.00f)
				BlendPlayer.SetAccumulatedTime(FMath::Clamp(SeekTime / SelectedAsset->GetPlayLength(), 0.00f, 1.00f));
			BlendPlayer.Update_AnyThread(Context.FractionalWeightAndRootMotion(1.00f, bAllowRoot ? 1.00f : 0.00f));
		}
		else
		{
			SequencePlayer.SetSequence(SelectedSequence);
			SequencePlayer.SetPlayRate(AutomaticPlayRate);
			SequencePlayer.SetLoopAnimation(bLoop);
			if (bSequenceChanged) SequencePlayer.Initialize_AnyThread(FAnimationInitializeContext(Context.AnimInstanceProxy));
			if (ManualPosition >= 0.00f && SelectedSequence)
				SequencePlayer.SetAccumulatedTime(ManualPosition * SelectedSequence->GetPlayLength());
			else if (bRestart) SequencePlayer.SetAccumulatedTime(SeekTime);
			SequencePlayer.Update_AnyThread(Context.FractionalWeightAndRootMotion(1.00f, bAllowRoot ? 1.00f : 0.00f));
		}
		bHasPlayed = true;
        bSequenceChanged = false;
	}
	bWasMatched = bPlaying;
	LastRequestId = RequestId;
}

void FLxAnimNode_ActionPlayer::Evaluate_AnyThread(FPoseContext& Output)
{
	if (Cast<UAnimMontage>(SelectedAsset)) MontageSlot.Evaluate_AnyThread(Output);
	else if (!bHasPlayed) Output.ResetToRefPose();
	else if (Cast<UBlendSpace>(SelectedAsset)) BlendPlayer.Evaluate_AnyThread(Output);
	else SequencePlayer.Evaluate_AnyThread(Output);
}

bool FLxAnimNode_ActionPlayer::CollectPlaybackEnd(UAnimInstance* Instance, FLxCharacterAnimationEvent& OutEvent)
{
	if (!bAttackChannel || !NotifySource.CastId.IsValid() || CompletedCastId == NotifySource.CastId
		|| !bMatched || bLoop || bHoldPose || !bRelevantLastFrame || ManualPosition >= 0.00f) return false;
	float Position = 0.0f;
	float Length = 0.0f;
	if (Cast<UAnimMontage>(SelectedAsset))
	{
		const FAnimMontageInstance* Montage = Instance->GetMontageInstanceForID(OwnedMontageInstanceId);
		if (!Montage || !Montage->Montage) return false;
		Position = Montage->GetPosition();
		Length = Montage->Montage->GetPlayLength();
	}
	else if (Cast<UBlendSpace>(SelectedAsset))
	{
		Position = BlendPlayer.GetCurrentAssetTime();
		Length = BlendPlayer.GetCurrentAssetLength();
	}
	else if (bHasPlayed && SequencePlayer.GetSequence())
	{
		Position = SequencePlayer.GetAccumulatedTime();
		Length = SequencePlayer.GetSequence()->GetPlayLength();
	}
	if (Length <= 0.0f || Position < Length - KINDA_SMALL_NUMBER) return false;
	CompletedCastId = NotifySource.CastId;
	OutEvent = NotifySource;
	OutEvent.NotifyName = FLxCharacterAnimationEvent::FinishName();
	return true;
}

void FLxAnimNode_ActionPlayer::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(FString::Printf(TEXT("动作匹配=%s 自动速率=%.2f"), bMatched ? TEXT("是") : TEXT("否"), AutomaticPlayRate));
}

float FLxAnimNode_ActionPlayer::PlaybackProgress(UAnimInstance* Instance) const
{
	if (ManualPosition >= 0.00f) return ManualPosition;
	if (Cast<UAnimMontage>(SelectedAsset))
	{
		const auto* Montage = Instance->GetMontageInstanceForID(OwnedMontageInstanceId);
		if (!Montage || !Montage->Montage) return 0.00f;
		return FMath::Clamp(Montage->GetPosition() / FMath::Max(0.01f, Montage->Montage->GetPlayLength()), 0.00f, 1.00f);
	}
	if (Cast<UBlendSpace>(SelectedAsset)) return FMath::Clamp(BlendPlayer.GetAccumulatedTime(), 0.00f, 1.00f);
	return PosePhase();
}
