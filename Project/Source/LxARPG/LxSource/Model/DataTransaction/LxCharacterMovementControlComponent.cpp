#include "LxCharacterMovementControlComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerMoveInputModule.h"
#include "LxManagedControlModules.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"

ULxCharacterMovementControlComponent* ULxManagedControlBase::Manager() const
{
	return Cast<ULxCharacterMovementControlComponent>(GetOuter());
}

AActor* ULxManagedControlBase::GetOwner() const
{
	return Manager() ? Manager()->GetOwner() : nullptr;
}

ACharacter* ULxManagedControlBase::GetCharacterOwner() const
{
	return Cast<ACharacter>(GetOwner());
}

UWorld* ULxManagedControlBase::GetWorld() const
{
	return Manager() ? Manager()->GetWorld() : nullptr;
}

ULxCharacterDataTransactionComponent* ULxManagedControlBase::Transaction() const
{
	return Manager() ? Manager()->GetTransaction() : nullptr;
}

ULxCharacterMovementControlComponent::ULxCharacterMovementControlComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
	MoveInputModule = CreateDefaultSubobject<ULxPlayerMoveInputModule>(TEXT("玩家移动输入模块"));
	Locomotion = CreateDefaultSubobject<ULxManagedLocomotionModule>(TEXT("地面移动模块"));
	Air = CreateDefaultSubobject<ULxManagedAirControlModule>(TEXT("空中控制模块"));
	Flight = CreateDefaultSubobject<ULxManagedFlightModule>(TEXT("飞行模块"));
	Facing = CreateDefaultSubobject<ULxManagedFacingModule>(TEXT("朝向控制模块"));
	Navigation = CreateDefaultSubobject<ULxManagedNavigationModule>(TEXT("导航移动模块"));
	Displacement = CreateDefaultSubobject<ULxManagedDisplacementModule>(TEXT("特殊位移模块"));
}

ULxCharacterDataTransactionComponent* ULxCharacterMovementControlComponent::GetTransaction() const
{
	if (BoundTransaction.IsValid()) return BoundTransaction.Get();
	return GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

void ULxCharacterMovementControlComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	AddReplicatedSubObject(Locomotion);
	AddReplicatedSubObject(Flight);
}

void ULxCharacterMovementControlComponent::OnRegister()
{
	Super::OnRegister();
	if (HasBegunPlay()) BaseComponentInitialize();
}

void ULxCharacterMovementControlComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
}

void ULxCharacterMovementControlComponent::BaseComponentInitialize()
{
	if (bInitialized || !GetOwner() || !IsRegistered()) return;
	auto* T = GetTransaction();
	if (!T || T->ResolveMovementControl() != this) return;
	bInitialized = true;
	BoundTransaction = T;
	if (auto* Character = Cast<ACharacter>(GetOwner()); Character && Character->GetCharacterMovement())
		PreviousWalkSpeed = Character->GetCharacterMovement()->MaxWalkSpeed;
	T->OnLifecycleStateChanged.AddUniqueDynamic(this, &ThisClass::HandleLife);
	Locomotion->Initialize();
	Flight->ApplyState(Flight->FlightState);
	if (!IsAlive()) ApplyLifeMovement(false);
	SetComponentTickEnabled(true);
}

void ULxCharacterMovementControlComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Shutdown();
	Super::EndPlay(Reason);
}

void ULxCharacterMovementControlComponent::OnUnregister()
{
	Shutdown();
	Super::OnUnregister();
}

void ULxCharacterMovementControlComponent::Shutdown()
{
	if (!bInitialized) return;
	MoveInputModule->ShutdownModule();
	if (IsValid(GetOwner()) && GetOwner()->HasAuthority()) Navigation->StopActiveMovement();
	SetComponentTickEnabled(false);
	if (auto* T = GetTransaction()) T->OnLifecycleStateChanged.RemoveDynamic(this, &ThisClass::HandleLife);
	Displacement->Stop();
	Displacement->SetSeated(false);
	Flight->ShutdownModule();
	bInitialized = false;
	Air->ConsumeJump();
	Facing->Shutdown();
	Locomotion->bSprintRequested = false;
	Locomotion->bPatrolSpeedActive = Locomotion->bSevereSnowSlow = false;
	Locomotion->TerrainEffectsCheckRemaining = 0.00f;
	if (auto* Locked = LockedController.Get()) Locked->SetIgnoreMoveInput(false);
	LockedController.Reset();
	bDeathStop = false;
	if (auto* Character = Cast<ACharacter>(GetOwner()); Character && PreviousWalkSpeed.IsSet() && Character->GetCharacterMovement())
		Character->GetCharacterMovement()->MaxWalkSpeed = PreviousWalkSpeed.GetValue();
	PreviousWalkSpeed.Reset();
	BoundTransaction.Reset();
}

void ULxCharacterMovementControlComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!bInitialized) return;
	Air->Advance(DeltaTime);
	Flight->TickModule();
	Facing->Advance(DeltaTime);
	Locomotion->Advance(DeltaTime);
}

bool ULxCharacterMovementControlComponent::IsAlive() const
{
	const auto* T = GetTransaction();
	return !T || !T->HasFeature(ELxCharacterFeature::DataManagement) || T->IsCharacterAlive();
}

void ULxCharacterMovementControlComponent::RefreshSpeed()
{
	if (bInitialized) Locomotion->ApplySpeed();
}

void ULxCharacterMovementControlComponent::HandleLife(bool bAlive, FGameplayTag StateTag)
{
	if (!bAlive)
	{
		Flight->StopFlight();
		Locomotion->SetSprintRequested(false);
		Displacement->Stop();
	}
}

void ULxCharacterMovementControlComponent::ApplyLifeMovement(bool bAlive)
{
	auto* Character = Cast<ACharacter>(GetOwner());
	if (!Character || bDeathStop == !bAlive) return;
	auto* Movement = Character->GetCharacterMovement();
	if (!Movement) return;
	bDeathStop = !bAlive;
	if (!bAlive)
	{
		Flight->StopFlight();
		Navigation->StopActiveMovement();
		LockedController = Character->GetController();
		if (auto* Controller = LockedController.Get()) Controller->SetIgnoreMoveInput(true);
		Movement->DisableMovement();
	}
	else
	{
		if (auto* Controller = LockedController.Get()) Controller->SetIgnoreMoveInput(false);
		LockedController.Reset();
		const auto* Player = Cast<ALxPlayerCharacter>(Character);
		if (Movement->MovementMode == MOVE_None && !(Player && Player->GetCompanionComponent()->IsDriving()))
			Movement->SetMovementMode(MOVE_Walking);
	}
}

void ULxCharacterMovementControlComponent::ServerMotionYaw_Implementation(float Yaw)
{
	BaseComponentInitialize();
	if (FMath::IsFinite(Yaw) && GetOwner() && IsAlive()) GetOwner()->SetActorRotation(FRotator(0.00f, FRotator::NormalizeAxis(Yaw), 0.00f));
}

void ULxCharacterMovementControlComponent::ServerAddFacingControlRequest_Implementation()
{
	BaseComponentInitialize();
	Facing->AddFacingControlRequest();
}

void ULxCharacterMovementControlComponent::ServerRemoveFacingControlRequest_Implementation(float Hold)
{
	BaseComponentInitialize();
	Facing->RemoveFacingControlRequest(Hold);
}

void ULxCharacterMovementControlComponent::ServerRefreshFacingControl_Implementation(float Hold)
{
	BaseComponentInitialize();
	Facing->RefreshFacingControl(Hold);
}

void ULxCharacterMovementControlComponent::ServerSetSprintRequested_Implementation(bool bRequested)
{
	BaseComponentInitialize();
	Locomotion->SetSprintRequested(bRequested);
}
