#include "LxMotionEventModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedMovementModules.h"
#include "LxMotionStateModule.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxAnimNotify_ActionEvent.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "Animation/AnimComposite.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

namespace
{
	/** 近战窗口标记与已有动画资产一致。 */
	const FName MotionWindowOpen(TEXT("近战开始"));
	/** 关闭当前扫掠窗口。 */
	const FName MotionWindowClose(TEXT("近战结束"));
	/** 盾牌完成举起的通知。 */
	const FName MotionGuardHold(TEXT("格挡保持"));

	/** 只采集角色主骨骼的动画求值进度。 */
	const ULxAnimInstanceBase* MotionGraph(const AActor* Actor)
	{
		const auto* Character = Cast<ACharacter>(Actor);
		return Character && Character->GetMesh() ? Cast<ULxAnimInstanceBase>(Character->GetMesh()->GetAnimInstance()) : nullptr;
	}
}

ULxCharacterMovementManagementComponent* ULxMotionEventModule::Owner() const
{
	return CastChecked<ULxCharacterMovementManagementComponent>(GetOuter());
}

void ULxMotionEventModule::Reset()
{
	Id.Invalidate();
	Asset.Reset();
	Release = NAME_None;
	Consumed.Reset();
	Markers.Reset();
	Next = 0;
	Evaluation = 0;
	Clock = Missing = Elapsed = 0.00f;
	bWindowOpen = bFinished = false;
}

bool ULxMotionEventModule::IsGameplayMarker(FName Name) const
{
	return !Name.IsNone() && (Name == Release || Name == FLxCharacterAnimationEvent::ReleaseName()
		|| Name == FLxCharacterAnimationEvent::FinishName() || Name == MotionWindowOpen
		|| Name == MotionWindowClose || Name == MotionGuardHold);
}

void ULxMotionEventModule::Observe(const FLxMotionPlayback& Plan)
{
	if (!Plan.StateId.IsValid()) { Reset(); return; }
	const bool bNew = Id != Plan.StateId;
	if (!bNew && Asset.Get() == Plan.Asset) return;
	if (bNew) Reset();
	Id = Plan.StateId;
	Asset = Plan.Asset;
	auto* M = Owner();
	auto* Data = M->GetTransaction();
	Release = Data ? Data->GetMotionReleaseMarker(Plan.Signal.CastId) : FLxCharacterAnimationEvent::ReleaseName();
	Clock = Plan.StartPosition;
	Next = 0;
	Markers.Reset();
	if (!M->GetOwner()->HasAuthority() || Id != M->ManagedMotionId || !Plan.Style.bReceiveNotifies || Plan.bBlocked) return;
	const auto* Sequence = Cast<UAnimSequenceBase>(Plan.Asset);
	if (!Sequence) return;
	Collect(Sequence, 0.00f, 1.00f, 0.00f, Sequence->GetPlayLength(), 0);
	Markers.StableSort([](const FLxMotionMarker& A, const FLxMotionMarker& B)
	{
		if (A.Seconds != B.Seconds) return A.Seconds < B.Seconds;
		return A.Name != FLxCharacterAnimationEvent::FinishName() && B.Name == FLxCharacterAnimationEvent::FinishName();
	});
}

void ULxMotionEventModule::Collect(const UAnimSequenceBase* Sequence, float Offset, float TimeScale, float From, float To, int32 Depth)
{
	if (!Sequence || Depth > 4 || To < From || !FMath::IsFinite(TimeScale)) return;
	for (const FAnimNotifyEvent& Notify : Sequence->Notifies)
	{
		if (Notify.NotifyStateClass || !Notify.bTriggerOnDedicatedServer) continue;
		const auto* Action = Cast<ULxAnimNotify_ActionEvent>(Notify.Notify);
		const FName Name = Action ? Action->EventName : Notify.NotifyName;
		const float At = Notify.GetTriggerTime();
		if (IsGameplayMarker(Name) && At >= From - KINDA_SMALL_NUMBER && At <= To + KINDA_SMALL_NUMBER)
			Markers.Add(FLxMotionMarker{FMath::Max(0.00f, Offset + At * TimeScale), Name});
	}

	/** 合成和蒙太奇片段的裁剪、循环和反向播放都换算至父时间轴。 */
	auto ReadTrack = [this, Depth, Offset, TimeScale, From, To](const FAnimTrack& Track)
	{
		for (const auto& Segment : Track.AnimSegments)
		{
			const auto* Child = Segment.GetAnimReference().Get();
			const float Rate = Segment.GetValidPlayRate();
			if (!Child || !FMath::IsFinite(Rate) || FMath::IsNearlyZero(Rate) || Segment.AnimEndTime <= Segment.AnimStartTime) continue;
			const float Start = Rate < 0.00f ? Segment.AnimEndTime : Segment.AnimStartTime;
			const float Length = (Segment.AnimEndTime - Segment.AnimStartTime) / FMath::Abs(Rate);
			for (int32 Loop = 0; Loop < Segment.LoopingCount; ++Loop)
			{
				const float Origin = Segment.StartPos + Loop * Length;
				if (Origin > To) break;
				if (Origin + Length < From) continue;
				const float First = Start + FMath::Max(0.00f, From - Origin) * Rate;
				const float Last = Start + FMath::Min(Length, To - Origin) * Rate;
				Collect(Child, Offset + (Origin - Start / Rate) * TimeScale, TimeScale / Rate,
					FMath::Min(First, Last), FMath::Max(First, Last), Depth + 1);
			}
		}
	};
	if (const auto* Montage = Cast<UAnimMontage>(Sequence))
	{
		if (!Montage->SlotAnimTracks.IsEmpty()) ReadTrack(Montage->SlotAnimTracks[0].AnimTrack);
	}
	else if (const auto* Composite = Cast<UAnimComposite>(Sequence)) ReadTrack(Composite->AnimationTrack);
}

void ULxMotionEventModule::Submit(const FLxCharacterAnimationEvent& Event)
{
	auto* M = Owner();
	auto* T = M->GetTransaction();
	if (!M->bInitialized || !T || Event.NotifyName.IsNone()) return;
	const auto& Plan = M->Animation->Plan(Event.bActionChannel);
	if ((Event.MotionId.IsValid() && Event.MotionId != Plan.StateId) || Plan.bBlocked) return;
	const bool bFinish = Event.NotifyName == FLxCharacterAnimationEvent::FinishName();
	if (!Plan.Style.bReceiveNotifies && !bFinish) return;
	if (Event.bActionChannel)
	{
		if (!Id.IsValid() || Plan.StateId != Id || Event.CastId != Plan.Signal.CastId ||
			Event.SkillId != Plan.Signal.SkillId || bFinished) return;
		if (IsGameplayMarker(Event.NotifyName))
		{
			if (Plan.Signal.bHoldPose || !Event.CastId.IsValid()) return;
			if (Event.NotifyName == MotionWindowOpen)
			{
				if (bWindowOpen) return;
				bWindowOpen = true;
				Consumed.Remove(MotionWindowClose);
			}
			else
			{
				if (Consumed.Contains(Event.NotifyName)) return;
				Consumed.Add(Event.NotifyName);
				if (Event.NotifyName == MotionWindowClose) bWindowOpen = false;
			}
			// 已收到真实通知时同步消费对应时间点。失去求值后不会重新打开已经结束的窗口。
			if (Markers.IsValidIndex(Next) && Markers[Next].Name == Event.NotifyName) ++Next;
			bFinished = bFinish;
		}
		// 先记录消费结果再进入战斗回调，释放与结束均可能同步创建下一次动作。
		if (Event.CastId.IsValid() && Event.CastId == M->ManagedMotionId && M->GetOwner()->HasAuthority())
			T->NotifyCastMotion(Event);
	}
	else if (Event.CastId.IsValid() || IsGameplayMarker(Event.NotifyName)) return;
	T->OnAnimationEvent.Broadcast(Event);
	T->OnMotionNotify.Broadcast(Event);
	if (bFinish && Event.bActionChannel && M->GetOwner()->HasAuthority() && Event.CastId.IsValid()
		&& Event.CastId == M->ManagedMotionId && !M->Animation->Plan(true).Signal.bHoldPose)
		M->StopManagedMotion(Event.CastId);
}

void ULxMotionEventModule::Emit(FName Name)
{
	const auto& Plan = Owner()->Animation->Plan(true);
	FLxCharacterAnimationEvent Event;
	Event.bActionChannel = true;
	Event.MotionId = Id;
	Event.CastId = Plan.Signal.CastId;
	Event.SkillId = Plan.Signal.SkillId;
	Event.NotifyName = Name;
	Submit(Event);
}

float ULxMotionEventModule::Progress() const
{
	if (!Id.IsValid()) return 0.00f;
	const auto* M = Owner();
	const auto& Plan = M->Animation->Plan(true);
	if (Plan.Position >= 0.00f) return Plan.Position;
	if (const auto* Graph = MotionGraph(M->GetOwner()); Graph && Graph->PlayingActionId == Id && Missing < 0.10f)
		return Graph->PlayingPosition;
	if (Plan.Length <= 0.00f) return 0.00f;
	const float Progress = Clock / Plan.Length;
	return Plan.Signal.bLoop ? FMath::Frac(Progress) : FMath::Clamp(Progress, 0.00f, 1.00f);
}

void ULxMotionEventModule::Advance(float Seconds)
{
	if (!Id.IsValid() || bFinished || Seconds <= 0.00f || !FMath::IsFinite(Seconds)) return;
	auto* M = Owner();
	const auto& Plan = M->Animation->Plan(true);
	if (Plan.StateId != Id || Plan.Signal.bHoldPose || Plan.bBlocked) return;
	auto* Actor = M->GetOwner();
	const bool bServer = Actor->HasAuthority() && Id == M->ManagedMotionId;
	Elapsed += Seconds;
	Clock = Plan.Position >= 0.00f ? Plan.Position * Plan.Length : Clock + Seconds * Plan.EffectiveRate;
	const auto* Graph = MotionGraph(Actor);
	const bool bEvaluated = Graph && Graph->PlayingActionId == Id && Graph->EvaluationSerial != Evaluation;
	if (bEvaluated) Evaluation = Graph->EvaluationSerial;
	Missing = bEvaluated ? 0.00f : Missing + Seconds;
	if (!bServer) return;
	const bool bFallback = Actor->GetNetMode() == NM_DedicatedServer || !Graph || Missing >= 0.10f;
	const auto Expected = Id;
	if (bFallback)
	{
		// 一次卡顿可能越过多个标记。任何一个回调都可以结束、保持或替换这个动作。
		while (Markers.IsValidIndex(Next) && Markers[Next].Seconds <= Clock + KINDA_SMALL_NUMBER)
		{
			const auto Pending = Next;
			Emit(Markers[Pending].Name);
			if (Expected != Id || bFinished || !M->bInitialized || M->Animation->Plan(true).Signal.bHoldPose) return;
			// 相同的释放标记已由去重规则消费，也必须推进读取位置。
			if (Next == Pending) ++Next;
		}
	}
	else if (bEvaluated && Plan.Length > 0.00f)
	{
		// 已正常求值的部分不再重复补发，尤其不能重新打开刚关闭的近战窗口。
		const float Sample = Graph->PlayingPosition * Plan.Length;
		while (Markers.IsValidIndex(Next) && Markers[Next].Seconds <= Sample + KINDA_SMALL_NUMBER) ++Next;
	}
	if (Plan.Position >= 0.00f) return;
	const auto* Data = M->GetTransaction();
	const auto Action = Data ? Data->GetCombatAction().Action : ELxCombatAction::Idle;
	if (Action == ELxCombatAction::Draw || Action == ELxCombatAction::Guard) return;
	if (Plan.Duration > 0.00f)
	{
		if (Plan.Signal.bLoop && Action != ELxCombatAction::Raise) return;
		if ((!bFallback || Clock < Plan.Length - KINDA_SMALL_NUMBER) && Elapsed < Plan.Duration + 0.25f) return;
	}
	else if (Elapsed < (Action == ELxCombatAction::Shot ? 0.35f : 4.00f)) return;
	// 没有释放通知时，战斗模块按取消处理。绝不通过超时伪造释放事件。
	Emit(FLxCharacterAnimationEvent::FinishName());
}
