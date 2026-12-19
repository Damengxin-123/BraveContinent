#include "LxCharacterMovementManagementComponent.h"
#include "LxMotionCalculationModule.h"
#include "LxMotionConfigModule.h"
#include "LxMotionStateModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "LxManagedMovementModules.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedAttackModules.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"

ULxCharacterMovementManagementComponent* ULxManagedMotionBase::Manager() const
{
	return Cast<ULxCharacterMovementManagementComponent>(GetOuter());
}

AActor* ULxManagedMotionBase::GetOwner() const
{
	return Manager() ? Manager()->GetOwner() : nullptr;
}

ACharacter* ULxManagedMotionBase::GetCharacterOwner() const
{
	return Cast<ACharacter>(GetOwner());
}

UWorld* ULxManagedMotionBase::GetWorld() const
{
	return Manager() ? Manager()->GetWorld() : nullptr;
}

ULxCharacterDataTransactionComponent* ULxManagedMotionBase::Transaction() const
{
	return Manager() ? Manager()->GetTransaction() : nullptr;
}

ULxCharacterMovementManagementComponent::ULxCharacterMovementManagementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
	Events = CreateDefaultSubobject<ULxMotionEventModule>(TEXT("运动事件模块"));
	Calculation = CreateDefaultSubobject<ULxMotionCalculationModule>(TEXT("运动动画计算模块"));
	Config = CreateDefaultSubobject<ULxMotionConfigModule>(TEXT("运动动画配置模块"));
	States = CreateDefaultSubobject<ULxMotionStateModule>(TEXT("运动状态模块"));
	Behavior = CreateDefaultSubobject<ULxManagedBehaviorModule>(TEXT("行为控制模块"));
	Animation = CreateDefaultSubobject<ULxManagedAnimationModule>(TEXT("动画处理模块"));
	CombatMotion = CreateDefaultSubobject<ULxManagedCombatMotion>(TEXT("战斗动作模块"));
}

ULxCharacterDataTransactionComponent* ULxCharacterMovementManagementComponent::GetTransaction() const
{
	if (BoundTransaction.IsValid()) return BoundTransaction.Get();
	return GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

void ULxCharacterMovementManagementComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	AddReplicatedSubObject(Behavior);
	AddReplicatedSubObject(States);
	AddReplicatedSubObject(Config);
}

void ULxCharacterMovementManagementComponent::OnRegister()
{
	Super::OnRegister();
	if (HasBegunPlay()) BaseComponentInitialize();
}

void ULxCharacterMovementManagementComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
}

void ULxCharacterMovementManagementComponent::BaseComponentInitialize()
{
	if (bInitialized || !GetOwner() || !IsRegistered()) return;
	auto* T = GetTransaction();
	if (!T || T->ResolveMovement() != this) return;
	bInitialized = true;
	BoundTransaction = T;
	Behavior->OnBehaviorStateChanged.AddUObject(this, &ThisClass::ForwardState);
	Behavior->OnBaseMotionSignalChanged.AddUObject(this, &ThisClass::ForwardBase);
	Behavior->OnActionMotionSignalChanged.AddUObject(this, &ThisClass::ForwardAction);
	Behavior->OnCombatStanceChanged.AddUObject(this, &ThisClass::ForwardStance);
	T->OnLifecycleStateChanged.AddUniqueDynamic(this, &ThisClass::HandleLife);
	T->OnStateTagsChanged.AddUniqueDynamic(this, &ThisClass::HandleStates);
	T->OnEquipmentChanged.AddUniqueDynamic(this, &ThisClass::MarkMotionContextDirty);
	T->OnProfessionChanged.AddUObject(this, &ThisClass::MarkMotionContextDirty);
	Animation->Initialize();
	Behavior->Initialize();
	RefreshPostures();
	States->Resolve();
	FGameplayTagContainer Combat;
	T->GetStateTagsByCategory(LxTag_CharacterState_Combat, Combat);
	HandleStates(LxTag_CharacterState_Combat, Combat);
	if (!IsAlive()) HandleLife(false, {});
	else if (ManagedSnapshot.Revision) ApplyManagedMotion(ManagedSnapshot);
	SetComponentTickEnabled(true);
}

void ULxCharacterMovementManagementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Shutdown();
	Super::EndPlay(Reason);
}

void ULxCharacterMovementManagementComponent::OnUnregister()
{
	Shutdown();
	Super::OnUnregister();
}

void ULxCharacterMovementManagementComponent::Shutdown()
{
	if (!bInitialized) return;
	bInitialized = false;
	SetComponentTickEnabled(false);
	if (auto* T = GetTransaction())
	{
		T->OnLifecycleStateChanged.RemoveDynamic(this, &ThisClass::HandleLife);
		T->OnStateTagsChanged.RemoveDynamic(this, &ThisClass::HandleStates);
		T->OnEquipmentChanged.RemoveDynamic(this, &ThisClass::MarkMotionContextDirty);
		T->OnProfessionChanged.RemoveAll(this);
	}
	CombatMotion->Shutdown();
	Animation->Shutdown();
	bContextDirty = false;
	Events->Reset();
	States->Reset();
	AppliedRevision = 0;
	if (GetOwner() && GetOwner()->HasAuthority() && ManagedSnapshot.Signal.CastId.IsValid())
	{
		++ManagedSnapshot.Revision;
		ManagedSnapshot.Signal = {};
		ManagedSnapshot.HeldPosition = -1.00f;
	}
	Behavior->OnBehaviorStateChanged.RemoveAll(this);
	Behavior->OnBaseMotionSignalChanged.RemoveAll(this);
	Behavior->OnActionMotionSignalChanged.RemoveAll(this);
	Behavior->OnCombatStanceChanged.RemoveAll(this);
	Behavior->Shutdown();
	ManagedMotionId.Invalidate();
	BoundTransaction.Reset();
}

void ULxCharacterMovementManagementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!bInitialized) return;
	if (bContextDirty && !bInRestPose)
	{
		bContextDirty = false;
		RefreshPostures();
		Animation->RefreshPlan(false);
		if (!ManagedMotionId.IsValid()) Animation->RefreshPlan(true);
		Animation->RefreshPosturePlan();
	}
	Behavior->Advance(DeltaTime);
	States->Advance();
	Animation->EnsureAnimationInstanceCached();
	if (CombatMotion->Bow.IsValid()) CombatMotion->DrawBow();
	Events->Advance(DeltaTime);
	if (OutfitIdle || OutfitWalk) UpdateOutfitMotion();
}

bool ULxCharacterMovementManagementComponent::IsAlive() const
{
	const auto* T = GetTransaction();
	return !T || !T->HasFeature(ELxCharacterFeature::DataManagement) || T->IsCharacterAlive();
}

void ULxCharacterMovementManagementComponent::HandleLife(bool bAlive, FGameplayTag StateTag)
{
	if (!bAlive && GetOwner()->HasAuthority() && ManagedMotionId.IsValid()) StopManagedMotion(ManagedMotionId);
	States->SetExclusive(ELxCharacterMotionType::Dead, !bAlive);
	if (!bAlive)
	{
		Behavior->SetAICombatEngaged(false);
		Behavior->SetCombatStanceActive(false);
	}
	if (bAlive && Animation->GetCurrentActionAnimationSignal().AnimationType == ELxCharacterMotionType::Dead)
		Behavior->SendActionAnimationMotionSignal({});
	Behavior->RefreshBaseBehaviorState();
}

void ULxCharacterMovementManagementComponent::HandleStates(FGameplayTag CategoryTag, const FGameplayTagContainer& StateTags)
{
	MarkMotionContextDirty();
	if (CategoryTag != LxTag_CharacterState_Combat) return;
	const auto Old = Behavior->ExternalCombatTags;
	Behavior->ExternalCombatTags = StateTags;
	for (auto Tag : Old)
		if (!StateTags.HasTagExact(Tag) && !Behavior->BehaviorStateRequestCounts.Contains(Tag))
			Behavior->SetBehaviorStateActive(Tag, false);
	for (auto Tag : StateTags) Behavior->SetBehaviorStateActive(Tag, true);
}

void ULxCharacterMovementManagementComponent::ForwardState(FGameplayTag Tag, bool bActive)
{
	Animation->ReceiveBehaviorStateChanged(Tag, bActive);
	if (Tag == LxTag_CharacterState_Combat_Aiming) States->SetPosture(ELxCharacterMotionType::Aim, bActive);
	else if (Tag == LxTag_CharacterState_Combat_Casting) States->SetPosture(ELxCharacterMotionType::Casting, bActive);
	else if (Tag == LxTag_CharacterState_Combat_Charging) States->SetPosture(ELxCharacterMotionType::Charging, bActive);
	else if (Tag == LxTag_CharacterState_Combat_Sustaining) States->SetPosture(ELxCharacterMotionType::Sustaining, bActive);
	if (auto* T = GetTransaction()) T->OnBehaviorStateChanged.Broadcast(Tag, bActive);
}

void ULxCharacterMovementManagementComponent::ForwardBase(const FLxCharacterMotionSignal& Signal)
{
	States->UpdateSignal(Signal, false);
}

void ULxCharacterMovementManagementComponent::ForwardAction(const FLxCharacterMotionSignal& Signal)
{
	States->UpdateSignal(Signal, true);
}

void ULxCharacterMovementManagementComponent::MarkMotionContextDirty()
{
	if (bInitialized) bContextDirty = true;
}

void ULxCharacterMovementManagementComponent::RefreshPostures()
{
	auto* Data = GetTransaction();
	if (!Data || !bInitialized) return;
	const auto* Main = Data->GetMainWeapon();
	States->SetPosture(ELxCharacterMotionType::TwoHand, Main && Main->IsTwoHandedWeapon());
	States->SetPosture(ELxCharacterMotionType::OneHand, Main && !Main->IsTwoHandedWeapon());
	States->SetPosture(ELxCharacterMotionType::BowDraw, Data->IsDrawingBow());
	States->SetPosture(ELxCharacterMotionType::ShieldRaised, Data->IsHoldingShield());
	States->SetPosture(ELxCharacterMotionType::CombatReady, Behavior->IsCombatStanceActive());
}

void ULxCharacterMovementManagementComponent::PresentSignal(const FLxCharacterMotionSignal& Signal, bool bAction)
{
	if (!bAction)
	{
		Animation->ReceiveBaseMotionSignal(Signal);
		if (auto* T = GetTransaction()) T->OnBaseMotionSignalChanged.Broadcast(Signal);
		return;
	}
	Animation->ReceiveActionMotionSignal(Signal);
	Events->Observe(Animation->Plan(true));
	if (auto* T = GetTransaction())
	{
		T->OnActionMotionSignalChanged.Broadcast(Signal);
		T->OnActionMotionNative.Broadcast(Signal);
	}
}

void ULxCharacterMovementManagementComponent::ForwardStance()
{
	RefreshPostures();
	if (auto* T = GetTransaction()) T->OnCombatStanceChanged.Broadcast(Behavior->IsCombatStanceActive());
}

void ULxCharacterMovementManagementComponent::ForwardNotify(const FLxCharacterAnimationEvent& Event)
{
	Events->Submit(Event);
}

void ULxCharacterMovementManagementComponent::ServerAddBehaviorState_Implementation(FGameplayTag Tag)
{
	BaseComponentInitialize();
	Behavior->AddBehaviorState(Tag);
}

void ULxCharacterMovementManagementComponent::ServerRemoveBehaviorState_Implementation(FGameplayTag Tag)
{
	BaseComponentInitialize();
	Behavior->RemoveBehaviorState(Tag);
}

void ULxCharacterMovementManagementComponent::UpdateOutfitMotion()
{
    auto* Actor = Cast<ACharacter>(GetOwner());
    if (!Actor || bInRestPose) return;
    const bool bMoving = Actor->GetVelocity().SizeSquared2D() > FMath::Square(8.00f);
    auto* Body = Actor->GetMesh();
    if (!Body || Body->GetAnimationMode() != EAnimationMode::AnimationSingleNode) return;
    UAnimSingleNodeInstance* Instance = Body->GetSingleNodeInstance();
    if (!Instance) return;
    const auto* Current = Instance->GetCurrentAsset();
    if (Current && Current != OutfitWalk && Current != OutfitIdle) return;
    UAnimSequence* Desired = bMoving && OutfitWalk ? OutfitWalk.Get() : OutfitIdle.Get();
    if (Desired && Current != Desired) Body->PlayAnimation(Desired, true);
    if (bMoving && Desired && Desired == OutfitWalk)
    {
        const float SpeedMps = Actor->GetVelocity().Size2D() * 0.01f;
        Body->SetPlayRate(Animation->OutfitRate(SpeedMps));
    }
    else if (Desired && !FMath::IsNearlyEqual(Body->GetPlayRate(), 1.00f))
        Body->SetPlayRate(1.00f);
}
