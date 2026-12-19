#include "LxCharacterCombatManagementComponent.h"
#include "LxManagedAppearanceModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"

#include "LxCombatOutputModule.h"
#include "LxManagedAttackModules.h"
#include "Components/BoxComponent.h"
#include "LxManagedSkillCastModule.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "GameFramework/Actor.h"

ULxCharacterCombatManagementComponent::ULxCharacterCombatManagementComponent()
{
	AimModule = CreateDefaultSubobject<ULxPlayerAimModule>(TEXT("玩家瞄准模块"));
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	Appearance = CreateDefaultSubobject<ULxManagedAppearanceModule>(TEXT("装备与换装外观"));
	Basic = CreateDefaultSubobject<ULxManagedBasicModule>(TEXT("普通攻击与连击模块"));
	Melee = CreateDefaultSubobject<ULxManagedMeleeModule>(TEXT("近身战斗模块"));
	Ranged = CreateDefaultSubobject<ULxManagedRangedModule>(TEXT("远程战斗模块"));
	Guard = CreateDefaultSubobject<ULxManagedGuardModule>(TEXT("格挡判定模块"));
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
	Casting = CreateDefaultSubobject<ULxManagedSkillCastModule>(TEXT("战斗技能释放模块"));
	Output = CreateDefaultSubobject<ULxCombatOutputModule>(TEXT("角色伤害输出模块"));
}

ULxCharacterDataTransactionComponent* ULxCharacterCombatManagementComponent::GetTransaction() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

void ULxCharacterCombatManagementComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	AddReplicatedSubObject(Casting);
}

void ULxCharacterCombatManagementComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
}

void ULxCharacterCombatManagementComponent::BaseComponentInitialize()
{
	auto* T = GetTransaction();
	if (bInitialized || !T) return;
	// 早期蓝图可能保存了模板引用，运行时保证每个角色独占外观缓存。
	if (!Appearance || Appearance->GetOuter() != this)
		Appearance = NewObject<ULxManagedAppearanceModule>(this);
	bInitialized = true;
	Casting->InitializeModule(this);
	T->OnLifecycleStateChanged.AddUniqueDynamic(this, &ThisClass::HandleLife);
	T->OnCombatStanceChanged.AddUniqueDynamic(Appearance.Get(), &ULxManagedAppearanceModule::RefreshWeaponStance);
	T->OnEquipmentChanged.AddUniqueDynamic(this, &ThisClass::RefreshHands);
	T->OnCharacterDamageReceived.AddUniqueDynamic(this, &ThisClass::HandleHurt);
	RefreshHands();
}

void ULxCharacterCombatManagementComponent::ShutdownCombat()
{
	if (!bInitialized) return;
	bInitialized = false;
	if (auto* T = GetTransaction())
	{
		T->OnLifecycleStateChanged.RemoveDynamic(this, &ThisClass::HandleLife);
		T->OnCombatStanceChanged.RemoveAll(Appearance.Get());
		T->OnEquipmentChanged.RemoveDynamic(this, &ThisClass::RefreshHands);
		T->OnCharacterDamageReceived.RemoveDynamic(this, &ThisClass::HandleHurt);
	}
	Interrupt();
	Ranged->Stop(true);
	if (WeaponBox) WeaponBox->DestroyComponent();
	if (ShieldBox) ShieldBox->DestroyComponent();
	WeaponBox = nullptr;
	ShieldBox = nullptr;
	Main.Reset();
	Off.Reset();
	MainDef = OffDef = nullptr;
	Casting->ShutdownModule();
	RequestStopSkillActionAnimation();
}

void ULxCharacterCombatManagementComponent::OnUnregister()
{
	ShutdownCombat();
	Super::OnUnregister();
}

void ULxCharacterCombatManagementComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ShutdownCombat();
	GetWorld()->GetTimerManager().ClearTimer(TownRecallTimer);
	Appearance->Clear();
	AimModule->ShutdownModule();
	Super::EndPlay(Reason);
}

void ULxCharacterCombatManagementComponent::HandleLife(bool bAlive, FGameplayTag StateTag)
{
	if (!bAlive && GetOwner() && GetOwner()->HasAuthority())
	{
		Interrupt();
		Casting->StopAllToggleSkills();
		Casting->CancelCurrentSkillRelease();
	}
}

bool ULxCharacterCombatManagementComponent::CanStartSkillCast() const
{
	const auto* T = GetTransaction();
	return bInitialized && !bResting && !bEnding && State.Action == ELxCombatAction::Idle && T && T->IsCharacterAlive() && T->CanPlayCastMotion();
}

bool ULxCharacterCombatManagementComponent::Submit(FGameplayTag Id, ELxSkillReleaseInputState Input,
	const FLxSkillCastContext& Context, FGuid Rune)
{
	BaseComponentInitialize();
	auto* T = GetTransaction();
	if (!bInitialized || !T || !GetOwner() || Input == ELxSkillReleaseInputState::None) return false;
	if (Input == ELxSkillReleaseInputState::HoldEnd || Input == ELxSkillReleaseInputState::HoldCancel)
		return Casting->StopHeldSkillCast(Input == ELxSkillReleaseInputState::HoldCancel);
	if (bResting || !T->IsCharacterAlive() || !Id.IsValid() || Context.AimDirection.ContainsNaN() || Context.AimLocation.ContainsNaN()) return false;
	if (Context.TargetActor && (!IsValid(Context.TargetActor) || Context.TargetActor->GetWorld() != GetWorld())) return false;
	auto* Item = Rune.IsValid() ? T->FindRuneSkill(Rune) : T->FindSkillItemByTagID(Id);
	if (!Item || !Item->ItemIsValid() || Item->ItemIDTag() != Id) return false;
	auto* Skill = Item->GetOrCreateSkillObject();
	if (!Skill) return false;
	const auto Cast = Casting->MakeSkillCastContext(Item, Context.TargetActor, Context.AimLocation,
		Context.bHasAimLocation, Context.AimDirection, Context.bHasAimDirection);
	if (Input == ELxSkillReleaseInputState::HoldStart) return !Rune.IsValid() && Casting->StartHeldSkillItem(Item, Cast);
	if (Input == ELxSkillReleaseInputState::HoldSwitch) return !Rune.IsValid() && Casting->SwitchHeldSkillItem(Item, Cast);
	if (Input == ELxSkillReleaseInputState::Cancel && Skill == Casting->GetCurrentCastingSkill() && GetOwner()->HasAuthority())
		return Casting->CancelCurrentSkillRelease();
	return Casting->HandleSkillReleaseInput(Skill, Input, Cast);
}

void ULxCharacterCombatManagementComponent::ServerHandleSkillItemReleaseInput_Implementation(FGameplayTag Id,
	ELxSkillReleaseInputState Input, AActor* Target, FVector_NetQuantize Location, bool bLocation,
	FVector_NetQuantizeNormal Direction, bool bDirection, FGuid Rune)
{
	FLxSkillCastContext Request;
	Request.TargetActor = Target;
	Request.AimLocation = Location;
	Request.AimDirection = Direction;
	Request.bHasAimLocation = bLocation;
	Request.bHasAimDirection = bDirection;
	Submit(Id, Input, Request, Rune);
}

void ULxCharacterCombatManagementComponent::ServerUpdateHeldSkillAim_Implementation(FGameplayTag Id,
	AActor* Target, FVector_NetQuantize Location, FVector_NetQuantizeNormal Direction)
{
	if (bInitialized) Casting->HandleHeldAimInputFromServer(Id, Target, Location, Direction);
}

bool ULxCharacterCombatManagementComponent::RequestSkillMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion)
{
	auto* T = GetTransaction();
	if (!T) return false;
	MotionId = Id;
	if (T->BeginCastMotion(Id, Skill, Motion)) return true;
	if (MotionId == Id) MotionId.Invalidate();
	return false;
}

void ULxCharacterCombatManagementComponent::RequestSetSkillActionPoseHeld(bool bHeld)
{
	if (auto* T = GetTransaction(); T && MotionId.IsValid()) T->HoldCastMotion(MotionId, bHeld);
}

void ULxCharacterCombatManagementComponent::RequestStopSkillActionAnimation()
{
	const FGuid Id = MotionId;
	MotionId.Invalidate();
	if (auto* T = GetTransaction(); T && Id.IsValid()) T->EndCastMotion(Id);
}
