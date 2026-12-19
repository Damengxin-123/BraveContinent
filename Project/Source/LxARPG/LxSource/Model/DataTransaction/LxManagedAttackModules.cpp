#include "LxManagedAttackModules.h"
#include "LxManagedAppearanceModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"
#include "LxManagedSkillCastModule.h"
#include "LxManagedArrow.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxRetargetedCharacterMesh.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"

ULxCharacterCombatManagementComponent* ULxManagedAttackBase::Combat() const
{
	return Cast<ULxCharacterCombatManagementComponent>(GetOuter());
}

AActor* ULxManagedAttackBase::Owner() const
{
	return Combat() ? Combat()->GetOwner() : nullptr;
}

UWorld* ULxManagedAttackBase::GetWorld() const
{
	return Owner() ? Owner()->GetWorld() : nullptr;
}

ULxCharacterDataTransactionComponent* ULxManagedAttackBase::Data() const
{
	return Combat() ? Combat()->GetTransaction() : nullptr;
}

void ULxCharacterCombatManagementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterCombatManagementComponent, State);
}

void ULxCharacterCombatManagementComponent::OnRep_Action()
{
	if (auto* T = GetTransaction())
	{
		T->PresentCombatAction(State);
		const auto* Pawn = Cast<APawn>(GetOwner());
		const bool bLocalAim = Pawn && Pawn->IsLocallyControlled() && AimModule->GetPlayerControlComponent();
		SetComponentTickEnabled(bInitialized && (bLocalAim || (GetOwner()->HasAuthority() && (State.Action != ELxCombatAction::Idle || Basic->bHeld))));
		Appearance->RefreshWeaponStance(T->IsCombatStanceActive());
		T->OnCombatActionChanged.Broadcast(State);
	}
	OnDataChange.Broadcast();
}

void ULxCharacterCombatManagementComponent::Publish()
{
	GetOwner()->ForceNetUpdate();
	OnRep_Action();
}

bool ULxCharacterCombatManagementComponent::HasShield() const
{
	return Off.IsValid() && ((OffDef && OffDef->Use == ELxEquipmentUse::Shield)
		|| Off->ItemIDTag().MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("物品.装备.副手.盾牌"), false)));
}

bool ULxCharacterCombatManagementComponent::IsMeleeWeapon() const
{
	return Main.IsValid() && !Ranged->HasBow() && !Ranged->HasCrossbow()
		&& (!MainDef || MainDef->Use == ELxEquipmentUse::Melee || !MainDef->MeleeSkills.IsEmpty());
}

void ULxCharacterCombatManagementComponent::RefreshHands()
{
	if (!GetWorld() || GetWorld()->bIsTearingDown) return;
	Appearance->RefreshEquipment();
	auto* T = GetTransaction();
	if (!T || !GetOwner()) return;
	TArray<ULxItemSlotData*> Slots;
	T->GetAllEquipment(Slots);
	/** 从新装备槽位读取当前物品，不向旧装备逻辑查询身份。 */
	auto Read = [&Slots](int32 Index)
	{
		return Slots.IsValidIndex(Index) && Slots[Index] ? Cast<ULxEquipment>(Slots[Index]->GetItem()) : nullptr;
	};
	auto* Weapon = Read(0);
	auto* Deputy = Read(1);
	if (Weapon == Main.Get() && Deputy == Off.Get() && !Main.IsStale() && !Off.IsStale()) return;
	const bool bWeaponChanged = Main.Get() != Weapon || Main.IsStale();
	if (GetOwner()->HasAuthority())
	{
		if (State.Action != ELxCombatAction::Idle || Basic->bHeld) Interrupt();
		if (bWeaponChanged)
		{
			Basic->Stop(true);
			Ranged->Stop(true);
		}
	}
	Main = Weapon;
	Off = Deputy;
	MainDef = Weapon ? Weapon->EquipmentInformation().VisualDefinition.LoadSynchronous() : nullptr;
	OffDef = Deputy ? Deputy->EquipmentInformation().VisualDefinition.LoadSynchronous() : nullptr;
	if (!GetOwner()->HasAuthority()) return;

	/** 有匹配外观时沿用其挂点；仅数据角色使用手骨或根节点构建独立判定体。 */
	auto Build = [&](int32 Index, TObjectPtr<UBoxComponent>& Box, bool bEnabled, const ULxEquipmentVisualDefinition* Def)
	{
		if (Box) Box->DestroyComponent();
		Box = nullptr;
		if (!bEnabled) return;
		auto* Actor = GetOwner();
		auto* Body = Actor->FindComponentByClass<USkeletalMeshComponent>();
		if (auto* Retarget = Actor->FindComponentByClass<ULxRetargetedCharacterMesh>(); Retarget && Retarget->GetSkeletalMeshAsset()) Body = Retarget;
		auto* Parent = Body ? static_cast<USceneComponent*>(Body) : Actor->GetRootComponent();
		FName Socket = Def ? Def->Socket : NAME_None;
		if (Body && (Socket.IsNone() || !Body->DoesSocketExist(Socket)))
		{
			Socket = Index == 0 ? TEXT("右手挂点") : TEXT("左手挂点");
			if (!Body->DoesSocketExist(Socket)) Socket = Index == 0 ? TEXT("hand_r") : TEXT("hand_l");
		}
		auto* Visual = Appearance.Get();
		auto* Mesh = Visual ? Visual->GetSlotMesh(Index) : nullptr;
		const bool bVisual = IsValid(Mesh) && Def && Mesh->GetStaticMesh();
		if (bVisual) { Parent = Mesh; Socket = NAME_None; }
		const auto* Shape = Def ? Def : GetDefault<ULxEquipmentVisualDefinition>();
		Box = NewObject<UBoxComponent>(Actor, NAME_None, RF_Transient);
		if (Parent) Box->SetupAttachment(Parent, Socket);
		const FTransform Grip = bVisual || !Def ? FTransform::Identity : FTransform(Def->Rotation, Def->OffsetMeters * 100.00, Def->Scale);
		Box->SetRelativeTransform(FTransform(FQuat::Identity, Shape->CollisionCenterMeters * 100.00) * Grip);
		Box->SetBoxExtent(Shape->CollisionExtentMeters.GetAbs().ComponentMax(FVector(0.01)) * 100.00);
		Box->SetCollisionObjectType(ECC_WorldDynamic);
		Box->SetCollisionResponseToAllChannels(ECR_Overlap);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetCanEverAffectNavigation(false);
		Box->RegisterComponent();
	};
	Build(0, WeaponBox, IsMeleeWeapon(), MainDef);
	Build(1, ShieldBox, HasShield(), OffDef);
	Publish();
}

ELxCloseCombatState ULxCharacterCombatManagementComponent::CloseState() const
{
	switch (State.Action)
	{
	case ELxCombatAction::Raise:
	case ELxCombatAction::Guard: return ELxCloseCombatState::Blocking;
	case ELxCombatAction::Weapon:
	case ELxCombatAction::LeftPunch:
	case ELxCombatAction::RightPunch: return ELxCloseCombatState::Attacking;
	default: return ELxCloseCombatState::Idle;
	}
}

bool ULxCharacterCombatManagementComponent::CanAct() const
{
	return GetOwner() && GetOwner()->HasAuthority() && Casting->IsSkillCastIdle() && CanStartSkillCast();
}

bool ULxCharacterCombatManagementComponent::StartBody(ELxCombatAction Action, ELxCharacterMotionType Type, FGameplayTag Tag, UAnimMontage* Montage)
{
	if (!CanAct()) return false;
	State.Id = FGuid::NewGuid();
	State.Skill = Tag;
	State.Montage = Montage;
	State.Action = Action;
	Started = GetWorld()->GetTimeSeconds();
	if (!RequestSkillMotion(State.Id, Tag, Type))
	{
		MotionId.Invalidate();
		State.Id.Invalidate();
		State.Montage = nullptr;
		State.Skill = {};
		State.Action = ELxCombatAction::Idle;
		return false;
	}
	Publish();
	return State.Action == Action;
}

void ULxCharacterCombatManagementComponent::FinishBody(bool bCancel)
{
	if (bEnding || State.Action == ELxCombatAction::Idle) return;
	TGuardValue<bool> GuardEnd(bEnding, true);
	const auto Previous = CloseState();
	const bool bSkill = Casting->GetHeldAnimationCastId().IsValid() && State.Id == Casting->GetHeldAnimationCastId();
	auto* T = GetTransaction();
	if (Previous == ELxCloseCombatState::Attacking)
	{
		Melee->Close(!bCancel);
		if (T && (Melee->bFacing || State.Action == ELxCombatAction::LeftPunch || State.Action == ELxCombatAction::RightPunch))
			T->SetCastFacing(false, {});
		Melee->bFacing = false;
		Melee->Request = {};
		if (T) T->RemoveStateTagsFromSource(TEXT("战斗近身攻击"));
	}
	if (Previous == ELxCloseCombatState::Blocking) Guard->Reset();
	if (T && State.Action == ELxCombatAction::Draw)
	{
		T->RemoveStateTagsFromSource(TEXT("战斗拉弦"));
		T->SetCastFacing(false, {});
	}
	if (T) T->StopDodge();
	if (bSkill && bCancel && !Casting->IsSkillCastIdle()) Casting->CancelCurrentSkillRelease();
	if (!bSkill) RequestStopSkillActionAnimation();
	State.Id.Invalidate();
	State.Montage = nullptr;
	State.Skill = {};
	State.Action = ELxCombatAction::Idle;
	State.DrawStart = -1.00;
	State.bMagic = false;
	if (bCancel) Basic->Stop(false);
	if (T && Previous == ELxCloseCombatState::Attacking) T->OnMeleeAttackEnded.Broadcast(FLxMeleeAttackEndContext());
	if (T && Previous == ELxCloseCombatState::Blocking) T->OnBlockEnded.Broadcast(FLxBlockEndContext());
	Publish();
}

void ULxCharacterCombatManagementComponent::Interrupt()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	Basic->Stop(false);
	Ranged->Stop(false);
	FinishBody(true);
	Casting->CancelCurrentSkillRelease();
	Publish();
}

void ULxCharacterCombatManagementComponent::HandleHurt(const FLxDamageReceiveResult& Result, AActor* Attacker)
{
	if (Result.bIgnoredDamage || Result.GetTotalDamageValue() <= 0.00f || !CanAct()) return;
	StartBody(ELxCombatAction::Hurt, ELxCharacterMotionType::Hurt);
}

void ULxCharacterCombatManagementComponent::ServerCombatCommand_Implementation(ELxCombatCommand Input, FGameplayTag Skill, FVector_NetQuantizeNormal Direction)
{
	Command(Input, Skill, Direction);
}

bool ULxCharacterCombatManagementComponent::Command(ELxCombatCommand Input, FGameplayTag Skill, FVector Direction)
{
	BaseComponentInitialize();
	auto* T = GetTransaction();
	if (!T || !bInitialized || bEnding || !GetOwner()->HasAuthority() || Direction.ContainsNaN()) return false;
	if (Input == ELxCombatCommand::Cancel) { Interrupt(); return true; }
	if (!T->IsCharacterAlive()) return false;
	switch (Input)
	{
	case ELxCombatCommand::Ammo:
		if (!ALxManagedArrow::IsPhysicalAmmo(Skill) || !T->CheckHaveItemList({FLxItemQuote(Skill, 1)})) return false;
		State.Ammo = Skill;
		Publish();
		return true;
	case ELxCombatCommand::Attack:
		if (Ranged->HasCrossbow() && !Skill.IsValid()) return Ranged->Burst(Direction);
		return Basic->Start(Skill, false);
	case ELxCombatCommand::Press:
		if (!Skill.IsValid() && (Ranged->HasBow() || Ranged->HasCrossbow())) return Ranged->Input(true, false, Direction);
		return Basic->Start(Skill, true);
	case ELxCombatCommand::Release:
		if (State.Action == ELxCombatAction::Draw || Ranged->bPending) return Ranged->Input(false, false, Direction);
		Basic->Stop(false);
		Publish();
		return true;
	case ELxCombatCommand::MagicPress:
	case ELxCombatCommand::MagicRelease: return Ranged->Input(Input == ELxCombatCommand::MagicPress, true, Direction);
	case ELxCombatCommand::Guard:
	{
		FLxBlockRequest Request;
		Request.ShieldCollision = ShieldBox;
		return Guard->Start(Request);
	}
	case ELxCombatCommand::Lower: return Guard->Stop(false);
	case ELxCombatCommand::Dodge: return Evade(-GetOwner()->GetActorForwardVector(), {}, 0.64f, 1.90f, false, false);
	case ELxCombatCommand::Left:
	case ELxCombatCommand::Right:
	{
		const auto Facing = Direction.GetSafeNormal2D(UE_SMALL_NUMBER, GetOwner()->GetActorForwardVector());
		return Evade(FVector::CrossProduct(FVector::UpVector, Facing) * (Input == ELxCombatCommand::Left ? -1.00 : 1.00), Facing, 0.64f, 1.90f, true, false);
	}
	default: return false;
	}
}

void ULxCharacterCombatManagementComponent::ActionEvent(const FLxCharacterAnimationEvent& Event)
{
	if (!Event.bActionChannel || !State.Id.IsValid() || Event.CastId != State.Id || Event.SkillId != State.Skill) return;
	if (Event.NotifyName == TEXT("格挡保持") && State.Action == ELxCombatAction::Raise) Guard->Raise();
	else if (Event.NotifyName == TEXT("近战开始") && (State.Action == ELxCombatAction::LeftPunch || State.Action == ELxCombatAction::RightPunch)) Melee->Open();
	else if (Event.NotifyName == TEXT("近战结束") && State.bWindow) Melee->Close(true);
	else if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName() && State.Action != ELxCombatAction::Guard)
		FinishBody(false);
}

void ULxCharacterCombatManagementComponent::CloseStrike(FGuid Id, bool bCompleted)
{
	if (bEnding || State.Id != Id || CloseState() != ELxCloseCombatState::Attacking) return;
	if (!bCompleted) { Basic->Stop(false); Melee->Close(false); }
	FinishBody(false);
}

void ULxCharacterCombatManagementComponent::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, TickFunction);
	if (AimModule->GetPlayerControlComponent()) AimModule->TickModule(DeltaSeconds);
	if (!GetOwner()->HasAuthority() || !bInitialized) return;
	const auto* T = GetTransaction();
	if (!T || !T->IsCharacterAlive()) { Interrupt(); return; }
	if (State.Action == ELxCombatAction::Idle) { Basic->Continue(); return; }
	const double Now = GetWorld()->GetTimeSeconds();
	if (State.Action == ELxCombatAction::Draw)
	{
		if (auto* Pawn = Cast<APawn>(GetOwner()); Pawn && Pawn->GetController() != Ranged->Controller.Get()) Interrupt();
		return;
	}
	if (State.Action == ELxCombatAction::Guard)
	{
		if (!IsValid(Guard->Request.ShieldCollision)) FinishBody(true);
		return;
	}
	if (State.bWindow)
	{
		if (Melee->Request.SourceSkillUnitGroup) return;
		if (Melee->EndTime >= 0.00 && Now >= Melee->EndTime) Melee->Close(true);
		else Melee->Sweep();
	}
	// 播放中的动作由运动事件模块按实际片段结束。失去表现组件时沿用业务保护时间。
	if (State.Id.IsValid() && T->GetCurrentActionAnimationSignal().CastId == State.Id) return;
	const double Limit = State.Action == ELxCombatAction::Shot ? 0.35 : 4.00;
	if (Now - Started >= Limit) FinishBody(State.Action == ELxCombatAction::Weapon);
}
