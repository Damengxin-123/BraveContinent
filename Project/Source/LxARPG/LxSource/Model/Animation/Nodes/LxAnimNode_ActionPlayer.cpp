#include "LxAnimNode_ActionPlayer.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimMontage.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxActionNotifyScope.h"
#include "LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"

FLxActionPoseState FLxAnimNode_ActionPlayer::GetActionState() const
{
	FLxActionPoseState State;
	State.bActive = bMatched;
	State.bUseBoneBlend = bUseBoneBlend && !bBodyAction;
	State.Priority = SkillId.IsValid() ? 1 : 0;
	State.Key = HashCombine(HashCombine(PointerHash(this), GetTypeHash(RequestId)), GetTypeHash(State.bUseBoneBlend));
	// 方向步态和装备待机切换时也使用已有动作栈过渡。
	State.Key = HashCombine(State.Key, PointerHash(SelectedSequence.Get()));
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
	if (Cast<UAnimMontage>(Animation)) MontageSlot.CacheBones_AnyThread(Context);
	else if (Cast<UBlendSpace>(Animation)) BlendPlayer.CacheBones_AnyThread(Context);
	else SequencePlayer.CacheBones_AnyThread(Context);
}

void FLxAnimNode_ActionPlayer::PreUpdate(const UAnimInstance* InAnimInstance)
{
	const ULxAnimInstanceBase* Instance = Cast<ULxAnimInstanceBase>(InAnimInstance);
    if (bAttackChannel && TwoHandedAnimation && Animation && !Animation->IsA<UAnimMontage>() && Animation->IsA<UAnimSequenceBase>())
    {
        const auto* Character = Cast<ALxBaseCharacter>(InAnimInstance->GetOwningActor());
        auto* Equipment = Character ? Character->GetCharacterEquipmentComponent() : nullptr;
        const auto* Weapon = Equipment && Equipment->GetEquipmentSlots().IsValidIndex(0)
            ? Cast<ULxEquipment>(Equipment->GetEquipmentSlots()[0]->GetItem()) : nullptr;
        UAnimSequenceBase* Desired = Weapon && Weapon->IsTwoHandedWeapon() ? TwoHandedAnimation.Get() : Cast<UAnimSequenceBase>(Animation);
        if (Desired != SelectedSequence) { SelectedSequence = Desired; bSequenceChanged = true; }
    }
	bMatched = Instance && Animation && Instance->MatchesMotion(bAttackChannel, MotionType, SkillId);
	bBodyAction = false;
	float DirectionalRate = 0.0f;
	if (Instance && (bUseMotionSetActions || (!bAttackChannel && bMatched)) && Animation && Animation->IsA<UAnimSequence>())
	{
		const auto* Character = Cast<ALxBaseCharacter>(InAnimInstance->GetOwningActor());
		const auto* Process = Character ? Character->GetCharacterAnimationProcessComponent() : nullptr;
		const auto* Set = Process ? Process->GetActiveMotionSet() : nullptr;
		UAnimSequence* Clip = Cast<UAnimSequence>(Animation);
		if (Set && bAttackChannel)
		{
			if (const auto Body = Set->BodyActions.FindRef(Instance->CurrentActionAnimationSignal.AnimationType);
				Body && Body->GetSkeleton() == InAnimInstance->CurrentSkeleton)
			{
				Clip = Body;
				bMatched = true;
				const auto Motion = Instance->CurrentActionAnimationSignal.AnimationType;
				const auto Gait = Instance->CurrentBaseAnimationSignal.AnimationType;
				// 移动中保留下半身步态，使用动作只影响上半身。
				const bool bMoving = Gait == ELxCharacterMotionType::Move || Gait == ELxCharacterMotionType::MediumMove ||
					Gait == ELxCharacterMotionType::Run || Gait == ELxCharacterMotionType::Airborne ||
					Gait == ELxCharacterMotionType::JumpStart || Gait == ELxCharacterMotionType::Flying;
				const bool bMovingHurt = Motion == ELxCharacterMotionType::Hurt &&
					(Gait == ELxCharacterMotionType::Move || Gait == ELxCharacterMotionType::MediumMove || Gait == ELxCharacterMotionType::Run);
				bBodyAction = !LxCharacterMotion::IsAttack(Motion) && !bMovingHurt &&
					!(Motion == ELxCharacterMotionType::UseConsumable && bMoving);
			}
		}
		else if (Set && MotionType == ELxCharacterMotionType::Idle && Set->ShieldIdle)
		{
			const auto* Visual = Character->FindComponentByClass<ULxEquipmentVisualComponent>();
			const auto* Behavior = Character->GetCharacterBehaviorControlComponent();
			if (Visual && Behavior && Behavior->IsCombatStanceActive() && Visual->HasMeleeWeapon() && Visual->HasShield())
				Clip = Set->ShieldIdle;
		}
		else if (Set && (MotionType == ELxCharacterMotionType::Move || MotionType == ELxCharacterMotionType::MediumMove || MotionType == ELxCharacterMotionType::Run))
		{
			auto Gait = MotionType == ELxCharacterMotionType::Move ? Set->Walk : MotionType == ELxCharacterMotionType::Run ? Set->Sprint : Set->Jog;
			if (Gait) Clip = Gait;
			const FVector Local = Character->GetActorQuat().UnrotateVector(Character->GetVelocity());
			UAnimSequence* Side = nullptr;
			if (FMath::Abs(Local.Y) > FMath::Abs(Local.X)) Side = Local.Y < 0.0 ? Set->StrafeLeft.Get() : Set->StrafeRight.Get();
			else if (Local.X < 0.0) Side = Set->BackWalk;
			if (Side && Side->GetSkeleton() == InAnimInstance->CurrentSkeleton)
			{
				Clip = Side;
				DirectionalRate = FMath::Clamp(Local.Size2D() * 0.01 / FMath::Max(0.01f, Set->WalkMetersPerSecond), 0.05, 3.0);
			}
		}
		if (bMatched && Clip->GetSkeleton() == InAnimInstance->CurrentSkeleton && SelectedSequence != Clip)
		{
			SelectedSequence = Clip;
			bSequenceChanged = true;
		}
	}
	bHoldPose = bMatched && bAttackChannel && Instance->CurrentActionAnimationSignal.bHoldPose;
	if (Instance && bMatched)
	{
		AutomaticPlayRate = bAttackChannel ? Instance->CurrentActionAnimationPlayRate : Instance->CurrentBaseAnimationPlayRate;
		if (DirectionalRate > 0.0f) AutomaticPlayRate = DirectionalRate;
		if (!FMath::IsFinite(AutomaticPlayRate)) AutomaticPlayRate = 1.0f;
		if (bHoldPose) AutomaticPlayRate = 0.0f;
		bLoop = bAttackChannel ? (MotionType == ELxCharacterMotionType::Defend || Instance->bCurrentActionAnimationLoop) : Instance->bCurrentBaseAnimationLoop;
		RequestId = bAttackChannel ? Instance->ActionAnimationPlayRequestId : 0;
		NotifySource.bActionChannel = bAttackChannel;
		NotifySource.SkillId = bAttackChannel ? Instance->CurrentActionAnimationSignal.SkillId : FGameplayTag();
		NotifySource.CastId = bAttackChannel ? Instance->CurrentActionAnimationSignal.CastId : FGuid();
	}
	if (UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		// 原生蒙太奇操作仅允许在游戏线程执行；图首次相关后一帧开始播放。
		UAnimInstance* MutableInstance = const_cast<UAnimInstance*>(InAnimInstance);
		if (!bReceiveAnimationNotifies)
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
				if (MutableInstance->Montage_Play(Montage, AutomaticPlayRate, EMontagePlayReturnType::MontageLength, 0.0f, false) > 0.0f)
				{
					Active = MutableInstance->GetActiveInstanceForMontage(Montage);
					OwnedMontageInstanceId = Active ? Active->GetInstanceID() : INDEX_NONE;
					if (ULxAnimInstanceBase* ActionInstance = Cast<ULxAnimInstanceBase>(MutableInstance))
						ActionInstance->RegisterActionMontageSource(OwnedMontageInstanceId, NotifySource);
					// 缓存保持非循环蒙太奇的末帧，直到信号或上游选择发生变化。
					if (Active && (bCachePlaybackLastFrame || bHoldPose)) Active->bEnableAutoBlendOut = false;
					if (!bReceiveAnimationNotifies && OwnedMontageInstanceId != INDEX_NONE)
						if (ULxAnimInstanceBase* ActionInstance = Cast<ULxAnimInstanceBase>(MutableInstance))
							ActionInstance->DisableActionMontageNotifies(OwnedMontageInstanceId);
				}
				MontageRequestId = RequestId;
			}
			else if (bOwnsActive)
			{
				if (bHoldPose) Active->bEnableAutoBlendOut = false;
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
	GetEvaluateGraphExposedInputs().Execute(Context);
	UE::Anim::TScopedGraphMessage<FLxActionEventScope> EventScope(Context, NotifySource);
	if (bReceiveAnimationNotifies) UpdatePlayer(Context);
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
	if (Cast<UAnimMontage>(Animation))
	{
		MontageSlot.Update_AnyThread(Context);
	}
	else if (bPlaying)
	{
		const bool bRestart = bRestartFromCache || !bWasMatched || LastRequestId != RequestId || bSequenceChanged;
		if (Cast<UBlendSpace>(Animation))
		{
			BlendPlayer.SetPosition(BlendPosition);
			BlendPlayer.SetPlayRate(AutomaticPlayRate);
			BlendPlayer.SetLoop(bLoop);
			if (bRestart) BlendPlayer.Initialize_AnyThread(FAnimationInitializeContext(Context.AnimInstanceProxy));
			BlendPlayer.Update_AnyThread(Context);
		}
		else
		{
            SequencePlayer.SetSequence(SelectedSequence);
			SequencePlayer.SetPlayRate(AutomaticPlayRate);
			SequencePlayer.SetLoopAnimation(bLoop);
			if (bRestart) SequencePlayer.SetAccumulatedTime(0.0f);
			SequencePlayer.Update_AnyThread(Context);
		}
		bHasPlayed = true;
        bSequenceChanged = false;
	}
	bWasMatched = bPlaying;
	LastRequestId = RequestId;
}

void FLxAnimNode_ActionPlayer::Evaluate_AnyThread(FPoseContext& Output)
{
	if (Cast<UAnimMontage>(Animation)) MontageSlot.Evaluate_AnyThread(Output);
	else if (!bHasPlayed) Output.ResetToRefPose();
	else if (Cast<UBlendSpace>(Animation)) BlendPlayer.Evaluate_AnyThread(Output);
	else SequencePlayer.Evaluate_AnyThread(Output);
}

bool FLxAnimNode_ActionPlayer::CollectPlaybackEnd(UAnimInstance* Instance, FLxCharacterAnimationEvent& OutEvent)
{
	if (!bAttackChannel || !NotifySource.CastId.IsValid() || CompletedCastId == NotifySource.CastId
		|| bLoop || bHoldPose || !bRelevantLastFrame) return false;
	float Position = 0.0f;
	float Length = 0.0f;
	if (Cast<UAnimMontage>(Animation))
	{
		const FAnimMontageInstance* Montage = Instance->GetMontageInstanceForID(OwnedMontageInstanceId);
		if (!Montage || !Montage->Montage) return false;
		Position = Montage->GetPosition();
		Length = Montage->Montage->GetPlayLength();
	}
	else if (Cast<UBlendSpace>(Animation))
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
