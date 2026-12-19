#include "LxManagedSkillCastModule.h"
#include "LxManagedAttackModules.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"

namespace
{
	/** 客户端按住施法瞄准的上报周期，单位为秒；不随图像帧率增加网络请求。 */
	constexpr float ManagedAimUpdateIntervalSeconds = 0.10f;

	/** 瞄准点相对施法角色允许的最远距离，单位为米，仅在引擎坐标边界换算为厘米。 */
	constexpr double ManagedAimLimitMeters = 10000.00;
}

ULxManagedSkillCastModule::ULxManagedSkillCastModule()
{
}

void ULxManagedSkillCastModule::InitializeModule(ULxCharacterCombatManagementComponent* InOwnerComponent)
{
	OwnerComponent = InOwnerComponent;
	CurrentCastContext = MakeSkillCastContext(this);
}

void ULxManagedSkillCastModule::ShutdownModule()
{
	StopAllToggleSkills();
	CancelCurrentSkillRelease();
	EndSustainedAimTracking();
	OwnerComponent = nullptr;
}

FLxSkillCastContext ULxManagedSkillCastModule::MakeSkillCastContext(UObject* SourceObject, AActor* TargetActor,
	FVector AimLocation, bool bHasAimLocation, FVector AimDirection, bool bHasAimDirection) const
{
	FLxSkillCastContext CastContext;
	CastContext.WorldContextObject = GetTransaction();
	CastContext.CasterActor = GetOwner();
	CastContext.TargetActor = TargetActor;
	CastContext.SourceObject = SourceObject;
	CastContext.AimLocation = AimLocation;
	CastContext.bHasAimLocation = bHasAimLocation;
	CastContext.AimDirection = bHasAimDirection ? AimDirection.GetSafeNormal() : AimDirection;
	CastContext.bHasAimDirection = bHasAimDirection;

	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		CastContext.InstigatorController = OwnerPawn->GetController();
	}
	else if (const AActor* OwnerActor = GetOwner())
	{
		CastContext.InstigatorController = OwnerActor->GetInstigatorController();
	}

	if (const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner()))
	{
		CastContext.SpawnTransform = OwnerCharacter->GetSkillReleaseAnchorTransform();
		CastContext.bOverrideSpawnTransform = false;
	}
	else if (const AActor* OwnerActor = GetOwner())
	{
		CastContext.SpawnTransform = OwnerActor->GetActorTransform();
	}

	return CastContext;
}

bool ULxManagedSkillCastModule::InitializeSkillForCast(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || !InSkill->FlowAsset)
	{
		return false;
	}
	if (InSkill->FlowAsset)
	{
		FText Error;
		if (!InSkill->FlowAsset->Validate(Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("拒绝释放未完成的技能流程：%s"), *Error.ToString());
			return false;
		}
	}

	// 只对新背包运行实例复制一次技能图。旧图和旧装备窗口仍供原系统使用。
	if (InSkill->FlowAsset->Nodes.ContainsByPredicate([](const ULxSkillFlowNode* Node)
		{ return Node && Node->Kind == ELxSkillFlowNodeKind::WeaponWindow; }))
	{
		auto* Runtime = DuplicateObject<ULxSkillFlowAsset>(InSkill->FlowAsset.Get(), InSkill);
		Runtime->SetFlags(RF_Transient);
		for (ULxSkillFlowNode* Node : Runtime->Nodes)
		{
			if (!Node || Node->Kind != ELxSkillFlowNodeKind::WeaponWindow) continue;
			// 复用原图的命中和结束出口，扫掠与开关窗口全部由新近战模块处理。
			Node->Kind = ELxSkillFlowNodeKind::Marker;
			Node->MarkerClass = ALxManagedWeaponContact::StaticClass();
			Node->Marker.LifeSpec.Duration = 0.00f;
			Node->SpawnLocation = ELxSkillUnitResultSpawnLocationType::CasterLocation;
		}
		InSkill->FlowAsset = Runtime;
	}
	CurrentCastContext = NormalizeCastContext(InCastContext);
	const auto* Item = Cast<ULxSkillItem>(CurrentCastContext.SourceObject.Get());
	const auto* Character = GetCharacterOwner();
	if (Item && Item->GetRuneSkillId().IsValid() && Cast<ALxPlayerCharacter>(Character))
	{
		const auto* Backpack = GetTransaction();
		if (!Backpack || !Backpack->CanCastRuneRecipe(Item->GetRuneSkillId())) return false;
	}
	InSkill->OnSkillHitEntriesReady.RemoveAll(this);
	InSkill->OnSkillHitEntriesReady.AddUObject(this, &ULxManagedSkillCastModule::HandleSkillHitEntriesReady);
	InSkill->OnPersistentSkillHitEntriesReady.RemoveAll(this);
	InSkill->OnPersistentSkillHitEntriesReady.AddUObject(this, &ULxManagedSkillCastModule::HandlePersistentSkillHitEntriesReady);
	InSkill->OnSkillEffectsRemoved.RemoveAll(this);
	InSkill->OnSkillEffectsRemoved.AddUObject(this, &ULxManagedSkillCastModule::HandleSkillEffectsRemoved);
	InSkill->PrepareSkillForCast(CurrentCastContext);
	return true;
}

bool ULxManagedSkillCastModule::ReleaseSkillDirectly(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	CurrentCastingSkill = InSkill;
	SetSkillCastState(ELxSkillCastState::DirectReleasing);
	if (CurrentCastingSkill != InSkill || SkillCastState != ELxSkillCastState::DirectReleasing) return false;
	if (!InSkill->TryBeginDirectSkillReleaseTiming())
	{
		ResetSkillCastState();
		return false;
	}

	BeginAnimationSkillRelease(InSkill, ELxManagedReleaseExecution::Direct);
	return true;
}

bool ULxManagedSkillCastModule::StartSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	CurrentCastingSkill = InSkill;
	SetSkillCastState(ELxSkillCastState::Charging);
	if (CurrentCastingSkill != InSkill || SkillCastState != ELxSkillCastState::Charging) return false;
	ChargingSkill = InSkill;
	ChargingSkillItem = nullptr;
	if (!InSkill->BeginSkillCharge())
	{
		ResetSkillCastState();
		return false;
	}

	return true;
}

bool ULxManagedSkillCastModule::EndSkillCharge(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	ULxSkill* SkillToEnd = InSkill ? InSkill : ChargingSkill.Get();
	if (SkillCastState != ELxSkillCastState::Charging || SkillToEnd == nullptr
		|| SkillToEnd != CurrentCastingSkill || !InitializeSkillForCast(SkillToEnd, InCastContext)
		|| !SkillToEnd->TryBeginChargeSkillReleaseTiming())
	{
		return false;
	}

	ChargingSkill = nullptr;
	ChargingSkillItem = nullptr;
	SetSkillCastState(ELxSkillCastState::DirectReleasing);
	if (CurrentCastingSkill != SkillToEnd || SkillCastState != ELxSkillCastState::DirectReleasing) return false;
	BeginAnimationSkillRelease(SkillToEnd, ELxManagedReleaseExecution::Charge);
	return true;
}

bool ULxManagedSkillCastModule::StartSustainedRelease(ULxSkill* InSkill, const FLxSkillCastContext& InCastContext)
{
	if (!IsSkillCastIdle() || OwnerComponent == nullptr || !OwnerComponent->CanStartSkillCast()
		|| !InSkill || !InitializeSkillForCast(InSkill, InCastContext))
	{
		return false;
	}

	CurrentCastingSkill = InSkill;
	SetSkillCastState(ELxSkillCastState::SustainedReleasing);
	if (CurrentCastingSkill != InSkill || SkillCastState != ELxSkillCastState::SustainedReleasing) return false;
	SustainedSkill = InSkill;
	if (!InSkill->TryBeginSustainedSkillReleaseTiming())
	{
		ResetSkillCastState();
		return false;
	}

	BeginAnimationSkillRelease(InSkill, ELxManagedReleaseExecution::Sustained);
	BeginSustainedAimTracking();
	return true;
}

bool ULxManagedSkillCastModule::StopSustainedRelease(ULxSkill* InSkill)
{
	ULxSkill* SkillToStop = InSkill ? InSkill : SustainedSkill.Get();
	if (SkillCastState != ELxSkillCastState::SustainedReleasing || !SkillToStop
		|| SkillToStop != CurrentCastingSkill || SkillToStop != SustainedSkill)
	{
		return false;
	}

	ClearAnimationSkillRelease(true);
	const bool bStopped = SkillToStop->TryStopSustainedRelease();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	EndSustainedAimTracking();
	ResetSkillCastState();
	return bStopped;
}

bool ULxManagedSkillCastModule::CancelSustainedRelease(ULxSkill* InSkill)
{
	ULxSkill* SkillToCancel = InSkill ? InSkill : SustainedSkill.Get();
	if (SkillCastState != ELxSkillCastState::SustainedReleasing || !SkillToCancel
		|| SkillToCancel != CurrentCastingSkill || SkillToCancel != SustainedSkill)
	{
		return false;
	}

	ClearAnimationSkillRelease(true);
	const bool bCancelled = SkillToCancel->TryCancelSustainedRelease();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	EndSustainedAimTracking();
	ResetSkillCastState();
	return bCancelled;
}

bool ULxManagedSkillCastModule::CancelCurrentSkillRelease()
{
	if (bHoldingSkillCast) return StopHeldSkillCast(true);
	if (IsSkillCastIdle())
	{
		return false;
	}

	ULxSkill* SkillToCancel = CurrentCastingSkill.Get();
	bool bCancelled = false;
	if (SkillToCancel)
	{
		ClearAnimationSkillRelease(true);
		bCancelled = SkillCastState == ELxSkillCastState::SustainedReleasing
			? SkillToCancel->TryCancelSustainedRelease()
			: SkillToCancel->TryCancelSkillRelease();
		if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	}

	EndSustainedAimTracking();
	ResetSkillCastState();
	return bCancelled;
}

bool ULxManagedSkillCastModule::FinishCurrentSkillRelease(ULxSkill* InSkill)
{
	if (bHoldingSkillCast && InSkill == CurrentCastingSkill) return true;
	if (IsSkillCastIdle() || InSkill == nullptr || InSkill != CurrentCastingSkill
		|| PendingSkillReleaseExecution != ELxManagedReleaseExecution::None)
	{
		return false;
	}

	EndSustainedAimTracking();
	ResetSkillCastState();
	return true;
}

bool ULxManagedSkillCastModule::HandleSkillReleaseInput(ULxSkill* InSkill, ELxSkillReleaseInputState InInputState, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || InInputState == ELxSkillReleaseInputState::None)
	{
		return false;
	}

	if (AActor* OwnerActor = GetOwner(); OwnerActor && !OwnerActor->HasAuthority())
	{
		const FGameplayTag SkillItemIDTag = ResolveSkillItemIDTag(InSkill);
		if (!SkillItemIDTag.IsValid())
		{
			return false;
		}

		const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext);
		if (OwnerComponent == nullptr) return false;
		const auto* Item = Cast<ULxSkillItem>(InSkill->GetOuter());
		OwnerComponent->ServerHandleSkillItemReleaseInput(SkillItemIDTag, InInputState, SkillContext.TargetActor,
			SkillContext.AimLocation, SkillContext.bHasAimLocation,
			SkillContext.AimDirection, SkillContext.bHasAimDirection, Item ? Item->GetRuneSkillId() : FGuid());
		return true;
	}

	return HandleSkillReleaseInputAuthority(InSkill, InInputState, InCastContext);
}

bool ULxManagedSkillCastModule::HandleSkillReleaseInputAuthority(ULxSkill* InSkill,
	ELxSkillReleaseInputState InInputState, const FLxSkillCastContext& InCastContext)
{
	if (!InSkill || InInputState == ELxSkillReleaseInputState::None)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext);
	switch (InSkill->GetSkillReleaseType())
	{
	case ELxSkillReleaseType::Toggle:
		if (InInputState == ELxSkillReleaseInputState::Start) return ToggleSkill(InSkill, SkillContext);
		// 松开不关闭后台效果；只有再次按下才切换。
		return InInputState == ELxSkillReleaseInputState::End;
	case ELxSkillReleaseType::DirectRelease:
		if (InInputState == InSkill->GetDirectReleaseInputState())
		{
			if (InSkill->ShouldStopPersistentSkillOnRepeatedRelease() && InSkill->IsPersistentSkillUnitGroupActive())
			{
				return InSkill->TryStopPersistentSkillUnitGroup();
			}
			return ReleaseSkillDirectly(InSkill, SkillContext);
		}
		break;
	case ELxSkillReleaseType::ChargeRelease:
		if (InInputState == ELxSkillReleaseInputState::Start)
		{
			return StartSkillCharge(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::End)
		{
			return EndSkillCharge(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::Cancel && ChargingSkill == InSkill)
		{
			return CancelCurrentSkillRelease();
		}
		break;
	case ELxSkillReleaseType::SustainedRelease:
		if (InInputState == ELxSkillReleaseInputState::Start)
		{
			return StartSustainedRelease(InSkill, SkillContext);
		}
		if (InInputState == ELxSkillReleaseInputState::End)
		{
			return StopSustainedRelease(InSkill);
		}
		if (InInputState == ELxSkillReleaseInputState::Cancel)
		{
			return CancelSustainedRelease(InSkill);
		}
		break;
	default:
		break;
	}

	return false;
}

void ULxManagedSkillCastModule::BeginAnimationSkillRelease(ULxSkill* InSkill,
	ELxManagedReleaseExecution InExecutionType)
{
	if (!InSkill || !GetWorld())
	{
		if (InSkill)
		{
			InSkill->CancelSkillReleaseTiming();
		}
		ResetSkillCastState();
		return;
	}

	ClearAnimationSkillRelease(false);
	PendingSkillReleaseExecution = InExecutionType;
	ActiveCastId = FGuid::NewGuid();
	ActiveSkillId = ResolveSkillItemIDTag(InSkill);
	bReleaseExecuted = false;
	if (!OwnerComponent || !OwnerComponent->RequestSkillMotion(ActiveCastId, ActiveSkillId, InSkill->AnimationMotionType))
		CancelCurrentSkillRelease();
}

void ULxManagedSkillCastModule::ExecuteAnimationSkillRelease()
{
	if (bHoldingSkillCast && PendingSkillReleaseExecution == ELxManagedReleaseExecution::ManaCharge)
	{
		ReportHeldCastPoseReady();
		return;
	}
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Skill)
	{
		ClearAnimationSkillRelease(false);
		ResetSkillCastState();
		return;
	}

	// 先消费执行点，技能蓝图回调即使重入也不能再次创建实体。
	if (bReleaseExecuted) return;
	bReleaseExecuted = true;
	const FGuid ExecutingCast = ActiveCastId;
	bool bSucceeded = false;
	switch (PendingSkillReleaseExecution)
	{
	case ELxManagedReleaseExecution::Direct:
		bSucceeded = Skill->ExecuteDirectSkillRelease();
		break;
	case ELxManagedReleaseExecution::Charge:
		bSucceeded = Skill->ExecuteChargeSkillRelease();
		break;
	case ELxManagedReleaseExecution::Sustained:
		bSucceeded = Skill->ExecuteSustainedSkillRelease();
		break;
	default:
		break;
	}
	if (bSucceeded)
	{
		if (OwnerComponent && ActiveCastId == ExecutingCast) OwnerComponent->OpenStrike(Skill);
		LastSuccessfulCast = ExecutingCast;
		LastSuccessfulTime = GetWorld()->GetTimeSeconds();
	}
	else
	{
		// 流程创建失败必须解除动画和持续释放占用，不能等同于已经执行成功。
		CancelCurrentSkillRelease();
	}
}

void ULxManagedSkillCastModule::HandleAnimationEvent(const FLxCharacterAnimationEvent& Event)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CurrentCastingSkill
		|| !Event.bActionChannel || !ActiveCastId.IsValid() || Event.CastId != ActiveCastId
		|| Event.SkillId != ActiveSkillId || PendingSkillReleaseExecution == ELxManagedReleaseExecution::None)
	{
		return;
	}
	const auto* Flow = CurrentCastingSkill->FlowAsset.Get();
	const FName Release = Flow ? Flow->ReleaseNotify : FLxCharacterAnimationEvent::ReleaseName();
	if (Event.NotifyName == Release) ExecuteAnimationSkillRelease();
	else if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName()) CompleteAnimationSkillRelease();
}

void ULxManagedSkillCastModule::CompleteAnimationSkillRelease()
{
	if (bHoldingSkillCast && bHeldPoseReady) return;
	if (!bReleaseExecuted)
	{
		CancelCurrentSkillRelease();
		return;
	}
	const FGuid FinishingCast = ActiveCastId;
	if (OwnerComponent) OwnerComponent->CloseStrike(FinishingCast, true);
	// 最后一次扫掠可能触发死亡或打断，不能清除回调中新建的施法。
	if (FinishingCast != ActiveCastId) return;
	ActiveCastId.Invalidate();
	ULxSkill* Skill = CurrentCastingSkill.Get();
	const ELxManagedReleaseExecution CompletedExecution = PendingSkillReleaseExecution;
	PendingSkillReleaseExecution = ELxManagedReleaseExecution::None;
	if (!Skill)
	{
		ResetSkillCastState();
		return;
	}

	Skill->CompleteSkillReleaseTiming();
	if (OwnerComponent) OwnerComponent->RequestStopSkillActionAnimation();
	if (CompletedExecution != ELxManagedReleaseExecution::Sustained
		&& !Skill->ShouldHoldReleaseStateUntilExplicitFinish())
	{
		ResetSkillCastState();
	}
}

void ULxManagedSkillCastModule::ClearAnimationSkillRelease(bool bCancelSkillTiming)
{
	if (ActiveCastId.IsValid() && GetOwner())
		if (OwnerComponent) OwnerComponent->CloseStrike(ActiveCastId, false);
	ActiveCastId.Invalidate();
	ActiveSkillId = FGameplayTag();
	bReleaseExecuted = false;

	if (bCancelSkillTiming && CurrentCastingSkill)
	{
		CurrentCastingSkill->CancelSkillReleaseTiming();
	}
	PendingSkillReleaseExecution = ELxManagedReleaseExecution::None;
}

FGameplayTag ULxManagedSkillCastModule::ResolveSkillItemIDTag(const ULxSkill* InSkill) const
{
	ULxSkillItem* SkillItem = InSkill ? Cast<ULxSkillItem>(InSkill->GetOuter()) : nullptr;
	return SkillItem && SkillItem->ItemIsValid() ? SkillItem->ItemIDTag() : FGameplayTag();
}

bool ULxManagedSkillCastModule::ReleaseSkillItemDirectly(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext, InSkillItem);
	return HandleSkillReleaseInput(Skill, Skill->GetSkillReleaseType() == ELxSkillReleaseType::Toggle
		? ELxSkillReleaseInputState::Start : Skill->GetDirectReleaseInputState(), SkillContext);
}

bool ULxManagedSkillCastModule::StartUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	if (!InSkillItem || !InSkillItem->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = InSkillItem->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	const FLxSkillCastContext SkillContext = NormalizeCastContext(InCastContext, InSkillItem);
	const bool bHandled = HandleSkillReleaseInput(Skill, ELxSkillReleaseInputState::Start, SkillContext);
	if (bHandled && Skill->CanSkillCharge())
	{
		ChargingSkillItem = InSkillItem;
	}
	else if (bHandled && Skill->IsSustainedReleaseSkill())
	{
		SustainedSkillItem = InSkillItem;
	}
	return bHandled;
}

bool ULxManagedSkillCastModule::EndUseSkillItem(ULxSkillItem* InSkillItem, const FLxSkillCastContext& InCastContext)
{
	ULxSkillItem* SkillItemToEnd = InSkillItem
		? InSkillItem
		: (SustainedSkillItem ? SustainedSkillItem.Get() : ChargingSkillItem.Get());
	if (!SkillItemToEnd || !SkillItemToEnd->ItemIsValid())
	{
		return false;
	}

	ULxSkill* Skill = SkillItemToEnd->GetOrCreateSkillObject();
	if (!Skill)
	{
		return false;
	}

	return HandleSkillReleaseInput(Skill, ELxSkillReleaseInputState::End, NormalizeCastContext(InCastContext, SkillItemToEnd));
}

FLxSkillCastContext ULxManagedSkillCastModule::NormalizeCastContext(const FLxSkillCastContext& InCastContext, UObject* SourceObject) const
{
	FLxSkillCastContext Result = InCastContext;
	// 施法上下文保留事务来源，后续生成的流程实例据此选择新结算路径。
	Result.WorldContextObject = GetTransaction();
	Result.CasterActor = GetOwner();

	if (!Result.InstigatorController)
	{
		if (const APawn* CasterPawn = Cast<APawn>(Result.CasterActor))
		{
			Result.InstigatorController = CasterPawn->GetController();
		}
		else if (const AActor* CasterActor = Result.CasterActor)
		{
			Result.InstigatorController = CasterActor->GetInstigatorController();
		}
	}

	if (!Result.SourceObject)
	{
		Result.SourceObject = SourceObject ? SourceObject : const_cast<ULxManagedSkillCastModule*>(this);
	}

	if (!Result.bOverrideSpawnTransform && Result.CasterActor)
	{
		if (const ALxBaseCharacter* CasterCharacter = Cast<ALxBaseCharacter>(Result.CasterActor))
		{
			Result.SpawnTransform = CasterCharacter->GetSkillReleaseAnchorTransform();
		}
		else
		{
			Result.SpawnTransform = Result.CasterActor->GetActorTransform();
		}
	}

	if (Result.bHasAimDirection)
	{
		Result.AimDirection = Result.AimDirection.GetSafeNormal();
	}

	return Result;
}
void ULxManagedSkillCastModule::ResetSkillCastState()
{
	ClearAnimationSkillRelease(false);
	CurrentCastingSkill = nullptr;
	ChargingSkill = nullptr;
	ChargingSkillItem = nullptr;
	SustainedSkill = nullptr;
	SustainedSkillItem = nullptr;
	// 先清空引用再广播空闲状态，允许监听者安全提交下一次释放请求。
	SetSkillCastState(ELxSkillCastState::Idle);
}

void ULxManagedSkillCastModule::SetSkillCastState(const ELxSkillCastState InNewState)
{
	if (SkillCastState == InNewState)
	{
		return;
	}

	const bool bWasCasting = SkillCastState != ELxSkillCastState::Idle;
	SkillCastState = InNewState;
	if (auto* T = GetTransaction())
	{
		static const FName Source(TEXT("战斗施法"));
		T->RemoveStateTagsFromSource(Source);
		if (SkillCastState != InNewState) return;
		if (InNewState == ELxSkillCastState::Charging)
			T->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Charging, Source);
		if (InNewState == ELxSkillCastState::DirectReleasing || InNewState == ELxSkillCastState::SustainedReleasing)
			T->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Casting, Source);
		if (InNewState == ELxSkillCastState::SustainedReleasing)
			T->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Sustaining, Source);
		if (SkillCastState != InNewState) return;
		const bool bCasting = InNewState != ELxSkillCastState::Idle;
		if (bWasCasting != bCasting) T->SetCastFacing(bCasting, CurrentCastContext.AimDirection);
		if (SkillCastState == InNewState) T->OnSkillCastStateChanged.Broadcast(InNewState);
	}
	if (OwnerComponent) OwnerComponent->OnDataChange.Broadcast();
}

void ULxManagedSkillCastModule::BeginSustainedAimTracking(ULxSkill* AimSkill)
{
	ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	if (!PlayerCharacter || !PlayerCharacter->IsLocallyControlled()) return;
	if (!AimSkill) AimSkill = CurrentCastingSkill ? CurrentCastingSkill.Get() : SustainedSkill.Get();
	auto* Aim = OwnerComponent ? OwnerComponent->AimModule.Get() : nullptr;
	if (Aim && AimSkill) Aim->SetTrackedAimFlow(AimSkill->FlowAsset);
	if (SustainedAimComponent) return;
	SustainedAimComponent = Aim;
	if (!SustainedAimComponent)
	{
		return;
	}

	if (!SustainedAimComponent->OnAimResultChanged.IsBoundToObject(this))
	{
		SustainedAimComponent->OnAimResultChanged.AddUObject(this, &ULxManagedSkillCastModule::HandleAimResultChanged);
	}
	SustainedAimComponent->AddAimResultUpdateRequest();
	if (bHoldingSkillCast && !PlayerCharacter->HasAuthority() && GetWorld())
	{
		FLxPlayerAimResult AimResult;
		if (SustainedAimComponent->CalculateTrackedAimResult(AimResult)) HandleAimResultChanged(AimResult);
		GetWorld()->GetTimerManager().SetTimer(HeldAimUpdateTimer, this,
			&ULxManagedSkillCastModule::FlushHeldAimUpdate, ManagedAimUpdateIntervalSeconds, true);
	}
}

void ULxManagedSkillCastModule::EndSustainedAimTracking()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(HeldAimUpdateTimer);
	bHasPendingHeldAim = false;
	PendingHeldAimContext = FLxSkillCastContext();
	LastReceivedHeldAimTime = -1.0;
	if (!SustainedAimComponent)
	{
		return;
	}

	SustainedAimComponent->OnAimResultChanged.RemoveAll(this);
	SustainedAimComponent->SetTrackedAimFlow(nullptr);
	SustainedAimComponent->RemoveAimResultUpdateRequest();
	SustainedAimComponent = nullptr;
}

void ULxManagedSkillCastModule::HandleAimResultChanged(const FLxPlayerAimResult& AimResult)
{
	if ((!bHoldingSkillCast && !SustainedSkill) || AimResult.SkillDirection.ContainsNaN()
		|| AimResult.AimLocation.ContainsNaN() || AimResult.SkillDirection.IsNearlyZero())
	{
		return;
	}

	if (auto* T = GetTransaction()) T->UpdateCastFacing(AimResult.CameraRayDirection);
	if (bHoldingSkillCast)
	{
		PendingHeldAimContext.TargetActor = AimResult.TargetActor;
		PendingHeldAimContext.AimLocation = AimResult.AimLocation;
		PendingHeldAimContext.AimDirection = AimResult.SkillDirection.GetSafeNormal();
		bHasPendingHeldAim = true;
		if (GetOwner() && GetOwner()->HasAuthority())
			ApplyHeldAimUpdate(AimResult.TargetActor, AimResult.AimLocation, AimResult.SkillDirection);
		return;
	}

	CurrentCastContext.TargetActor = AimResult.TargetActor;
	CurrentCastContext.AimLocation = AimResult.AimLocation;
	CurrentCastContext.bHasAimLocation = true;
	CurrentCastContext.AimDirection = AimResult.SkillDirection;
	CurrentCastContext.bHasAimDirection = true;
	CurrentCastContext.SpawnTransform = FTransform(AimResult.SkillDirection.Rotation(), AimResult.ReleaseLocation);
	SustainedSkill->TryUpdateSustainedReleaseTransform(CurrentCastContext.SpawnTransform);
	if (auto* T = GetTransaction()) T->UpdateCastFacing(CurrentCastContext.AimDirection);
}

void ULxManagedSkillCastModule::FlushHeldAimUpdate()
{
	const ALxPlayerCharacter* Character = Cast<ALxPlayerCharacter>(GetOwner());
	if (!Character || !Character->IsLocallyControlled() || Character->HasAuthority()
		|| !bHoldingSkillCast || !OwnerComponent)
	{
		EndSustainedAimTracking();
		return;
	}
	if (!bHasPendingHeldAim) return;
	OwnerComponent->ServerUpdateHeldSkillAim(HeldSkillId, PendingHeldAimContext.TargetActor,
		PendingHeldAimContext.AimLocation, PendingHeldAimContext.AimDirection);
}

void ULxManagedSkillCastModule::HandleHeldAimInputFromServer(const FGameplayTag InSkillItemIDTag,
	AActor* InTargetActor, const FVector InAimLocation, const FVector InAimDirection)
{
	const ALxBaseCharacter* Character = GetCharacterOwner();
	const auto* Attributes = GetTransaction();
	if (!Character || !Character->HasAuthority() || !Cast<APlayerController>(Character->GetController())
		|| !bHoldingSkillCast || !CurrentCastingSkill || HeldSkillId != InSkillItemIDTag
		|| !Attributes || !Attributes->IsCharacterAlive() || !GetWorld()
		|| InAimLocation.ContainsNaN() || InAimDirection.ContainsNaN()
		|| !FMath::IsNearlyEqual(InAimDirection.SizeSquared(), 1.0, 0.02)) return;
	const FVector ReleaseLocation = Character->GetSkillReleaseAnchorTransform().GetLocation();
	if (FVector::DistSquared(ReleaseLocation, InAimLocation) > FMath::Square(ManagedAimLimitMeters * 100.0)) return;
	const double CurrentTime = GetWorld()->GetTimeSeconds();
	if (LastReceivedHeldAimTime >= 0.0 && CurrentTime - LastReceivedHeldAimTime < ManagedAimUpdateIntervalSeconds * 0.80) return;
	LastReceivedHeldAimTime = CurrentTime;
	if (InTargetActor && (!IsValid(InTargetActor) || InTargetActor->GetWorld() != GetWorld())) InTargetActor = nullptr;
	ApplyHeldAimUpdate(InTargetActor, InAimLocation, InAimDirection);
}

void ULxManagedSkillCastModule::ApplyHeldAimUpdate(AActor* InTargetActor, const FVector& InAimLocation,
	const FVector& InAimDirection)
{
	ALxBaseCharacter* Character = GetCharacterOwner();
	ULxSkill* Skill = CurrentCastingSkill.Get();
	if (!Character || !Character->HasAuthority() || !bHoldingSkillCast || !Skill) return;
	const FVector ReleaseLocation = Character->GetSkillReleaseAnchorTransform().GetLocation();
	FVector Direction = (InAimLocation - ReleaseLocation).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = InAimDirection.GetSafeNormal();
	if (Direction.IsNearlyZero()) return;
	CurrentCastContext.TargetActor = InTargetActor;
	CurrentCastContext.AimLocation = InAimLocation;
	CurrentCastContext.bHasAimLocation = true;
	CurrentCastContext.AimDirection = Direction;
	CurrentCastContext.bHasAimDirection = true;
	CurrentCastContext.bOverrideSpawnTransform = false;
	CurrentCastContext.SpawnTransform = FTransform(Direction.Rotation(), ReleaseLocation);
	Skill->PrepareSkillForCast(CurrentCastContext);
	if (bHoldingSkillCast && CurrentCastingSkill == Skill)
		Skill->TryUpdateSustainedReleaseTransform(CurrentCastContext.SpawnTransform);
}

void ULxManagedSkillCastModule::HandleSkillHitEntriesReady(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& SkillEntryPackages, const TArray<AActor*>& HitTargets)
{
	if (auto* T = GetTransaction()) T->ProcessSkillHitEffects(SourceSkill, SkillEntryPackages, HitTargets);
}

void ULxManagedSkillCastModule::HandlePersistentSkillHitEntriesReady(ULxSkill* SourceSkill,
	ALxSkillUnitActor* SourceSkillUnit, const TArray<FLxSkillEntryPackage>& SkillEntryPackages,
	const TArray<AActor*>& HitTargets)
{
	if (auto* T = GetTransaction()) T->ProcessSkillHitEffects(SourceSkill, SkillEntryPackages, HitTargets, true, SourceSkillUnit);
}

void ULxManagedSkillCastModule::HandleSkillEffectsRemoved(ULxSkill* SourceSkill,
	ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& EffectTargets)
{
	if (auto* T = GetTransaction()) T->RemovePersistentSkillEffects(SourceSkillUnit, EffectTargets);
}

UWorld* ULxManagedSkillCastModule::GetWorld() const
{
	return OwnerComponent ? OwnerComponent->GetWorld() : nullptr;
}

AActor* ULxManagedSkillCastModule::GetOwner() const
{
	return OwnerComponent ? OwnerComponent->GetOwner() : nullptr;
}

ALxBaseCharacter* ULxManagedSkillCastModule::GetCharacterOwner() const
{
	return Cast<ALxBaseCharacter>(GetOwner());
}

ULxCharacterDataTransactionComponent* ULxManagedSkillCastModule::GetTransaction() const
{
	return OwnerComponent ? OwnerComponent->GetTransaction() : nullptr;
}
