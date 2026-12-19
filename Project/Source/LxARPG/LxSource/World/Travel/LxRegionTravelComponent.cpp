#include "LxRegionTravelComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "LxARPG/LxSource/Model/Input/Logic/LxInputComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/UI/Travel/LxRegionTravelWidget.h"
#include "Misc/App.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace
{
	/** 先给遮罩留出绘制时间，再请求目标区域。 */
	constexpr double CoverBeforeLoadingSeconds = 0.20;
	/** 落地后连续平稳帧的时长。 */
	constexpr double RequiredStableSeconds = 0.25;
	/** 已确认区域加载后对帧时间恢复的最长等待。 */
	constexpr double MaxSettlingSeconds = 3.00;
	/** 预加载或网络确认失败时结束流程。 */
	constexpr double TravelTimeoutSeconds = 18.00;
	/** 收到权威确认后，允许角色位置同步及周边流送的时间。 */
	constexpr double ArrivalSyncTimeoutSeconds = 6.00;
	/** 允许网络校正与地面胶囊偏移的到达误差，单位米。 */
	constexpr double ArrivalToleranceMeters = 3.00;
}

ULxRegionTravelComponent::ULxRegionTravelComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

bool ULxRegionTravelComponent::TravelToRegion(FVector DestinationMeters, FRotator Facing)
{
	auto* Controller = Cast<ALxPlayerController>(GetOwner());
	auto* Character = Controller ? Cast<ALxPlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (!Controller || !Controller->HasAuthority() || IsTravelling() || !IsValid(Character)
		|| !Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()
		|| DestinationMeters.ContainsNaN() || Facing.ContainsNaN() || GetWorld()->IsPaused())
	{
		return false;
	}
	TravelSequence = TravelSequence == MAX_int32 ? 1 : TravelSequence + 1;
	BeginTravel(TravelSequence, Character, DestinationMeters * 100.0, Facing);
	if (!Controller->IsLocalController()) ClientBeginTravel(ActiveId, TargetLocation, Facing);
	return true;
}

void ULxRegionTravelComponent::BeginTravel(int32 RequestId, ALxPlayerCharacter* Character,
	const FVector& Destination, const FRotator& Facing)
{
	auto* Controller = CastChecked<ALxPlayerController>(GetOwner());
	ActiveId = RequestId;
	TravellingCharacter = Character;
	TargetLocation = Destination;
	TargetFacing = Facing;
	StartedAt = LastFrameAt = FPlatformTime::Seconds();
	StableFrameLimit = FMath::Clamp(FApp::GetDeltaTime() * 1.25, 0.05, 0.10);
	Controller->SetIgnoreMoveInput(true);
	Controller->SetIgnoreLookInput(true);
	if (Controller->IsLocalController())
	{
		if (auto* Input = Controller->FindComponentByClass<ULxInputComponent>()) Input->ReleaseHeldInputActions();
		if (Controller->PlayerInput) Controller->PlayerInput->FlushPressedKeys();
		UClass* WidgetClass = LoadingWidgetClass ? LoadingWidgetClass.Get() : ULxRegionTravelWidget::StaticClass();
		LoadingWidget = CreateWidget<ULxRegionTravelWidget>(Controller, WidgetClass);
		if (LoadingWidget)
		{
			LoadingWidget->AddToPlayerScreen(10000);
			LoadingWidget->UpdateLoading(0.08f, NSLOCTEXT("LxRegionTravel", "Preparing", "正在准备跨区"));
		}
	}
	if (GetWorld()->GetWorldPartition())
		if (auto* Partition = GetWorld()->GetSubsystem<UWorldPartitionSubsystem>())
		{
			Partition->RegisterStreamingSourceProvider(this);
			bSourceRegistered = true;
		}
	SetComponentTickEnabled(true);
}

bool ULxRegionTravelComponent::GetStreamingSource(FWorldPartitionStreamingSource& OutSource) const
{
	if (!IsTravelling() || !bPreloadStarted) return false;
	OutSource = FWorldPartitionStreamingSource(
		FName(*FString::Printf(TEXT("%s_RegionTravel"), *GetOwner()->GetName())),
		TargetLocation, TargetFacing, EStreamingSourceTargetState::Activated,
		false, EStreamingSourcePriority::High, false);
	return true;
}

bool ULxRegionTravelComponent::IsDestinationReady() const
{
	const auto* Partition = GetWorld()->GetSubsystem<UWorldPartitionSubsystem>();
	return bPreloadStarted && (!bSourceRegistered || !Partition || Partition->IsStreamingCompleted(this));
}

void ULxRegionTravelComponent::ClientBeginTravel_Implementation(int32 RequestId, FVector Destination, FRotator Facing)
{
	auto* Controller = CastChecked<ALxPlayerController>(GetOwner());
	if (IsTravelling()) ClearTravel();
	BeginTravel(RequestId, Cast<ALxPlayerCharacter>(Controller->GetPawn()), Destination, Facing);
}

void ULxRegionTravelComponent::ServerConfirmTravelReady_Implementation(int32 RequestId)
{
	if (IsTravelling() && RequestId == ActiveId) bClientReady = true;
}

void ULxRegionTravelComponent::ClientCompleteTravel_Implementation(int32 RequestId, bool bSucceeded, FVector ActualLocation)
{
	if (IsTravelling() && RequestId == ActiveId) CompleteTravel(bSucceeded, ActualLocation);
}

void ULxRegionTravelComponent::CommitTravel(ALxPlayerCharacter& Character)
{
	auto* Controller = CastChecked<ALxPlayerController>(GetOwner());
	const bool bSucceeded = Character.TeleportTo(TargetLocation, TargetFacing);
	if (bSucceeded)
	{
		auto* Movement = Character.GetCharacterMovement();
		Movement->StopMovementImmediately();
		Movement->ForceClientAdjustment();
		Character.ForceNetUpdate();
		Controller->SetControlRotation(TargetFacing);
		Controller->ClientSetRotation(TargetFacing, true);
	}
	const FVector ActualLocation = Character.GetActorLocation();
	if (Controller->IsLocalController())
	{
		CompleteTravel(bSucceeded, ActualLocation);
	}
	else
	{
		ClientCompleteTravel(ActiveId, bSucceeded, ActualLocation);
		ClearTravel();
	}
}

void ULxRegionTravelComponent::CompleteTravel(bool bSucceeded, const FVector& ActualLocation)
{
	if (!bSucceeded)
	{
		UE_LOG(LogTemp, Log, TEXT("跨区加载未完成，已恢复控制（请求 %d）。"), ActiveId);
		if (auto* Controller = Cast<ALxPlayerController>(GetOwner()))
			Controller->ClientMessage(NSLOCTEXT("LxRegionTravel", "Interrupted", "本次跨区未完成，请重新尝试。").ToString());
		ClearTravel();
		return;
	}
	bArrived = true;
	bLocalArrivalConfirmed = GetOwner()->HasAuthority();
	ArrivedLocation = ActualLocation;
	ArrivedAt = FPlatformTime::Seconds();
}

void ULxRegionTravelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	auto* Controller = CastChecked<ALxPlayerController>(GetOwner());
	auto* Character = TravellingCharacter.Get();
	const double Now = FPlatformTime::Seconds();
	const bool bInvalidCharacter = !Character || Controller->GetPawn() != Character
		|| !Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive();
	if (bInvalidCharacter || (!bArrived && Now - StartedAt >= TravelTimeoutSeconds))
	{
		if (Controller->HasAuthority() && !Controller->IsLocalController())
		{
			ClientCompleteTravel(ActiveId, false, FVector::ZeroVector);
			ClearTravel();
		}
		else CompleteTravel(false, FVector::ZeroVector);
		return;
	}

	// 在登记后的下一次检查才读取结果，允许分区在帧末更新源。
	const bool bDestinationReady = IsDestinationReady();
	bPreloadStarted |= Now - StartedAt >= CoverBeforeLoadingSeconds;
	if (Controller->IsLocalController() && bDestinationReady && !bClientReady)
	{
		bClientReady = true;
		if (!Controller->HasAuthority()) ServerConfirmTravelReady(ActiveId);
	}
	if (Controller->HasAuthority() && bClientReady && bDestinationReady && !bArrived)
	{
		CommitTravel(*Character);
		if (!IsTravelling()) return;
	}
	if (Controller->IsLocalController()) UpdateLocalScreen(Now, bDestinationReady);
}

void ULxRegionTravelComponent::UpdateLocalScreen(double Now, bool bDestinationReady)
{
	const double FrameSeconds = Now - LastFrameAt;
	LastFrameAt = Now;
	if (bArrived && !bLocalArrivalConfirmed)
		bLocalArrivalConfirmed = FVector::DistSquared(TravellingCharacter->GetActorLocation(), ArrivedLocation)
			<= FMath::Square(ArrivalToleranceMeters * 100.0);
	if (!bLocalArrivalConfirmed || !bDestinationReady)
	{
		StableSeconds = 0.0;
		if (bArrived && Now - ArrivedAt >= ArrivalSyncTimeoutSeconds)
		{
			CompleteTravel(false, FVector::ZeroVector);
			return;
		}
		if (LoadingWidget)
		{
			// 世界分区只有完成信号。横条显示阶段，不把估算值标成资源百分比。
			const float Progress = SettlingSince > 0.0 ? 0.99f : bClientReady ? 0.72f
				: static_cast<float>(FMath::Lerp(0.08, 0.64, FMath::Clamp((Now - StartedAt) / 4.00, 0.0, 1.0)));
			LoadingWidget->UpdateLoading(Progress, bClientReady
				? NSLOCTEXT("LxRegionTravel", "Travelling", "正在进入目标区域")
				: NSLOCTEXT("LxRegionTravel", "Streaming", "正在加载目标区域"));
		}
		return;
	}

	if (SettlingSince == 0.0) SettlingSince = Now;
	StableSeconds = FrameSeconds <= StableFrameLimit ? StableSeconds + FrameSeconds : 0.0;
	if (StableSeconds >= RequiredStableSeconds || Now - SettlingSince >= MaxSettlingSeconds)
	{
		UE_LOG(LogTemp, Log, TEXT("跨区加载完成，耗时 %.2f 秒，画面等待 %.2f 秒（%s）。"),
			Now - StartedAt, Now - SettlingSince, StableSeconds >= RequiredStableSeconds ? TEXT("帧时间已稳定") : TEXT("已达到画面等待上限"));
		ClearTravel();
		return;
	}
	if (LoadingWidget)
		LoadingWidget->UpdateLoading(static_cast<float>(0.80 + 0.19 * FMath::Clamp(
			(Now - SettlingSince) / RequiredStableSeconds, 0.0, 1.0)),
			NSLOCTEXT("LxRegionTravel", "Settling", "正在恢复画面"));
}

void ULxRegionTravelComponent::ClearTravel()
{
	if (!IsTravelling()) return;
	ActiveId = 0;
	if (bSourceRegistered)
	{
		if (auto* Partition = UWorld::GetSubsystem<UWorldPartitionSubsystem>(GetWorld()))
			Partition->UnregisterStreamingSourceProvider(this);
		bSourceRegistered = false;
	}
	if (LoadingWidget)
	{
		LoadingWidget->RemoveFromParent();
		LoadingWidget = nullptr;
	}
	if (auto* Controller = Cast<ALxPlayerController>(GetOwner()))
	{
		if (Controller->PlayerInput) Controller->PlayerInput->FlushPressedKeys();
		Controller->SetIgnoreMoveInput(false);
		Controller->SetIgnoreLookInput(false);
	}
	SetComponentTickEnabled(false);
	TravellingCharacter.Reset();
	bClientReady = bArrived = bLocalArrivalConfirmed = bPreloadStarted = false;
	SettlingSince = StableSeconds = 0.0;
}

void ULxRegionTravelComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearTravel();
	Super::EndPlay(EndPlayReason);
}
