#include "LxDataResourceRecoveryModule.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LxCharacterDataModules.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Core/Database/LxConstValue.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"

namespace
{
	/** 资源值保留两位小数时使用的倍率。 */
	constexpr double DataResourcePrecisionScale = 100.0;

	/** 消除单精度恢复速率和世界时间换算在百分位边界附近产生的微小误差。 */
	constexpr double DataResourcePrecisionTolerance = 0.000001;
}

void ULxDataResourceRecoveryModule::InitializeModule(ULxBaseAttributeDataModule* InOwnerComponent)
{
	ShutdownModule();
	OwnerComponent = InOwnerComponent;
	if (OwnerComponent != nullptr)
	{
		OwnerComponent->OnLifecycleStateChanged.AddUObject(this,
			&ULxDataResourceRecoveryModule::HandleLifecycleStateChanged);
	}
	RefreshRecoveryRates();
}

void ULxDataResourceRecoveryModule::ShutdownModule()
{
	bRecoveryRequested = false;
	SuspendRecoveryTimer();
	if (OwnerComponent != nullptr)
	{
		OwnerComponent->OnLifecycleStateChanged.RemoveAll(this);
	}
	RecoveryRates.Reset();
	bNeedsRecovery = false;
	OwnerComponent = nullptr;
}

void ULxDataResourceRecoveryModule::StartRecovery()
{
	bRecoveryRequested = true;
	if (bRecoveryRunning)
	{
		SettleRecoveryToCurrentTime();
		RefreshRecoveryRates();
		return;
	}

	RefreshRecoveryRates();
	if (CanRunRecovery())
	{
		ResumeRecoveryTimer();
	}
}

void ULxDataResourceRecoveryModule::StopRecovery()
{
	SettleRecoveryToCurrentTime();
	bRecoveryRequested = false;
	SuspendRecoveryTimer();
}

void ULxDataResourceRecoveryModule::SettleRecoveryToCurrentTime()
{
	if (bApplyingRecovery || !bRecoveryRunning || !bNeedsRecovery)
	{
		return;
	}
	if (!bRecoveryRequested || !CanRunRecovery())
	{
		SuspendRecoveryTimer();
		return;
	}

	UWorld* World = GetWorld();
	const double CurrentGameTimeSeconds = World->GetTimeSeconds();
	const double ElapsedGameSeconds = CurrentGameTimeSeconds - LastRecoveryGameTimeSeconds;
	LastRecoveryGameTimeSeconds = CurrentGameTimeSeconds;
	if (!FMath::IsFinite(ElapsedGameSeconds) || ElapsedGameSeconds < 0.0)
	{
		RecoveryRemainders.Reset();
		return;
	}
	if (ElapsedGameSeconds <= 0.0)
	{
		return;
	}

	const ULxCharacterBaseAttributeSet* AttributeSet = OwnerComponent->GetRuntimeAttributeSet();
	if (AttributeSet == nullptr)
	{
		RecoveryRemainders.Reset();
		return;
	}

	// 一次收集全部资源恢复量，再统一提交，避免事件回调使遍历中的缓存失效。
	TArray<FLxResourceAttributeData> ResourceAttributes;
	AttributeSet->GetAllResourceAttributes(ResourceAttributes);
	TMap<FGameplayTag, float> RecoveryDeltas;
	for (const FLxResourceAttributeData& ResourceAttribute : ResourceAttributes)
	{
		const FGameplayTag ResourceTag = ResourceAttribute.AttributeIDTag;
		const double RecoveryRate = RecoveryRates.FindRef(ResourceTag);
		const double RemainingCapacity = FMath::Max(0.0, FMath::RoundToDouble(
			(static_cast<double>(ResourceAttribute.ValueLimit) - ResourceAttribute.Value) * DataResourcePrecisionScale)
			/ DataResourcePrecisionScale);
		if (!ResourceTag.IsValid() || !FMath::IsFinite(RecoveryRate) || RecoveryRate <= 0.0
			|| !FMath::IsFinite(RemainingCapacity) || RemainingCapacity <= 0.0)
		{
			RecoveryRemainders.Remove(ResourceTag);
			continue;
		}

		const double AccumulatedRecovery = RecoveryRemainders.FindRef(ResourceTag)
			+ RecoveryRate * ElapsedGameSeconds;
		const double WholeRecovery = FMath::FloorToDouble(
			AccumulatedRecovery * DataResourcePrecisionScale + DataResourcePrecisionTolerance) / DataResourcePrecisionScale;
		const double AppliedRecovery = FMath::Min(WholeRecovery, RemainingCapacity);
		if (AppliedRecovery > 0.0)
		{
			RecoveryDeltas.Add(ResourceTag, static_cast<float>(AppliedRecovery));
		}

		if (AppliedRecovery >= RemainingCapacity)
		{
			// 资源已经恢复到上限时丢弃多余供给，之后的消耗不会触发囤积恢复。
			RecoveryRemainders.Remove(ResourceTag);
		}
		else
		{
			RecoveryRemainders.Add(ResourceTag, FMath::Max(0.0, AccumulatedRecovery - AppliedRecovery));
		}
	}

	if (!RecoveryDeltas.IsEmpty())
	{
		TGuardValue<bool> ApplyingRecoveryGuard(bApplyingRecovery, true);
		OwnerComponent->ApplyResourceRecoveryDeltas(RecoveryDeltas);
		// 广播接收方可能改变速率、生命周期或模块状态，只从最新快照刷新缓存。
		RefreshRecoveryRates();
	}
}

void ULxDataResourceRecoveryModule::RefreshRecoveryRates()
{
	const ULxCharacterBaseAttributeSet* AttributeSet = OwnerComponent != nullptr
		? OwnerComponent->GetRuntimeAttributeSet() : nullptr;
	if (AttributeSet == nullptr)
	{
		RecoveryRates.Reset();
		bNeedsRecovery = false;
		UpdateSubscription();
		RecoveryRemainders.Reset();
		return;
	}

	TArray<FLxResourceAttributeData> ResourceAttributes;
	AttributeSet->GetAllResourceAttributes(ResourceAttributes);
	bNeedsRecovery = false;
	TMap<FGameplayTag, double> UpdatedRates;
	for (const FLxResourceAttributeData& ResourceAttribute : ResourceAttributes)
	{
		const FGameplayTag ResourceTag = ResourceAttribute.AttributeIDTag;
		if (!ResourceTag.IsValid() || !FMath::IsFinite(ResourceAttribute.RecoveryPerSecond)
			|| ResourceAttribute.RecoveryPerSecond <= 0.0f)
		{
			continue;
		}

		bNeedsRecovery |= ResourceAttribute.Value < ResourceAttribute.ValueLimit;
		UpdatedRates.Add(ResourceTag, static_cast<double>(ResourceAttribute.RecoveryPerSecond));
		if (!bRecoveryRequested || !OwnerComponent->IsCharacterAlive()
			|| ResourceAttribute.Value >= ResourceAttribute.ValueLimit)
		{
			RecoveryRemainders.Remove(ResourceTag);
		}
	}

	for (auto RemainderIterator = RecoveryRemainders.CreateIterator(); RemainderIterator; ++RemainderIterator)
	{
		if (!UpdatedRates.Contains(RemainderIterator.Key()))
		{
			RemainderIterator.RemoveCurrent();
		}
	}
	RecoveryRates = MoveTemp(UpdatedRates);
	UpdateSubscription();
	if (bRecoveryRequested && !bRecoveryRunning && CanRunRecovery())
	{
		// 外部治疗可能救回暂缓死亡的角色而不触发生命周期事件，从本次变更时刻续接恢复。
		ResumeRecoveryTimer();
	}
}

UWorld* ULxDataResourceRecoveryModule::GetWorld() const
{
	return OwnerComponent != nullptr ? OwnerComponent->GetWorld() : nullptr;
}

bool ULxDataResourceRecoveryModule::CanRunRecovery() const
{
	const UWorld* World = GetWorld();
	const AActor* OwnerActor = OwnerComponent != nullptr ? OwnerComponent->GetOwner() : nullptr;
	if (World == nullptr || !World->IsGameWorld() || OwnerActor == nullptr
		|| !OwnerActor->HasAuthority() || !OwnerComponent->IsCharacterAlive())
	{
		return false;
	}

	// AI 可能暂缓死亡状态转换，生命已经归零时仍须禁止自然恢复将角色救回。
	const ULxCharacterBaseAttributeSet* AttributeSet = OwnerComponent->GetRuntimeAttributeSet();
	FLxResourceAttributeData HealthAttribute;
	return AttributeSet == nullptr
		|| !AttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Health, HealthAttribute)
		|| HealthAttribute.Value > 0.0f;
}

void ULxDataResourceRecoveryModule::NotifySpent(FGameplayTag ResourceTag)
{
	if (!bRecoveryRunning || bNeedsRecovery || !RecoveryRates.Contains(ResourceTag)) return;
	bNeedsRecovery = true;
	UpdateSubscription();
}

void ULxDataResourceRecoveryModule::UpdateSubscription()
{
	auto* Queue = GetWorld() ? GetWorld()->GetSubsystem<ULxWorldScheduler>() : nullptr;
	if (!Queue) return;
	const bool bActive = bRecoveryRunning && bNeedsRecovery;
	if (Queue->Subscribed(ELxPulse::Recovery, this) == bActive) return;
	LastRecoveryGameTimeSeconds = GetWorld()->GetTimeSeconds();
	if (bActive)
		Queue->Subscribe(ELxPulse::Recovery, this, FSimpleDelegate::CreateUObject(this, &ThisClass::SettleRecoveryToCurrentTime));
	else
		Queue->Subscribe(ELxPulse::Recovery, this);
}

void ULxDataResourceRecoveryModule::ResumeRecoveryTimer()
{
	UWorld* World = GetWorld();
	if (bRecoveryRunning || World == nullptr || !bRecoveryRequested || !CanRunRecovery())
	{
		return;
	}

	RecoveryRemainders.Reset();
	LastRecoveryGameTimeSeconds = World->GetTimeSeconds();
	bRecoveryRunning = true;
	UpdateSubscription();
}

void ULxDataResourceRecoveryModule::SuspendRecoveryTimer()
{
	if (UWorld* World = GetWorld())
	{
		if (auto* Scheduler = World->GetSubsystem<ULxWorldScheduler>()) Scheduler->Subscribe(ELxPulse::Recovery, this);
		LastRecoveryGameTimeSeconds = World->GetTimeSeconds();
	}
	bRecoveryRunning = false;
	RecoveryRemainders.Reset();
}

void ULxDataResourceRecoveryModule::HandleLifecycleStateChanged(bool bInAlive, FGameplayTag InLifecycleStateTag)
{
	SuspendRecoveryTimer();
	RefreshRecoveryRates();
	if (bInAlive && bRecoveryRequested && CanRunRecovery())
	{
		ResumeRecoveryTimer();
	}
}
