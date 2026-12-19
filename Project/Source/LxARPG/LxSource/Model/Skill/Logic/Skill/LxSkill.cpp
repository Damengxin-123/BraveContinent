#include "LxSkill.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxEnergyBeamUnit.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxSkillFlowExecution.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitGroup.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousAttachEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousAuraEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxContinuousRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxDirectHitAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxDurationAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxGroundBounceProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxLobProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxMeleeSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxPeriodicAttachEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxPeriodicAuraEffectSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxScalingAreaSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSingleRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxStraightProjectileSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSpawnEntitySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxTriggerSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBarrierSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxMarkerSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/DataType/SkillUnit/LxSkillUnitSpec.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "TimerManager.h"

FGameplayTag ULxSkill::GetSkillIDTag() const
{
	if (FlowSourceSkillId.IsValid()) return FlowSourceSkillId;
	const ULxSkillItem* SkillItem = GetTypedOuter<ULxSkillItem>();
	return SkillItem ? SkillItem->GetSkillItemInformation().ItemIDTag : FGameplayTag();
}

namespace LxSkillCreateInternal
{
	/** 根据投射物创建参数生成通用技能单元限制参数。 */
	FLxSkillUnitSpec MakeProjectileSpec(const FLxProjectileSkillUnitCreateParams& CreateParams,
		const FLxSkillTargetFilterSpec& TargetFilterSpec = FLxSkillTargetFilterSpec(),
		const FLxSkillHitLimitSpec& HitLimitSpec = FLxSkillHitLimitSpec())
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = ELxSkillUnitType::Projectile;
		Result.MovementSpec.Speed = CreateParams.ProjectileSpec.FlightSpeed;
		Result.MovementSpec.Acceleration = CreateParams.ProjectileSpec.FlightAcceleration;
		Result.MovementSpec.MaxDistance = CreateParams.ProjectileSpec.MaxFlightDistance;
		Result.TargetFilterSpec = TargetFilterSpec;
		Result.HitLimitSpec = HitLimitSpec;
		return Result;
	}

	/** 计算同批投射物沿释放平面的居中生成变换。 */
	FTransform MakeProjectileTransform(const FTransform& BaseTransform, int32 Index, int32 Count, float Spacing)
	{
		FTransform Result = BaseTransform;
		const float CenteredIndex = static_cast<float>(Index) - (static_cast<float>(Count) - 1.0f) * 0.5f;
		Result.AddToTranslation(BaseTransform.GetRotation().GetRightVector() * CenteredIndex * Spacing);
		return Result;
	}

	/** 生成指定类型的范围效果限制参数。 */
	FLxSkillUnitSpec MakeAreaSpec(ELxSkillUnitType SkillUnitType, const FLxSkillAreaEffectSpec& AreaSpec)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = SkillUnitType;
		Result.LifeSpec.Duration = AreaSpec.Duration;
		return Result;
	}

	/** 生成持续型范围效果限制参数，使范围内目标按照触发间隔持续被命中。 */
	FLxSkillUnitSpec MakeDurationAreaSpec(const FLxDurationAreaEffectCreateParams& CreateParams)
	{
		FLxSkillUnitSpec Result = MakeAreaSpec(
			ELxSkillUnitType::DurationAreaEffect, CreateParams.AreaEffectSpec);
		Result.TriggerSpec.TickInterval = FMath::Max(CreateParams.DurationAreaEffectSpec.DetectionPeriod, 0.1f);
		Result.HitLimitSpec.MaxHitCountPerTarget = 0;
		Result.HitLimitSpec.bCanHitSameTargetAgain = true;
		Result.HitLimitSpec.bIgnoreAlreadyHitTargets = false;
		return Result;
	}

	/** 生成指定类型的射线限制参数。 */
	FLxSkillUnitSpec MakeRaySpec(ELxSkillUnitType SkillUnitType)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = SkillUnitType;
		return Result;
	}

	/** 生成持续依附效果限制参数。 */
	FLxSkillUnitSpec MakeContinuousAttachSpec(const FLxContinuousAttachEffectCreateParams& CreateParams)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = ELxSkillUnitType::ContinuousAttachEffect;
		Result.LifeSpec.Duration = CreateParams.AttachEffectSpec.Duration;
		Result.HitLimitSpec.MaxHitCountPerTarget = 1;
		return Result;
	}

	/** 生成周期依附效果限制参数。 */
	FLxSkillUnitSpec MakePeriodicAttachSpec(const FLxPeriodicAttachEffectCreateParams& CreateParams)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = ELxSkillUnitType::PeriodicAttachEffect;
		Result.LifeSpec.Duration = CreateParams.AttachEffectSpec.Duration;
		Result.TriggerSpec.TickInterval = FMath::Max(CreateParams.PeriodicSpec.TriggerInterval, 0.1f);
		Result.TriggerSpec.bTriggerImmediately = CreateParams.PeriodicSpec.bTriggerImmediately;
		Result.HitLimitSpec.MaxHitCountPerTarget = 0;
		Result.HitLimitSpec.bCanHitSameTargetAgain = true;
		Result.HitLimitSpec.bIgnoreAlreadyHitTargets = false;
		return Result;
	}

	/** 生成持续光环效果限制参数。 */
	FLxSkillUnitSpec MakeContinuousAuraSpec(const FLxContinuousAuraEffectCreateParams& CreateParams)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = ELxSkillUnitType::ContinuousAuraEffect;
		Result.LifeSpec.Duration = CreateParams.AuraEffectSpec.Duration > 0.0f
			? CreateParams.AuraEffectSpec.Duration : 0.0f;
		Result.HitLimitSpec.MaxHitCountPerTarget = 1;
		return Result;
	}

	/** 生成周期光环效果限制参数。 */
	FLxSkillUnitSpec MakePeriodicAuraSpec(const FLxPeriodicAuraEffectCreateParams& CreateParams)
	{
		FLxSkillUnitSpec Result;
		Result.SkillUnitType = ELxSkillUnitType::PeriodicAuraEffect;
		Result.LifeSpec.Duration = CreateParams.AuraEffectSpec.Duration > 0.0f
			? CreateParams.AuraEffectSpec.Duration : 0.0f;
		Result.TriggerSpec.TickInterval = FMath::Max(CreateParams.PeriodicSpec.TriggerInterval, 0.1f);
		Result.TriggerSpec.bTriggerImmediately = CreateParams.PeriodicSpec.bTriggerImmediately;
		Result.HitLimitSpec.MaxHitCountPerTarget = 0;
		Result.HitLimitSpec.bCanHitSameTargetAgain = true;
		Result.HitLimitSpec.bIgnoreAlreadyHitTargets = false;
		return Result;
	}

	/** 延迟生成并初始化具体技能单元，蓝图构造完成后恢复最终生成变换。 */
	template <typename TSkillUnit>
	TSkillUnit* SpawnSkillUnit(ULxSkill* OwningSkill, TSubclassOf<TSkillUnit> SkillUnitClass,
		const FTransform& SpawnTransform, const FLxSkillUnitSpec& SkillUnitSpec)
	{
		UWorld* World = OwningSkill ? OwningSkill->GetWorld() : nullptr;
		if (!World)
		{
			return nullptr;
		}
		UClass* ActualClass = SkillUnitClass ? SkillUnitClass.Get() : TSkillUnit::StaticClass();
		AActor* SkillOwner = OwningSkill->GetSkillCasterActor();
		APawn* SkillInstigator = Cast<APawn>(SkillOwner);
		FLxSkillUnitSpec EffectiveSpec = SkillUnitSpec;
		EffectiveSpec.ReleasePower = OwningSkill->GetReleasePower();
		EffectiveSpec.FeedbackFlow = Cast<ALxSkillFlowExecution>(OwningSkill->GetOuter());
		// 按面积反推线性尺寸，让半充能仍清晰可见，同时缩小表现和命中体。
		FTransform EffectTransform = SpawnTransform;
		EffectTransform.MultiplyScale3D(FVector(FMath::Sqrt(EffectiveSpec.ReleasePower)));
		TSkillUnit* Result = World->SpawnActorDeferred<TSkillUnit>(ActualClass, EffectTransform, SkillOwner, SkillInstigator,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Result)
		{
			return nullptr;
		}
		// 延迟生成后的类型专有参数尚未写入，必须由单元组在初始化完成后统一激活。
		Result->SetAutoActivateSkillUnit(false);
		Result->SetSourceSkillId(OwningSkill->GetSkillIDTag());
		Result->InitializeSkillUnit(EffectiveSpec);
		Result->FinishSpawning(EffectTransform);
		Result->SetActorTransform(EffectTransform, false, nullptr, ETeleportType::TeleportPhysics);
		return Result;
	}

	/** 将具体技能单元数组转换为技能对象管理的统一中间层。 */
	template <typename TSkillUnit>
	ULxSkillUnitGroup* MakeGroup(ULxSkill* OwningSkill, const TArray<TSkillUnit*>& SkillUnits,
		bool bActivateAfterCreate)
	{
		TArray<ALxSkillUnitActor*> BaseUnits;
		for (TSkillUnit* SkillUnit : SkillUnits)
		{
			if (IsValid(SkillUnit))
			{
				BaseUnits.Add(SkillUnit);
			}
		}
		ULxSkillUnitGroup* Result = OwningSkill ? OwningSkill->CreateSkillUnitGroup(BaseUnits) : nullptr;
		if (!Result)
		{
			for (ALxSkillUnitActor* SkillUnit : BaseUnits)
			{
				SkillUnit->Destroy();
			}
			return nullptr;
		}
		if (bActivateAfterCreate)
		{
			// 所有创建函数必须先返回单元组，确保蓝图有机会绑定命中、完成等事件后再开始运行。
			if (UWorld* World = OwningSkill->GetWorld())
			{
				World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Result, [Result]()
				{
					if (IsValid(Result))
					{
						Result->ActivateSkillUnits();
					}
				}));
			}
		}
		return Result;
	}

	/** 将单个具体技能单元转换为技能对象管理的统一中间层。 */
	template <typename TSkillUnit>
	ULxSkillUnitGroup* MakeGroup(ULxSkill* OwningSkill, TSkillUnit* SkillUnit, bool bActivateAfterCreate)
	{
		TArray<TSkillUnit*> SkillUnits;
		if (IsValid(SkillUnit))
		{
			SkillUnits.Add(SkillUnit);
		}
		return MakeGroup(OwningSkill, SkillUnits, bActivateAfterCreate);
	}
}


bool ULxSkill::DispatchFlowEvent(ELxSkillFlowEvent Event, float Power)
{
	if (!FlowAsset) return false;
	UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("技能流程无法运行：技能 %s 缺少有效世界。"), *GetNameSafe(this));
		return false;
	}
	// 客户端仅维护本地释放状态，流程实体统一由权威端创建。
	if (World->GetNetMode() == NM_Client) return true;
	const bool bStarts = Event == ELxSkillFlowEvent::Direct || Event == ELxSkillFlowEvent::ChargeStart
		|| Event == ELxSkillFlowEvent::SustainStart;
	// 充能与正式释放共用本次流程；已发射的自主流程早已移交世界，下一发不能取消它们。
	if (Event == ELxSkillFlowEvent::ChargeStart)
	{
		if (ActiveFlow.IsValid()) ActiveFlow->SendEvent(ELxSkillFlowEvent::Cancel);
		ActiveFlow.Reset();
	}
	if (!ActiveFlow.IsValid() && (bStarts || Event == ELxSkillFlowEvent::ChargeEnd))
	{
		ALxSkillFlowExecution* Flow = World->SpawnActor<ALxSkillFlowExecution>();
		if (!Flow)
		{
			UE_LOG(LogTemp, Error, TEXT("技能流程无法运行：技能 %s 创建流程实例失败。"), *GetNameSafe(this));
			return false;
		}
		if (!Flow->Initialize(this)) { Flow->Destroy(); return false; }
		// 自制技能在正式释放时支付全段费用，后续命中链沿用本次已支付的流程。
		const auto* Item = Cast<ULxSkillItem>(GetOuter());
		if (Event == ELxSkillFlowEvent::Direct && Item && Item->GetRuneSkillId().IsValid())
		{
			auto* Transaction = ResolveCastTransaction();
			const float ManaCost = GetManaCostForRelease();
			if (!Transaction || !FMath::IsFinite(ManaCost) || ManaCost < 0.00f ||
				(ManaCost > 0.00f && !Transaction->TrySpendSkillMana(ManaCost)))
			{
				Flow->Destroy();
				return false;
			}
		}
		ActiveFlow = Flow;
	}
	if (ActiveFlow.IsValid())
	{
		// 蓄力结束时更新发射锚点，而不是沿用按下按键那一刻的位置。
		if (Event == ELxSkillFlowEvent::ChargeEnd || Event == ELxSkillFlowEvent::Direct
			|| Event == ELxSkillFlowEvent::SustainStart)
		{
			ActiveFlow->CaptureReleaseTarget(CurrentCastContext);
			ActiveFlow->UpdateAim(GetSkillSpawnTransform());
		}
		ActiveFlow->SendEvent(Event, Power);
	}
	if (Event == ELxSkillFlowEvent::Direct || Event == ELxSkillFlowEvent::ChargeEnd
		|| Event == ELxSkillFlowEvent::ReleaseEnd || Event == ELxSkillFlowEvent::Cancel) ActiveFlow.Reset();
	return true;
}

void ULxSkill::PrepareSkillForCast(const FLxSkillCastContext& InCastContext)
{
	if (FlowAsset)
	{
		SkillReleaseType = FlowAsset->ReleaseType;
		AnimationMotionType = FlowAsset->AnimationMotionType;
	}
	CurrentCastContext = InCastContext;
	if (!CurrentCastContext.WorldContextObject && CurrentCastContext.CasterActor)
	{
		CurrentCastContext.WorldContextObject = CurrentCastContext.CasterActor;
	}

	// 真正释放前使用实时技能锚点重新计算第三人称瞄准方向，避免上下文创建后角色移动导致方向仍指向旧位置。
	if (!CurrentCastContext.bOverrideSpawnTransform && CurrentCastContext.bHasAimLocation)
	{
		FVector ReleaseLocation = CurrentCastContext.SpawnTransform.GetLocation();
		if (const ALxBaseCharacter* CasterCharacter = Cast<ALxBaseCharacter>(CurrentCastContext.CasterActor))
		{
			ReleaseLocation = CasterCharacter->GetSkillReleaseAnchorTransform().GetLocation();
		}
		else if (IsValid(CurrentCastContext.CasterActor))
		{
			ReleaseLocation = CurrentCastContext.CasterActor->GetActorLocation();
		}

		const FVector RecalculatedDirection = (CurrentCastContext.AimLocation - ReleaseLocation).GetSafeNormal();
		if (!RecalculatedDirection.IsNearlyZero())
		{
			CurrentCastContext.AimDirection = RecalculatedDirection;
			CurrentCastContext.bHasAimDirection = true;
			CurrentCastContext.SpawnTransform = FTransform(RecalculatedDirection.Rotation(), ReleaseLocation);
		}
	}

	if (!bSkillInitialized)
	{
		InitializeSkill_Implementation(CurrentCastContext);
		bSkillInitialized = true;
	}
}

void ULxSkill::InitializeSkill_Implementation(const FLxSkillCastContext& InCastContext)
{
	CurrentCastContext = InCastContext;
	if (!CurrentCastContext.WorldContextObject && CurrentCastContext.CasterActor)
	{
		CurrentCastContext.WorldContextObject = CurrentCastContext.CasterActor;
	}
}

bool ULxSkill::TryStartSkillCharge()
{
	auto* Module = ResolveCastTransaction();
	return Module && Module->HandleSkillReleaseInput(this, ELxSkillReleaseInputState::Start,
		CurrentCastContext);
}

ULxCharacterDataTransactionComponent* ULxSkill::ResolveCastTransaction() const
{
	if (auto* Data = Cast<ULxCharacterDataTransactionComponent>(CurrentCastContext.WorldContextObject)) return Data;
	const auto* Character = CurrentCastContext.CasterActor ? CurrentCastContext.CasterActor.Get() : GetTypedOuter<AActor>();
	return Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

bool ULxSkill::BeginSkillCharge()
{
	if (!FlowAsset || GetSkillReleaseType() == ELxSkillReleaseType::None || bCharging || bSkillReleaseTiming || bSustainedReleasing)
	{
		return false;
	}

	if (!DispatchFlowEvent(ELxSkillFlowEvent::ChargeStart)) return false;
	bCharging = true;
	UpdateManaChargeProgress(0.00f);
	return true;
}

bool ULxSkill::TryEndSkillCharge()
{
	auto* Module = ResolveCastTransaction();
	return Module && Module->HandleSkillReleaseInput(this, ELxSkillReleaseInputState::End, CurrentCastContext);
}

bool ULxSkill::TryReleaseSkillDirectly()
{
	auto* Module = ResolveCastTransaction();
	return Module && Module->HandleSkillReleaseInput(this, GetDirectReleaseInputState(), CurrentCastContext);
}

bool ULxSkill::TryCancelSkillRelease()
{
	CancelSkillReleaseTiming();
	bCharging = false;
	if (IsValid(PersistentSkillUnitGroup) && PersistentSkillUnitGroup->HasActiveSkillUnits())
	{
		PersistentSkillUnitGroup->CancelSkillUnits();
	}
	return DispatchFlowEvent(ELxSkillFlowEvent::Cancel);
}

bool ULxSkill::TryStartSustainedRelease()
{
	auto* Module = ResolveCastTransaction();
	return Module && Module->HandleSkillReleaseInput(this, ELxSkillReleaseInputState::Start, CurrentCastContext);
}

bool ULxSkill::TryStopSustainedRelease()
{
	if (!bSustainedReleasing)
	{
		return false;
	}

	bSustainedReleasing = false;
	CompleteSkillReleaseTiming();
	return DispatchFlowEvent(ELxSkillFlowEvent::ReleaseEnd);
}

bool ULxSkill::TryCancelSustainedRelease()
{
	CancelSkillReleaseTiming();
	if (!bSustainedReleasing)
	{
		return false;
	}

	bSustainedReleasing = false;
	return DispatchFlowEvent(ELxSkillFlowEvent::Cancel);
}

bool ULxSkill::TryUpdateSustainedReleaseTransform(const FTransform& InTransform)
{
	if (!bSustainedReleasing && !bCharging)
	{
		return false;
	}

	if (FlowAsset)
	{
		if (ActiveFlow.IsValid()) ActiveFlow->UpdateAim(InTransform);
	}
	return true;
}

bool ULxSkill::ReceiveMeleeWeaponHit_Implementation(
	ULxSkillUnitGroup* InMeleeSkillUnitGroup,
	const FLxMeleeHitContext& InHitContext)
{
	if (!InMeleeSkillUnitGroup || PersistentSkillUnitGroup != InMeleeSkillUnitGroup)
	{
		return false;
	}

	return InMeleeSkillUnitGroup->ReceiveMeleeWeaponHit(InHitContext);
}
void ULxSkill::ReceiveSkillEffectForTarget_Implementation(const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, AActor* HitTarget)
{
	if (!IsValid(HitTarget))
	{
		return;
	}

	TArray<AActor*> HitTargets;
	HitTargets.Add(HitTarget);
	OnSkillHitEntriesReady.Broadcast(this, InSkillEntryPackages, HitTargets);
}

void ULxSkill::ReceiveSkillEffectForTargets_Implementation(const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets)
{
	TArray<AActor*> ValidTargets;
	for (AActor* HitTarget : HitTargets)
	{
		if (IsValid(HitTarget))
		{
			ValidTargets.AddUnique(HitTarget);
		}
	}

	if (!ValidTargets.IsEmpty())
	{
		OnSkillHitEntriesReady.Broadcast(this, InSkillEntryPackages, ValidTargets);
	}
}

bool ULxSkill::ApplySkillEntryPackageByIndex(
	const FLxSkillUnitResult& InSkillUnitHitResult,
	const int32 EntryPackageIndex)
{
	AActor* CasterActor = GetSkillCasterActor();
	if (!IsValid(CasterActor) || !CasterActor->HasAuthority()
		|| !InSkillUnitHitResult.bSuccess || !SkillEntryPackages.IsValidIndex(EntryPackageIndex))
	{
		return false;
	}

	const FLxSkillEntryPackage& SelectedEntryPackage = SkillEntryPackages[EntryPackageIndex];
	if (SelectedEntryPackage.IsEmpty())
	{
		return false;
	}

	TArray<AActor*> ValidTargets;
	for (AActor* HitTarget : InSkillUnitHitResult.HitTargets)
	{
		if (IsValid(HitTarget))
		{
			ValidTargets.AddUnique(HitTarget);
		}
	}
	if (ValidTargets.IsEmpty())
	{
		return false;
	}

	TArray<FLxSkillEntryPackage> SelectedEntryPackages;
	SelectedEntryPackages.Add(SelectedEntryPackage);
	TGuardValue<const FLxSkillUnitResult*> HitScope(DispatchHit, &InSkillUnitHitResult);
	ALxSkillUnitActor* SourceSkillUnit = Cast<ALxSkillUnitActor>(InSkillUnitHitResult.SourceUnit);
	const bool bPersistentEffect = Cast<ALxContinuousAttachEffectSkillUnitActor>(SourceSkillUnit)
		|| Cast<ALxContinuousAuraEffectSkillUnitActor>(SourceSkillUnit);
	if (bPersistentEffect)
	{
		OnPersistentSkillHitEntriesReady.Broadcast(this, SourceSkillUnit, SelectedEntryPackages, ValidTargets);
	}
	else
	{
		ReceiveSkillEffectForTargets(SelectedEntryPackages, ValidTargets);
	}

	return true;
}

float ULxSkill::GetManaCostForRelease() const
{
	return FlowAsset ? FlowAsset->GetManaCostForRelease() : 0.00f;
}

float ULxSkill::GetSustainedManaPerSecond() const
{
	return FlowAsset ? FlowAsset->GetSustainedManaPerSecond() : 0.00f;
}

void ULxSkill::UpdateManaChargeProgress(float Progress)
{
	ManaChargeProgress = FMath::IsFinite(Progress) ? FMath::Clamp(Progress, 0.00f, 1.00f) : 0.00f;
	if (ActiveFlow.IsValid())
	{
		ActiveFlow->UpdateAim(GetSkillSpawnTransform());
		ActiveFlow->UpdateManaChargeProgress(ManaChargeProgress);
	}
	ReceiveManaChargeProgress(ManaChargeProgress);
}

void ULxSkill::ReceiveManaChargeProgress_Implementation(float Progress)
{
	// 默认表现由流程中的技能美术组件执行，蓝图可通过事件追加音效或其他反馈。
}

float ULxSkill::GetEffectiveReleaseCooldown() const
{
	return 0.0f;
}
bool ULxSkill::IsReleaseCooldownReady() const
{
	return !bSkillReleaseTiming && !bCharging && !bSustainedReleasing;
}

bool ULxSkill::TryBeginSkillRelease()
{
	if (!FlowAsset || bSkillReleaseTiming)
	{
		return false;
	}

	bSkillReleaseTiming = true;
	return true;
}

void ULxSkill::MarkSkillReleased()
{
	// 保留旧蓝图调用兼容性；技能释放不再记录冷却时间。
}

bool ULxSkill::TryBeginDirectSkillReleaseTiming()
{
	if (GetSkillReleaseType() != ELxSkillReleaseType::DirectRelease || !TryBeginSkillRelease()) return false;
	bCharging = false;
	return true;
}

bool ULxSkill::TryBeginChargeSkillReleaseTiming()
{
	if (!bCharging || !TryBeginSkillRelease())
	{
		return false;
	}

	bCharging = false;
	return true;
}

bool ULxSkill::TryBeginSustainedSkillReleaseTiming()
{
	if (!IsSustainedReleaseSkill() || bSustainedReleasing || !TryBeginSkillRelease())
	{
		return false;
	}

	bCharging = false;
	bSustainedReleasing = true;
	return true;
}

bool ULxSkill::ExecuteDirectSkillRelease(float Power)
{
	return bSkillReleaseTiming && DispatchFlowEvent(ELxSkillFlowEvent::Direct, Power);
}

bool ULxSkill::ExecuteChargeSkillRelease(float Power)
{
	return bSkillReleaseTiming && DispatchFlowEvent(ELxSkillFlowEvent::ChargeEnd, Power);
}

bool ULxSkill::ExecuteSustainedSkillRelease()
{
	return bSkillReleaseTiming && DispatchFlowEvent(ELxSkillFlowEvent::SustainStart);
}

void ULxSkill::CompleteSkillReleaseTiming()
{
	if (!bSkillReleaseTiming)
	{
		return;
	}

	bSkillReleaseTiming = false;
}

void ULxSkill::CancelSkillReleaseTiming()
{
	bSkillReleaseTiming = false;
}

FTransform ULxSkill::GetSkillSpawnTransform() const
{
	if (!CurrentCastContext.bOverrideSpawnTransform)
	{
		// 玩家首技能单元在真正创建的瞬间重新检测准星，彻底避免复用上一次释放缓存的位置与方向。
		if (const ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(CurrentCastContext.CasterActor))
		{
			if (const ULxCharacterDataTransactionComponent* AimComponent = PlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				FLxPlayerAimResult LiveAimResult;
				if (AimComponent->CalculateAimResult(LiveAimResult))
				{
					return FTransform(LiveAimResult.SkillDirection.Rotation(), LiveAimResult.ReleaseLocation);
				}
			}
		}

		FTransform SpawnTransform = CurrentCastContext.SpawnTransform;
		if (const ALxBaseCharacter* CasterCharacter = Cast<ALxBaseCharacter>(CurrentCastContext.CasterActor))
		{
			SpawnTransform = CasterCharacter->GetSkillReleaseAnchorTransform();
		}
		else if (IsValid(CurrentCastContext.CasterActor))
		{
			SpawnTransform = CurrentCastContext.CasterActor->GetActorTransform();
		}

		// 非玩家释放者同样优先用实时锚点到当前瞄准位置重算方向。
		FVector SkillDirection = CurrentCastContext.AimDirection;
		if (CurrentCastContext.bHasAimLocation)
		{
			SkillDirection = (CurrentCastContext.AimLocation - SpawnTransform.GetLocation()).GetSafeNormal();
		}
		if ((CurrentCastContext.bHasAimLocation || CurrentCastContext.bHasAimDirection)
			&& !SkillDirection.IsNearlyZero())
		{
			SpawnTransform.SetRotation(SkillDirection.GetSafeNormal().Rotation().Quaternion());
		}
		return SpawnTransform;
	}
	return CurrentCastContext.SpawnTransform;
}

TArray<FTransform> ULxSkill::BuildSpawnTransforms(const FLxSkillUnitResult& InSourceResult,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType,
	ELxSkillResultDirectionType MovementDirectionType) const
{
	TArray<FTransform> Result;
	int32 ResultItemCount = 0;
	switch (SpawnLocationType)
	{
	case ELxSkillUnitResultSpawnLocationType::TargetLocation:
		ResultItemCount = FMath::Max(InSourceResult.HitTargets.Num(), InSourceResult.HitTargetLocations.Num());
		break;
	case ELxSkillUnitResultSpawnLocationType::HitLocation:
	case ELxSkillUnitResultSpawnLocationType::PreviousSkillUnitLocation:
		ResultItemCount = InSourceResult.HitLocations.Num();
		break;
	case ELxSkillUnitResultSpawnLocationType::InvalidLocation:
		ResultItemCount = InSourceResult.InvalidLocations.Num();
		break;
	default:
		ResultItemCount = FMath::Max3(InSourceResult.HitTargets.Num(),
			InSourceResult.HitTargetLocations.Num(), InSourceResult.HitLocations.Num());
		ResultItemCount = FMath::Max(ResultItemCount, InSourceResult.InvalidLocations.Num());
		break;
	}
	const FTransform CasterTransform = GetSkillSpawnTransform();
	if (SpawnLocationType == ELxSkillUnitResultSpawnLocationType::AimLocation)
	{
		FTransform PointTransform = CasterTransform;
		if (CurrentCastContext.bHasAimLocation)
		{
			// 瞄准落点最多距释放点 24.00 米，限制空中和远处的范围爆发。
			constexpr double AimRangeMeters = 24.00;
			const FVector Offset = CurrentCastContext.AimLocation - CasterTransform.GetLocation();
			PointTransform.AddToTranslation(Offset.GetClampedToMaxSize(AimRangeMeters * 100.00));
		}
		return {PointTransform};
	}
	const int32 ItemCount = FMath::Max(ResultItemCount, 1);

	Result.Reserve(ItemCount);
	for (int32 ItemIndex = 0; ItemIndex < ItemCount; ++ItemIndex)
	{
		FTransform ItemTransform = CasterTransform;
		if (InSourceResult.bInheritHitRotation)
		{
			ItemTransform.SetRotation(InSourceResult.EndRotation.Quaternion());
		}
		const bool bHasValidTarget = InSourceResult.HitTargets.IsValidIndex(ItemIndex)
			&& IsValid(InSourceResult.HitTargets[ItemIndex]);
		const bool bHasTargetLocation = InSourceResult.HitTargetLocations.IsValidIndex(ItemIndex)
			|| bHasValidTarget;
		const FVector TargetLocation = InSourceResult.HitTargetLocations.IsValidIndex(ItemIndex)
			? InSourceResult.HitTargetLocations[ItemIndex]
			: (bHasValidTarget ? InSourceResult.HitTargets[ItemIndex]->GetActorLocation() : CasterTransform.GetLocation());

		switch (SpawnLocationType)
		{
		case ELxSkillUnitResultSpawnLocationType::TargetLocation:
			ItemTransform.SetLocation(TargetLocation);
			break;
		case ELxSkillUnitResultSpawnLocationType::HitLocation:
		case ELxSkillUnitResultSpawnLocationType::PreviousSkillUnitLocation:
			if (InSourceResult.HitLocations.IsValidIndex(ItemIndex))
			{
				ItemTransform.SetLocation(InSourceResult.HitLocations[ItemIndex]);
			}
			else if (const AActor* PreviousSkillUnitActor = Cast<AActor>(InSourceResult.SourceUnit))
			{
				ItemTransform.SetLocation(PreviousSkillUnitActor->GetActorLocation());
			}
			else
			{
				ItemTransform.SetLocation(TargetLocation);
			}
			break;
		case ELxSkillUnitResultSpawnLocationType::InvalidLocation:
			ItemTransform.SetLocation(InSourceResult.InvalidLocations.IsValidIndex(ItemIndex)
				? InSourceResult.InvalidLocations[ItemIndex] : CasterTransform.GetLocation());
			break;
		default:
			break;
		}

		const FVector ConfiguredSpawnLocation = ItemTransform.GetLocation();
		// 反向模式的实际起点是目标位置，配置的创建位置在此模式下作为运动终点。
		if (MovementDirectionType == ELxSkillResultDirectionType::TargetToSource
			&& bHasTargetLocation)
		{
			ItemTransform.SetLocation(TargetLocation);
		}
		const FVector MovementDirection = ResolveMovementDirection(
			InSourceResult, ItemIndex, ConfiguredSpawnLocation, MovementDirectionType);
		if (!MovementDirection.IsNearlyZero())
		{
			ItemTransform.SetRotation(MovementDirection.Rotation().Quaternion());
		}
		Result.Add(ItemTransform);
	}
	return Result;
}

FVector ULxSkill::ResolveMovementDirection(const FLxSkillUnitResult& InSourceResult, int32 TargetIndex,
	const FVector& SpawnLocation, ELxSkillResultDirectionType MovementDirectionType) const
{
	if (MovementDirectionType == ELxSkillResultDirectionType::KeepSourceRotation)
	{
		return FVector::ZeroVector;
	}

	const bool bHasValidTarget = InSourceResult.HitTargets.IsValidIndex(TargetIndex)
		&& IsValid(InSourceResult.HitTargets[TargetIndex]);
	const FVector TargetLocation = InSourceResult.HitTargetLocations.IsValidIndex(TargetIndex)
		? InSourceResult.HitTargetLocations[TargetIndex]
		: (bHasValidTarget ? InSourceResult.HitTargets[TargetIndex]->GetActorLocation() : SpawnLocation);
	const FVector SpawnToTargetDirection = (TargetLocation - SpawnLocation).GetSafeNormal();

	return MovementDirectionType == ELxSkillResultDirectionType::TargetToSource
		? -SpawnToTargetDirection : SpawnToTargetDirection;
}

ULxSkillUnitGroup* ULxSkill::CreateStraightProjectileUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxStraightProjectileSkillUnitActor> SkillUnitClass,
	const FLxProjectileSkillUnitCreateParams& CreateParams, const FLxSkillTargetFilterSpec& TargetFilterSpec,
	const FLxSkillHitLimitSpec& HitLimitSpec, ELxSkillUnitResultSpawnLocationType SpawnLocationType,
	bool bActivateAfterCreate)
{
	TArray<ALxStraightProjectileSkillUnitActor*> SkillUnits;
	const int32 LaunchCount = FMath::Max(CreateParams.ProjectileSpec.LaunchCount, 1);
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeProjectileSpec(
		CreateParams, TargetFilterSpec, HitLimitSpec);
	for (const FTransform& BaseTransform : BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, CreateParams.ResultDirectionType))
	{
		for (int32 LaunchIndex = 0; LaunchIndex < LaunchCount; ++LaunchIndex)
		{
			const FTransform SpawnTransform = LxSkillCreateInternal::MakeProjectileTransform(BaseTransform,
				LaunchIndex, LaunchCount, CreateParams.ProjectileSpec.GetLaunchSpacingInUnrealUnits());
			ALxStraightProjectileSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
				this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
			if (SkillUnit)
			{
				SkillUnit->InitializeProjectileParameters(CreateParams.ProjectileSpec);
				SkillUnits.Add(SkillUnit);
			}
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateGroundBounceProjectileUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxGroundBounceProjectileSkillUnitActor> SkillUnitClass,
	const FLxGroundBounceProjectileSkillUnitCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	TArray<ALxGroundBounceProjectileSkillUnitActor*> SkillUnits;
	const int32 LaunchCount = FMath::Max(CreateParams.ProjectileSpec.LaunchCount, 1);
	FLxProjectileSkillUnitCreateParams ProjectileParams;
	ProjectileParams.ProjectileSpec = CreateParams.ProjectileSpec;
	FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeProjectileSpec(ProjectileParams);
	SkillUnitSpec.MovementSpec.GravityScale = FMath::Max(CreateParams.GroundBounceSpec.GravityScale, 0.0f);
	for (const FTransform& BaseTransform : BuildSpawnTransforms(InSourceResult,
		SpawnLocationType, CreateParams.ResultDirectionType))
	{
		for (int32 LaunchIndex = 0; LaunchIndex < LaunchCount; ++LaunchIndex)
		{
			const FTransform SpawnTransform = LxSkillCreateInternal::MakeProjectileTransform(BaseTransform,
				LaunchIndex, LaunchCount, CreateParams.ProjectileSpec.GetLaunchSpacingInUnrealUnits());
			ALxGroundBounceProjectileSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
				this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
			if (SkillUnit)
			{
				SkillUnit->InitializeProjectileParameters(CreateParams.ProjectileSpec);
				SkillUnit->InitializeGroundBounceParameters(CreateParams.GroundBounceSpec);
				SkillUnits.Add(SkillUnit);
			}
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateLobProjectileUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxLobProjectileSkillUnitActor> SkillUnitClass,
	const FLxLobProjectileSkillUnitCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	TArray<ALxLobProjectileSkillUnitActor*> SkillUnits;
	const int32 LaunchCount = FMath::Max(CreateParams.ProjectileSpec.LaunchCount, 1);
	FLxProjectileSkillUnitCreateParams ProjectileParams;
	ProjectileParams.ProjectileSpec = CreateParams.ProjectileSpec;
	FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeProjectileSpec(ProjectileParams);
	SkillUnitSpec.MovementSpec.GravityScale = FMath::Max(CreateParams.LobSpec.GravityScale, 0.0f);
	for (const FTransform& BaseTransform : BuildSpawnTransforms(InSourceResult,
		SpawnLocationType, CreateParams.ResultDirectionType))
	{
		for (int32 LaunchIndex = 0; LaunchIndex < LaunchCount; ++LaunchIndex)
		{
			const FTransform SpawnTransform = LxSkillCreateInternal::MakeProjectileTransform(BaseTransform,
				LaunchIndex, LaunchCount, CreateParams.ProjectileSpec.GetLaunchSpacingInUnrealUnits());
			ALxLobProjectileSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
				this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
			if (SkillUnit)
			{
				SkillUnit->InitializeProjectileParameters(CreateParams.ProjectileSpec);
				SkillUnit->InitializeLobParameters(CreateParams.LobSpec);
				SkillUnits.Add(SkillUnit);
			}
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateDirectHitAreaEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxDirectHitAreaSkillUnitActor> SkillUnitClass,
	const FLxDirectHitAreaEffectCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	TArray<ALxDirectHitAreaSkillUnitActor*> SkillUnits;
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeAreaSpec(
		ELxSkillUnitType::DirectHitAreaEffect, CreateParams.AreaEffectSpec);
	for (const FTransform& Transform : BuildSpawnTransforms(InSourceResult,
		SpawnLocationType, CreateParams.ResultDirectionType))
	{
		ALxDirectHitAreaSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, Transform, SkillUnitSpec);
		if (SkillUnit)
		{
			SkillUnit->InitializeAreaEffect(CreateParams.AreaEffectSpec);
			SkillUnits.Add(SkillUnit);
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateDurationAreaEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxDurationAreaSkillUnitActor> SkillUnitClass,
	const FLxDurationAreaEffectCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	TArray<ALxDurationAreaSkillUnitActor*> SkillUnits;
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeDurationAreaSpec(CreateParams);
	for (const FTransform& Transform : BuildSpawnTransforms(InSourceResult,
		SpawnLocationType, CreateParams.ResultDirectionType))
	{
		ALxDurationAreaSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, Transform, SkillUnitSpec);
		if (SkillUnit)
		{
			SkillUnit->InitializeDurationAreaEffect(CreateParams.AreaEffectSpec,
				CreateParams.DurationAreaEffectSpec);
			SkillUnits.Add(SkillUnit);
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateScalingAreaEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxScalingAreaSkillUnitActor> SkillUnitClass,
	const FLxScalingAreaEffectCreateParams& CreateParams, const FLxSkillTargetFilterSpec& TargetFilterSpec,
	const FLxSkillHitLimitSpec& HitLimitSpec, ELxSkillUnitResultSpawnLocationType SpawnLocationType,
	bool bActivateAfterCreate)
{
	TArray<ALxScalingAreaSkillUnitActor*> SkillUnits;
	FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeAreaSpec(
		ELxSkillUnitType::ScalingAreaEffect, CreateParams.AreaEffectSpec);
	SkillUnitSpec.TargetFilterSpec = TargetFilterSpec;
	SkillUnitSpec.HitLimitSpec = HitLimitSpec;
	for (const FTransform& Transform : BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, CreateParams.ResultDirectionType))
	{
		ALxScalingAreaSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, Transform, SkillUnitSpec);
		if (SkillUnit)
		{
			SkillUnit->InitializeScalingAreaEffect(CreateParams.AreaEffectSpec,
				CreateParams.ScalingAreaEffectSpec);
			SkillUnits.Add(SkillUnit);
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateMeleeEffect(TSubclassOf<ALxMeleeSkillUnitActor> SkillUnitClass,
	const FLxMeleeSkillUnitCreateParams& CreateParams, bool bPersistent)
{
	if (bPersistent && IsValid(PersistentMeleeSkillUnitGroup))
	{
		return PersistentMeleeSkillUnitGroup;
	}
	FLxSkillUnitSpec SkillUnitSpec;
	SkillUnitSpec.SkillUnitType = ELxSkillUnitType::Melee;
	ALxMeleeSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
		this, SkillUnitClass, GetSkillSpawnTransform(), SkillUnitSpec);
	if (SkillUnit)
	{
		SkillUnit->InitializeMeleeParameters(CreateParams.MeleeSpec);
	}
	ULxSkillUnitGroup* Result = LxSkillCreateInternal::MakeGroup(this, SkillUnit, false);
	if (bPersistent && Result)
	{
		Result->SetDestroyUnitsWhenFinished(false);
		PersistentMeleeSkillUnitGroup = Result;
		SetPersistentSkillUnitGroup(Result);
	}
	return Result;
}

ULxSkillUnitGroup* ULxSkill::CreateSingleRayEffectUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxSingleRaySkillUnitActor> SkillUnitClass,
	const FLxSingleRayEffectCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	TArray<ALxSingleRaySkillUnitActor*> SkillUnits;
	const int32 LaunchCount = FMath::Max(CreateParams.SingleRaySpec.LaunchCount, 1);
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeRaySpec(ELxSkillUnitType::SingleRayEffect);
	for (const FTransform& BaseTransform : BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, ELxSkillResultDirectionType::KeepSourceRotation))
	{
		for (int32 LaunchIndex = 0; LaunchIndex < LaunchCount; ++LaunchIndex)
		{
			const FTransform SpawnTransform = LxSkillCreateInternal::MakeProjectileTransform(BaseTransform,
				LaunchIndex, LaunchCount, CreateParams.SingleRaySpec.GetRaySpacingInUnrealUnits());
			ALxSingleRaySkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
				this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
			if (SkillUnit)
			{
				SkillUnit->SetOwner(GetSkillCasterActor());
				SkillUnit->SetInstigator(Cast<APawn>(GetSkillCasterActor()));
				SkillUnit->InitializeRayDetectionCollisionComponents();
				SkillUnit->InitializeRayParameters(CreateParams.RaySpec);
				SkillUnit->InitializeSingleRayParameters(CreateParams.SingleRaySpec);
				SkillUnits.Add(SkillUnit);
			}
		}
	}
	// 单次射线的逻辑会立即完成，但表现需要按照创建参数继续保留，不能由单元组在完成回调中立即销毁。
	ULxSkillUnitGroup* Result = LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
	if (Result)
	{
		Result->SetDestroyUnitsWhenFinished(false);
	}
	return Result;
}

ULxSkillUnitGroup* ULxSkill::CreateEnergyBeam(const FLxSkillUnitResult& SourceResult,
	TSubclassOf<ALxEnergyBeamUnit> UnitClass, const FLxEnergyBeamSpec& Spec, bool bActivateAfterCreate)
{
	if (!Spec.IsValid()) return nullptr;
	FTransform Spawn = GetSkillSpawnTransform();
	AActor* Target = SourceResult.HitTargets.IsEmpty() ? GetSkillTargetActor() : SourceResult.HitTargets[0].Get();
	FVector Point = Spawn.GetLocation();
	if (Spec.Anchor == ELxEnergyBeamAnchor::Target)
	{
		if (IsValid(Target)) Point = Target->GetActorLocation();
		else if (!SourceResult.HitTargetLocations.IsEmpty()) Point = SourceResult.HitTargetLocations[0];
		else if (CurrentCastContext.bHasAimLocation) Point = CurrentCastContext.AimLocation;
		else return nullptr;
		Spawn.SetLocation(Point);
	}
	FLxSkillUnitSpec UnitSpec;
	UnitSpec.SkillUnitType = ELxSkillUnitType::EnergyBeam;
	auto* Unit = LxSkillCreateInternal::SpawnSkillUnit(this, UnitClass, Spawn, UnitSpec);
	if (!Unit) return nullptr;
	Unit->Configure(Spec, Cast<ALxBaseCharacter>(Target), Point);
	return LxSkillCreateInternal::MakeGroup(this, Unit, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateContinuousRayEffectUnit(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxContinuousRaySkillUnitActor> SkillUnitClass,
	const FLxContinuousRayEffectCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bPersistent)
{
	if (bPersistent && IsValid(PersistentContinuousRaySkillUnitGroup))
	{
		return PersistentContinuousRaySkillUnitGroup;
	}
	FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeRaySpec(ELxSkillUnitType::ContinuousRayEffect);
	// 持续射线应在每个检测周期内重复产生命中事件。
	SkillUnitSpec.HitLimitSpec.MaxHitCountPerTarget = 0;
	SkillUnitSpec.HitLimitSpec.bCanHitSameTargetAgain = true;
	SkillUnitSpec.HitLimitSpec.bIgnoreAlreadyHitTargets = false;
	SkillUnitSpec.HitLimitSpec.HitIntervalPerTarget = FMath::Max(CreateParams.ContinuousRaySpec.TriggerInterval, 0.01f);
	// 持续射线同样沿用瞄准检测命中位置生成的朝向，避免使用地形 Actor 原点覆盖方向。
	const TArray<FTransform> SpawnTransforms = BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, ELxSkillResultDirectionType::KeepSourceRotation);
	const FTransform SpawnTransform = SpawnTransforms.IsEmpty() ? GetSkillSpawnTransform() : SpawnTransforms[0];
	ALxContinuousRaySkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
		this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
	if (SkillUnit)
	{
		SkillUnit->SetOwner(GetSkillCasterActor());
		SkillUnit->SetInstigator(Cast<APawn>(GetSkillCasterActor()));
		SkillUnit->InitializeRayDetectionCollisionComponents();
		SkillUnit->InitializeRayParameters(CreateParams.RaySpec);
		SkillUnit->InitializeContinuousRayParameters(CreateParams.ContinuousRaySpec);
	}
	ULxSkillUnitGroup* Result = LxSkillCreateInternal::MakeGroup(this, SkillUnit, false);
	if (bPersistent && Result)
	{
		Result->SetDestroyUnitsWhenFinished(false);
		PersistentContinuousRaySkillUnitGroup = Result;
		SetPersistentSkillUnitGroup(Result);
	}
	return Result;
}

ULxSkillUnitGroup* ULxSkill::CreateContinuousAttachEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxContinuousAttachEffectSkillUnitActor> SkillUnitClass,
	const FLxContinuousAttachEffectCreateParams& CreateParams, bool bActivateAfterCreate)
{
	TArray<ALxContinuousAttachEffectSkillUnitActor*> SkillUnits;
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeContinuousAttachSpec(CreateParams);
	TSet<AActor*> CreatedTargets;
	for (int32 TargetIndex = 0; TargetIndex < InSourceResult.HitTargets.Num(); ++TargetIndex)
	{
		AActor* HitTarget = InSourceResult.HitTargets[TargetIndex];
		if (!IsValid(HitTarget) || CreatedTargets.Contains(HitTarget))
		{
			continue;
		}
		ALxContinuousAttachEffectSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, HitTarget->GetActorTransform(), SkillUnitSpec);
		if (!SkillUnit || !SkillUnit->InitializeFromPreviousSkillUnitResult(
			InSourceResult, TargetIndex, CreateParams.AttachEffectSpec))
		{
			if (SkillUnit)
			{
				SkillUnit->Destroy();
			}
			continue;
		}
		CreatedTargets.Add(HitTarget);
		SkillUnits.Add(SkillUnit);
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateElementAbnormalAttachEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxElementAbnormalAttachSkillUnitActor> SkillUnitClass,
	const FLxElementAbnormalAttachCreateParams& CreateParams, bool bActivateAfterCreate)
{
	if (!InSourceResult.bSuccess || InSourceResult.ResultType != ELxSkillUnitResultType::Hit) return nullptr;
	TArray<ALxElementAbnormalAttachSkillUnitActor*> SkillUnits;
	FLxSkillUnitSpec Spec;
	Spec.SkillUnitType = ELxSkillUnitType::ContinuousAttachEffect;
	Spec.LifeSpec.Duration = CreateParams.AttachEffectSpec.Duration;
	Spec.HitLimitSpec.MaxHitCountPerTarget = 1;
	TSet<AActor*> CreatedTargets;
	for (int32 Index = 0; Index < InSourceResult.HitTargets.Num(); ++Index)
	{
		AActor* Target = InSourceResult.HitTargets[Index];
		if (!IsValid(Target) || CreatedTargets.Contains(Target)) continue;
		auto* Unit = LxSkillCreateInternal::SpawnSkillUnit(this, SkillUnitClass, Target->GetActorTransform(), Spec);
		if (!Unit) continue;
		if (!Unit->InitializeFromPreviousSkillUnitResult(InSourceResult, Index, CreateParams.AttachEffectSpec))
		{
			Unit->Destroy();
			continue;
		}
		Unit->InitializeElementAbnormalParameters(CreateParams.AbnormalSpec);
		CreatedTargets.Add(Target);
		SkillUnits.Add(Unit);
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreatePeriodicAttachEffects(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxPeriodicAttachEffectSkillUnitActor> SkillUnitClass,
	const FLxPeriodicAttachEffectCreateParams& CreateParams, bool bActivateAfterCreate)
{
	TArray<ALxPeriodicAttachEffectSkillUnitActor*> SkillUnits;
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakePeriodicAttachSpec(CreateParams);
	TSet<AActor*> CreatedTargets;
	for (int32 TargetIndex = 0; TargetIndex < InSourceResult.HitTargets.Num(); ++TargetIndex)
	{
		AActor* HitTarget = InSourceResult.HitTargets[TargetIndex];
		if (!IsValid(HitTarget) || CreatedTargets.Contains(HitTarget))
		{
			continue;
		}
		ALxPeriodicAttachEffectSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, HitTarget->GetActorTransform(), SkillUnitSpec);
		if (!SkillUnit || !SkillUnit->InitializeFromPreviousSkillUnitResult(
			InSourceResult, TargetIndex, CreateParams.AttachEffectSpec))
		{
			if (SkillUnit)
			{
				SkillUnit->Destroy();
			}
			continue;
		}
		SkillUnit->InitializePeriodicAttachEffectParameters(CreateParams.PeriodicSpec);
		CreatedTargets.Add(HitTarget);
		SkillUnits.Add(SkillUnit);
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateContinuousAuraEffectUnit(
	TSubclassOf<ALxContinuousAuraEffectSkillUnitActor> SkillUnitClass,
	const FLxContinuousAuraEffectCreateParams& CreateParams, float AuraRange, bool bActivateAfterCreate)
{
	ALxBaseCharacter* AuraOwner = Cast<ALxBaseCharacter>(GetSkillCasterActor());
	const bool bDurationValid = FMath::IsNearlyEqual(CreateParams.AuraEffectSpec.Duration, -1.0f)
		|| CreateParams.AuraEffectSpec.Duration > 0.0f;
	if (!IsValid(AuraOwner) || !IsValid(AuraOwner->GetAuraEffectAnchorPoint()) || !bDurationValid
		|| !FMath::IsFinite(AuraRange) || AuraRange <= 0.0f)
	{
		return nullptr;
	}
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakeContinuousAuraSpec(CreateParams);
	ALxContinuousAuraEffectSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(this, SkillUnitClass,
		AuraOwner->GetAuraEffectAnchorPoint()->GetComponentTransform(), SkillUnitSpec);
	if (!SkillUnit || !SkillUnit->InitializeAuraEffect(AuraOwner, CreateParams.AuraEffectSpec, AuraRange))
	{
		if (SkillUnit)
		{
			SkillUnit->Destroy();
		}
		return nullptr;
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnit, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreatePeriodicAuraEffectUnit(
	TSubclassOf<ALxPeriodicAuraEffectSkillUnitActor> SkillUnitClass,
	const FLxPeriodicAuraEffectCreateParams& CreateParams, float AuraRange, bool bActivateAfterCreate)
{
	ALxBaseCharacter* AuraOwner = Cast<ALxBaseCharacter>(GetSkillCasterActor());
	const bool bDurationValid = FMath::IsNearlyEqual(CreateParams.AuraEffectSpec.Duration, -1.0f)
		|| CreateParams.AuraEffectSpec.Duration > 0.0f;
	if (!IsValid(AuraOwner) || !IsValid(AuraOwner->GetAuraEffectAnchorPoint()) || !bDurationValid
		|| !FMath::IsFinite(AuraRange) || AuraRange <= 0.0f)
	{
		return nullptr;
	}
	const FLxSkillUnitSpec SkillUnitSpec = LxSkillCreateInternal::MakePeriodicAuraSpec(CreateParams);
	ALxPeriodicAuraEffectSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(this, SkillUnitClass,
		AuraOwner->GetAuraEffectAnchorPoint()->GetComponentTransform(), SkillUnitSpec);
	if (!SkillUnit || !SkillUnit->InitializeAuraEffect(AuraOwner, CreateParams.AuraEffectSpec, AuraRange))
	{
		if (SkillUnit)
		{
			SkillUnit->Destroy();
		}
		return nullptr;
	}
	SkillUnit->InitializePeriodicAuraEffectParameters(CreateParams.PeriodicSpec);
	return LxSkillCreateInternal::MakeGroup(this, SkillUnit, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateSpawnEntityUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxSpawnEntitySkillUnitActor> SkillUnitClass,
	const FLxSpawnEntitySkillUnitCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	FLxSkillUnitSpec SkillUnitSpec;
	SkillUnitSpec.SkillUnitType = SkillUnitClass && SkillUnitClass->IsChildOf(ALxBarrierSkillUnitActor::StaticClass())
		? ELxSkillUnitType::Barrier
		: (SkillUnitClass && SkillUnitClass->IsChildOf(ALxMarkerSkillUnitActor::StaticClass())
			? ELxSkillUnitType::Marker : ELxSkillUnitType::SpawnEntity);
	SkillUnitSpec.LifeSpec = CreateParams.LifeSpec;

	TArray<ALxSpawnEntitySkillUnitActor*> SkillUnits;
	for (const FTransform& SpawnTransform : BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, ELxSkillResultDirectionType::KeepSourceRotation))
	{
		ALxSpawnEntitySkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
		if (SkillUnit)
		{
			SkillUnit->InitializeSpawnEntityParameters(CreateParams.SpawnEntitySpec);
			SkillUnits.Add(SkillUnit);
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

ULxSkillUnitGroup* ULxSkill::CreateTriggerUnits(const FLxSkillUnitResult& InSourceResult,
	TSubclassOf<ALxTriggerSkillUnitActor> SkillUnitClass, const FLxTriggerSkillUnitCreateParams& CreateParams,
	ELxSkillUnitResultSpawnLocationType SpawnLocationType, bool bActivateAfterCreate)
{
	FLxSkillUnitSpec SkillUnitSpec;
	SkillUnitSpec.SkillUnitType = ELxSkillUnitType::Trigger;
	SkillUnitSpec.SpaceSpec = CreateParams.SpaceSpec;
	SkillUnitSpec.TriggerSpec = CreateParams.TriggerSpec;
	SkillUnitSpec.TargetFilterSpec = CreateParams.TargetFilterSpec;
	SkillUnitSpec.HitLimitSpec = CreateParams.HitLimitSpec;
	SkillUnitSpec.LifeSpec = CreateParams.LifeSpec;

	TArray<ALxTriggerSkillUnitActor*> SkillUnits;
	for (const FTransform& SpawnTransform : BuildSpawnTransforms(
		InSourceResult, SpawnLocationType, ELxSkillResultDirectionType::KeepSourceRotation))
	{
		ALxTriggerSkillUnitActor* SkillUnit = LxSkillCreateInternal::SpawnSkillUnit(
			this, SkillUnitClass, SpawnTransform, SkillUnitSpec);
		if (SkillUnit)
		{
			SkillUnit->InitializeTriggerUnitParameters(CreateParams.TriggerUnitSpec);
			SkillUnits.Add(SkillUnit);
		}
	}
	return LxSkillCreateInternal::MakeGroup(this, SkillUnits, bActivateAfterCreate);
}

bool ULxSkill::SetPersistentSkillUnitGroup(ULxSkillUnitGroup* InSkillUnitGroup)
{
	if (IsValid(PersistentSkillUnitGroup) && PersistentSkillUnitGroup != InSkillUnitGroup
		&& PersistentSkillUnitGroup->HasActiveSkillUnits())
	{
		return false;
	}

	PersistentSkillUnitGroup = InSkillUnitGroup;
	if (PersistentSkillUnitGroup)
	{
		PersistentSkillUnitGroup->SetDestroyUnitsWhenFinished(false);
	}
	return IsValid(PersistentSkillUnitGroup);
}

bool ULxSkill::IsPersistentSkillUnitGroupActive() const
{
	return IsValid(PersistentSkillUnitGroup) && PersistentSkillUnitGroup->HasActiveSkillUnits();
}

bool ULxSkill::TryStopPersistentSkillUnitGroup()
{
	if (!IsPersistentSkillUnitGroupActive())
	{
		return false;
	}

	PersistentSkillUnitGroup->StopSkillUnits();
	return true;
}

ULxSkillUnitGroup* ULxSkill::CreateSkillUnitGroup(const TArray<ALxSkillUnitActor*>& InSkillUnits)
{
	if (InSkillUnits.IsEmpty())
	{
		return nullptr;
	}

	ULxSkillUnitGroup* SkillUnitGroup = NewObject<ULxSkillUnitGroup>(this);
	if (!SkillUnitGroup)
	{
		return nullptr;
	}

	SkillUnitGroup->InitializeSkillUnitGroup(InSkillUnits);
	if (SkillUnitGroup->IsSkillUnitGroupEmpty())
	{
		return nullptr;
	}

	if (!SkillUnitGroup->OnSkillUnitGroupFinished.IsBoundToObject(this))
	{
		SkillUnitGroup->OnSkillUnitGroupFinished.AddUObject(this, &ULxSkill::HandleCachedSkillUnitGroupFinished);
	}
	if (!SkillUnitGroup->OnSkillUnitGroupEffectsRemoved.IsBoundToObject(this))
	{
		SkillUnitGroup->OnSkillUnitGroupEffectsRemoved.AddUObject(this, &ULxSkill::HandleSkillUnitGroupEffectsRemoved);
	}
	RuntimeSkillUnitGroups.Add(SkillUnitGroup);
	return SkillUnitGroup;
}

bool ULxSkill::ReleaseSkillUnitGroup(ULxSkillUnitGroup* InSkillUnitGroup)
{
	if (!InSkillUnitGroup)
	{
		return false;
	}

	InSkillUnitGroup->OnSkillUnitGroupFinished.RemoveAll(this);
	InSkillUnitGroup->OnSkillUnitGroupEffectsRemoved.RemoveAll(this);
	InSkillUnitGroup->ClearSkillUnits();
	const int32 RemovedCount = RuntimeSkillUnitGroups.RemoveAll([InSkillUnitGroup](const TObjectPtr<ULxSkillUnitGroup>& CachedSkillUnitGroup)
	{
		return CachedSkillUnitGroup.Get() == InSkillUnitGroup;
	});
	return RemovedCount > 0;
}

TArray<ULxSkillUnitGroup*> ULxSkill::GetCachedSkillUnitGroups() const
{
	TArray<ULxSkillUnitGroup*> CachedSkillUnitGroups;
	for (ULxSkillUnitGroup* SkillUnitGroup : RuntimeSkillUnitGroups)
	{
		if (IsValid(SkillUnitGroup))
		{
			CachedSkillUnitGroups.Add(SkillUnitGroup);
		}
	}

	return CachedSkillUnitGroups;
}

void ULxSkill::HandleCachedSkillUnitGroupFinished(ULxSkillUnitGroup* InSkillUnitGroup,
	const FLxSkillUnitResult& InSkillUnitResult)
{
	// 基类只负责释放缓存；完整结果由技能单元组完成事件提供给其他监听者继续创建技能单元。
	(void)InSkillUnitResult;
	ReleaseSkillUnitGroup(InSkillUnitGroup);
}

void ULxSkill::HandleSkillUnitGroupEffectsRemoved(ULxSkillUnitGroup* InSkillUnitGroup,
	ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& InEffectTargets)
{
	if (!IsValid(InSkillUnitGroup) || !IsValid(SourceSkillUnit))
	{
		return;
	}
	TArray<AActor*> ValidTargets;
	for (AActor* EffectTarget : InEffectTargets)
	{
		if (IsValid(EffectTarget))
		{
			ValidTargets.AddUnique(EffectTarget);
		}
	}
	if (!ValidTargets.IsEmpty())
	{
		OnSkillEffectsRemoved.Broadcast(this, SourceSkillUnit, ValidTargets);
	}
}

UWorld* ULxSkill::GetWorld() const
{
	if (CurrentCastContext.WorldContextObject)
	{
		return CurrentCastContext.WorldContextObject->GetWorld();
	}

	if (CurrentCastContext.CasterActor)
	{
		return CurrentCastContext.CasterActor->GetWorld();
	}

	return nullptr;
}
