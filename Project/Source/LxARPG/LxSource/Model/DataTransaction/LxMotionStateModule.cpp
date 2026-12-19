#include "LxMotionStateModule.h"
#include "LxMotionConfigModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedMovementModules.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/Actor.h"

namespace
{
	/** 系统来源不允许被外部批量移除。 */
	const FName SampleSource(TEXT("移动采样"));
	/** 包含施法、武器和生命周期信号。 */
	const FName ActionSource(TEXT("动作信号"));
	/** 行为标签与姿态。 */
	const FName PoseSource(TEXT("行为姿态"));
	/** 优先判断大范围独占动作。 */
	bool IsActionChannel(ELxMotionChannel Channel)
	{
		return Channel == ELxMotionChannel::Action || Channel == ELxMotionChannel::Exclusive;
	}

	/** 初始化一次实例，网络端共享动作标识。 */
	FLxMotionState MakeState(const FLxCharacterMotionSignal& Signal, FName Source, double Time)
	{
		FLxMotionState State;
		State.Signal = Signal;
		State.Id = Signal.CastId.IsValid() ? Signal.CastId : FGuid::NewGuid();
		State.Source = Source;
		State.StartSeconds = Signal.StartSeconds >= 0.00f ? Signal.StartSeconds : Time;
		State.Tag = LxMotionRules::Tag(Signal.MotionType);
		State.Priority = LxMotionRules::Priority(Signal.MotionType);
		State.Channel = LxMotionRules::Channel(Signal.MotionType);
		return State;
	}
}

void ULxMotionStateModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxMotionStateModule, Requests);
}

ULxCharacterMovementManagementComponent* ULxMotionStateModule::Owner() const
{
	return CastChecked<ULxCharacterMovementManagementComponent>(GetOuter());
}

double ULxMotionStateModule::Now() const
{
	return LxMotionRules::Seconds(Owner()->GetWorld());
}

const FLxMotionState* ULxMotionStateModule::Find(FGuid Id) const
{
	if (!Id.IsValid()) return nullptr;
	const auto Matches = [Id](const FLxMotionState& Item){ return Item.Id == Id; };
	if (const auto* System = Automatic.FindByPredicate(Matches)) return System;
	return Requests.FindByPredicate(Matches);
}

const FLxMotionState* ULxMotionStateModule::Current(bool bAction) const
{
	return Find(bAction ? ActionId : BaseId);
}

void ULxMotionStateModule::Snapshot(TArray<FLxMotionState>& Out, bool bIncludeSuppressed) const
{
	Out.Reset();
	for (const auto* List : {&Automatic, &Requests})
		for (const auto& State : *List)
			if (bIncludeSuppressed || !State.bSuppressed) Out.Add(State);
}

FGameplayTagContainer ULxMotionStateModule::Tags() const
{
	FGameplayTagContainer Result;
	for (const auto* List : {&Automatic, &Requests})
	{
		for (const auto& State : *List)
		{
			if (State.bSuppressed) continue;
			Result.AddTag(State.Tag);
			if (State.Variant.IsValid()) Result.AddTag(State.Variant);
		}
	}
	return Result;
}

bool ULxMotionStateModule::IsRequested(FGuid Id) const
{
	return Id.IsValid() && Requests.ContainsByPredicate([Id](const FLxMotionState& S) { return S.Id == Id; });
}

float ULxMotionStateModule::Elapsed(FGuid Id) const
{
	const auto* State = Find(Id);
	return State ? FMath::Max(0.00, FMath::RoundToDouble((Now() - State->StartSeconds) * 100.00) * 0.01) : 0.00;
}

void ULxMotionStateModule::UpdateSignal(const FLxCharacterMotionSignal& Signal, bool bAction)
{
	const FName Source = bAction ? ActionSource : SampleSource;
	const int32 Index = Automatic.IndexOfByPredicate([Source](const FLxMotionState& S) { return S.Source == Source; });
	if (Signal.MotionType == ELxCharacterMotionType::None)
	{
		if (Index != INDEX_NONE)
		{
			Automatic.RemoveAt(Index);
			Resolve();
		}
		return;
	}
	if (Signal.MotionDirection.ContainsNaN() || !FMath::IsFinite(Signal.MotionSpeed)) return;
	if (Index != INDEX_NONE)
	{
		auto& S = Automatic[Index];
		if ((!bAction || Signal.CastId.IsValid()) && S.Signal.MotionType == Signal.MotionType && S.Signal.CastId == Signal.CastId && S.Signal.SkillId == Signal.SkillId)
		{
			S.Signal = Signal;
			Resolve(!bAction, false);
			return;
		}
		Automatic.RemoveAt(Index);
	}
	auto& State = Automatic.Add_GetRef(MakeState(Signal, Source, Now()));
	// 兼容已有蓝图的双通道信号。基础动画中也可能请求警戒或倒地。
	if (!bAction) State.Channel = ELxMotionChannel::Base;
	else if (!IsActionChannel(State.Channel)) State.Channel = ELxMotionChannel::Action;
	if (bAction && Signal.CastId.IsValid()) State.bInterruptible = false;
	Resolve(!bAction);
}

void ULxMotionStateModule::SetPosture(ELxCharacterMotionType Motion, bool bActive)
{
	auto Matches = [Motion](const FLxMotionState& S) { return S.Source == PoseSource && S.Signal.MotionType == Motion; };
	const int32 Index = Automatic.IndexOfByPredicate(Matches);
	if (bActive == (Index != INDEX_NONE)) return;
	if (bActive)
	{
		FLxCharacterMotionSignal Signal;
		Signal.MotionType = Motion;
		Signal.MotionSpeed = 1.00f;
		Signal.bLoop = LxMotionRules::Loops(Motion);
		Automatic.Add(MakeState(Signal, PoseSource, Now()));
	}
	else Automatic.RemoveAt(Index);
	Resolve();
}

void ULxMotionStateModule::SetExclusive(ELxCharacterMotionType Motion, bool bActive)
{
	if (Motion == ELxCharacterMotionType::Dead && bActive)
	{
		if (Owner()->GetOwner()->HasAuthority()) Requests.Reset();
		Automatic.RemoveAll([](const FLxMotionState& S) { return S.Source == ActionSource && S.Signal.MotionType != ELxCharacterMotionType::Dead; });
	}
	if (Motion == ELxCharacterMotionType::Dead && bActive && Automatic.ContainsByPredicate([](const FLxMotionState& S)
		{ return S.Source == ActionSource && S.Signal.MotionType == ELxCharacterMotionType::Dead; }))
	{
		Resolve();
		return;
	}
	SetPosture(Motion, bActive);
}

void ULxMotionStateModule::Hold(bool bHeld, float Position)
{
	for (auto& S : Automatic)
		if (S.Source == ActionSource && S.Id == ActionId)
		{
			S.Position = bHeld ? Position : -1.00f;
			S.Phase = bHeld ? ELxMotionPhase::Held : ELxMotionPhase::Active;
			Resolve();
			return;
		}
}

FGuid ULxMotionStateModule::Request(const FLxMotionStateRequest& Input)
{
	if (!Owner()->GetOwner()->HasAuthority() || !Owner()->IsAlive() || !LxMotionRules::Tag(Input.Motion).IsValid()
		|| Input.Motion == ELxCharacterMotionType::Dead || !FMath::IsFinite(Input.Rate) || Input.Rate <= 0.00f
		|| !FMath::IsFinite(Input.Duration) || Input.Duration < 0.00f || Owner()->bInRestPose) return {};
	// 在替换原有请求前校验。新动作被排斥时保留原状态和播放进度。
	if (Owner()->Config->Resolve(Input.Motion, Input.Skill, Input.Variant).bBlocked) return {};
	FLxCharacterMotionSignal Signal;
	Signal.MotionType = Input.Motion;
	Signal.MotionSpeed = Input.Rate;
	Signal.SkillId = Input.Skill;
	Signal.bLoop = LxMotionRules::Loops(Input.Motion);
	auto State = MakeState(Signal, Input.Source, Now());
	State.Priority = Input.Priority < 0 ? State.Priority : FMath::Min(Input.Priority, 99);
	State.Duration = Input.Duration > 0.00f ? FMath::Max(0.01f, FMath::RoundToFloat(Input.Duration * 100.00f) * 0.01f) : 0.00f;
	State.Variant = Input.Variant;
	State.bInterruptible = Input.bInterruptible;
	if (IsActionChannel(State.Channel))
	{
		if (Owner()->ManagedMotionId.IsValid()) return {};
		State.Signal.CastId = State.Id;
	}
	// 显式请求与同一通道的另一次显式动作互斥。被替代的旧动作不在结束后重播。
	const auto Conflicts = [&State](const FLxMotionState& Existing)
	{
		if (State.Channel == ELxMotionChannel::Posture) return Existing.Tag == State.Tag && Existing.Source == State.Source;
		if (State.Channel == ELxMotionChannel::Base) return Existing.Channel == ELxMotionChannel::Base;
		return IsActionChannel(Existing.Channel);
	};
	for (const auto& Existing : Requests)
		if (Conflicts(Existing) && (!Existing.bInterruptible || Existing.Priority > State.Priority)) return {};
	if (IsActionChannel(State.Channel))
		if (const auto* Active = Current(true); Active && (!Active->bInterruptible || Active->Priority > State.Priority)) return {};
	Requests.RemoveAll(Conflicts);
	if (Requests.Num() >= 32) return {};
	Requests.Add(State);
	Owner()->GetOwner()->ForceNetUpdate();
	Resolve();
	return State.Id;
}

int32 ULxMotionStateModule::Remove(FGuid Id, FName Source, bool bInterrupt)
{
	if (!Owner()->GetOwner()->HasAuthority() || (!Id.IsValid() && Source.IsNone())) return 0;
	const int32 Count = Requests.RemoveAll([=](const FLxMotionState& S)
	{
		return (!bInterrupt || S.bInterruptible) && (Id.IsValid() ? S.Id == Id : S.Source == Source);
	});
	if (Count)
	{
		Owner()->GetOwner()->ForceNetUpdate();
		Resolve();
	}
	return Count;
}

bool ULxMotionStateModule::SetPhase(FGuid Id, ELxMotionPhase Phase)
{
	if (!Owner()->GetOwner()->HasAuthority()) return false;
	for (auto& S : Requests)
		if (S.Id == Id)
		{
			if (S.Phase == Phase) return true;
			S.Phase = Phase;
			Owner()->GetOwner()->ForceNetUpdate();
			Resolve();
			return true;
		}
	return false;
}

void ULxMotionStateModule::Advance()
{
	if (bPending) Resolve();
	if (NextExpiry == TNumericLimits<double>::Max() || !Owner()->GetOwner()->HasAuthority()) return;
	const double Time = Now();
	if (Time < NextExpiry) return;
	Requests.RemoveAll([Time](const FLxMotionState& S) { return S.Duration > 0.00f && Time >= double(S.StartSeconds) + S.Duration; });
	Resolve();
}

bool ULxMotionStateModule::SetPlayback(FGuid Id, float Value, bool bPosition)
{
	if (!Owner()->GetOwner()->HasAuthority() || !Id.IsValid() || !FMath::IsFinite(Value)) return false;
	for (auto& S : Requests)
	{
		if (S.Id != Id) continue;
		if (bPosition)
		{
			if (Value < 0.00f || Value > 1.00f || Owner()->Config->Resolve(S.Signal.MotionType, S.Signal.SkillId).Style.RateMode != ELxMotionRateMode::Progress)
				return false;
			S.Position = Value;
		}
		else
		{
			if (Value <= 0.00f || Value > 10.00f) return false;
			S.RateScale = Value;
		}
		Owner()->GetOwner()->ForceNetUpdate();
		if (Id == BaseId || Id == ActionId) Owner()->Animation->RefreshPlan(Id == ActionId);
		else if (S.Channel == ELxMotionChannel::Posture) Owner()->Animation->RefreshPosturePlan();
		return true;
	}
	return false;
}

void ULxMotionStateModule::OnRep_Requests()
{
	// 统一解析已在编号变化时提交新动作，也会更新同一实例的速率和进度。
	Resolve();
}

void ULxMotionStateModule::Reset()
{
	Requests.Reset();
	Automatic.Reset();
	BaseId.Invalidate();
	ActionId.Invalidate();
	NextExpiry = TNumericLimits<double>::Max();
	bPending = bBaseDirty = bNotifyDirty = false;
}

void ULxMotionStateModule::Resolve(bool bRefreshBase, bool bNotify)
{
	bBaseDirty |= bRefreshBase;
	bNotifyDirty |= bNotify;
	if (bResolving) { bPending = true; return; }
	if (!Owner()->bInitialized) return;
	TGuardValue<bool> Guard(bResolving, true);
	int32 Passes = 0;
	do
	{
		bPending = false;
		const bool bSendBase = bBaseDirty;
		const bool bBroadcast = bNotifyDirty;
		bBaseDirty = bNotifyDirty = false;
		const FLxMotionState* Base = nullptr;
		const FLxMotionState* Action = nullptr;
		NextExpiry = TNumericLimits<double>::Max();
		for (const auto* List : {&Automatic, &Requests})
		{
			for (const auto& S : *List)
			{
				if (S.Duration > 0.00f) NextExpiry = FMath::Min(NextExpiry, double(S.StartSeconds) + S.Duration);
				if (S.Channel == ELxMotionChannel::Base && (!Base || S.Priority >= Base->Priority)) Base = &S;
				if (IsActionChannel(S.Channel) && (!Action || S.Priority >= Action->Priority)) Action = &S;
			}
		}
		const FGuid PreviousBase = BaseId, PreviousAction = ActionId;
		BaseId = Base ? Base->Id : FGuid();
		ActionId = Action ? Action->Id : FGuid();
		const bool bVariableLayer = Action && (Action->Signal.MotionType == ELxCharacterMotionType::Hurt ||
			Action->Signal.MotionType == ELxCharacterMotionType::UseConsumable);
		const bool bExclusive = Action && Action->Channel == ELxMotionChannel::Exclusive &&
			!(bVariableLayer && Owner()->Config->Resolve(Action->Signal.MotionType, Action->Signal.SkillId).bUseLayer);
		for (auto* List : {&Automatic, &Requests})
			for (auto& S : *List)
				S.bSuppressed = bExclusive ? S.Id != ActionId : (S.Channel == ELxMotionChannel::Base ? S.Id != BaseId :
					IsActionChannel(S.Channel) && S.Id != ActionId);
		// 广播可能触发下一次请求，先保存值，禁止回调后使用数组中的指针。
		const auto BaseSignal = Base ? Base->Signal : FLxCharacterMotionSignal();
		const auto ActionSignal = Action ? Action->Signal : FLxCharacterMotionSignal();
		const bool bHeld = Action && Action->Phase == ELxMotionPhase::Held;
		if (BaseId != PreviousBase || (bSendBase && Base)) Owner()->PresentSignal(BaseSignal, false);
		if (!Owner()->bInitialized) break;
		if (ActionId != PreviousAction) Owner()->PresentSignal(ActionSignal, true);
		if (!Owner()->bInitialized) break;
		if (ActionId.IsValid() && Owner()->Animation->GetCurrentActionAnimationSignal().bHoldPose != bHeld)
			Owner()->Animation->SetSkillActionPoseHeld(bHeld);
		if (bBroadcast)
		{
			// 姿态或装备变化仅换资源，不重发动作开始。已由战斗锁定的动作按原指令完成。
			if (BaseId.IsValid() && BaseId == PreviousBase && !bSendBase) Owner()->Animation->RefreshPlan(false);
			if (ActionId.IsValid() && ActionId == PreviousAction &&
				(!Owner()->ManagedMotionId.IsValid() || (bVariableLayer && PreviousBase != BaseId)))
				Owner()->Animation->RefreshPlan(true);
			Owner()->Animation->RefreshPosturePlan();
			if (auto* Data = Owner()->GetTransaction()) Data->OnMotionStatesChanged.Broadcast();
		}
	} while (bPending && Owner()->bInitialized && ++Passes < 8);
}
