#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxCompanionComponent.h"
#include "LxCompanionCombat.h"
#include "LxDriverSeatComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"
#include "TimerManager.h"

namespace
{
	/** 玩家手动驾驶的角色不能同时接受另一套控制指令。 */
	bool HasDriver(const ALxAICharacter* Character)
	{
		const auto* Seat = Character->FindComponentByClass<ULxDriverSeatComponent>();
		return Seat && Seat->GetDriver();
	}

	/** 检查技能终点或交互对象之间有无实体遮挡。 */
	bool HasClearPath(const AActor* From, const FVector& To, const AActor* Ignore)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(LxPartySight), false, From);
		if (Ignore) Params.AddIgnoredActor(Ignore);
		return !From->GetWorld()->LineTraceTestByChannel(From->GetActorLocation(), To, ECC_Visibility, Params);
	}

	/** 优先在布娃娃所在位置复活，尸体边缘被占用时检查其四周。 */
	bool FindReviveSpot(const ALxPlayerCharacter* Player, const ALxAICharacter* Body, FVector& Spot)
	{
		const auto* Capsule = Body->GetCapsuleComponent();
		const FVector Center = Body->GetCompanionTargetLocation();
		const double Height = Capsule->GetScaledCapsuleHalfHeight();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(LxReviveSpot), false, Body);
		// 布娃娃状态下胶囊可能已停用，使用普通角色的阻挡通道。
		const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
		for (int32 Index = -1; Index < 8; ++Index)
		{
			const FVector Side = Index < 0 ? Center : Center + FRotator(0.00, Index * 45.00, 0.00).Vector() * (Radius + 50.00);
			FHitResult Hit;
			if (!Body->GetWorld()->SweepSingleByChannel(Hit, Side + FVector::UpVector * (Height + 15.00),
				Side - FVector::UpVector * Height, FQuat::Identity, ECC_Pawn, Capsule->GetCollisionShape(), Params, Responses)
				|| Hit.bStartPenetrating || Cast<APawn>(Hit.GetActor()) || !Body->GetCharacterMovement()->IsWalkable(Hit)) continue;
			Spot = Hit.Location + FVector::UpVector * 2.00;
			if (HasClearPath(Player, Spot, Body) && !Body->GetWorld()->LineTraceTestByChannel(Center, Spot, ECC_Visibility, Params))
				return true;
		}
		return false;
	}

	/** 从角色周围找可容纳召唤物胶囊的地面，不在墙后或重叠的位置强制生成。 */
	bool FindSummonSpot(const ALxPlayerCharacter* Player, const ALxAICharacter* Prototype, FVector& Spot)
	{
		const auto* Capsule = Prototype->GetCapsuleComponent();
		const double Height = Capsule->GetScaledCapsuleHalfHeight();
		const double Distance = Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + Capsule->GetScaledCapsuleRadius() + 65.00;
		const FCollisionShape Shape = Capsule->GetCollisionShape();
		const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(LxSummonSpot), false, Player);
		for (double Yaw : {45.00, -45.00, 90.00, -90.00, 135.00, -135.00, 0.00, 180.00})
		{
			const FVector Side = Player->GetActorLocation() + FRotator(0.00, Player->GetActorRotation().Yaw + Yaw, 0.00).Vector() * Distance;
			FHitResult Ground;
			if (!Player->GetWorld()->SweepSingleByChannel(Ground, Side + FVector::UpVector * Height,
				Side - FVector::UpVector * 300.00, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Params, Responses)
				|| Ground.bStartPenetrating || Cast<APawn>(Ground.GetActor()) || !Prototype->GetCharacterMovement()->IsWalkable(Ground)) continue;
			Spot = Ground.Location + FVector::UpVector * 2.00;
			if (HasClearPath(Player, Spot, nullptr)) return true;
		}
		return false;
	}
}

ALxPlayerCharacter* ALxAICharacter::GetPartyLeader() const
{
	return PartyLeader;
}

USphereComponent* ALxAICharacter::GetPartyRange() const
{
	return PartyRange;
}

void ALxAICharacter::RefreshPartyRange()
{
	if ((!bRecruitable || bSummonedCompanion) && !PartyLeader)
	{
		if (PartyRange) PartyRange->DestroyComponent();
		PartyRange = nullptr;
	}
	else if (!PartyRange)
	{
		PartyRange = ULxPlayerInteractionProbeComponent::CreatePassiveRange(GetRootComponent(), 2.00f);
	}
}

void ALxAICharacter::MulticastCompanionBlast_Implementation(FVector Location, float RadiusMeters)
{
	if (GetNetMode() != NM_DedicatedServer) OnCompanionBlast(Location, RadiusMeters);
}

ALxPlayerCharacter* ULxCompanionComponent::GetActiveLeader() const
{
	auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	return !bClearingParty && IsValid(Player) && Cast<APlayerController>(Player->GetController())
		&& Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive() ? Player : nullptr;
}

const FLxCompanionMember* ULxCompanionComponent::FindMember(const ALxAICharacter* Character) const
{
	return Character ? Members.FindByPredicate([Character](const auto& M) { return M.Character == Character; }) : nullptr;
}

FVector ULxCompanionComponent::GetGuardPosition(const ALxAICharacter* Character, float DistanceMeters) const
{
	int32 Slot = 0;
	int32 Count = 0;
	for (const auto& Member : Members)
	{
		if (Member.Kind != ELxCompanionKind::Summon || Member.Order != ELxSummonOrder::Guard) continue;
		if (Member.Character == Character) Slot = Count;
		++Count;
	}
	const double Angle = 2.00 * UE_PI * Slot / FMath::Max(Count, 1);
	return GetOwner()->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.00) * (DistanceMeters * 100.00);
}

ALxAICharacter* ULxCompanionComponent::GetSelectedSummon() const
{
	return SelectedSummon;
}

bool ULxCompanionComponent::HasRoom(ELxCompanionKind Kind) const
{
	int32 Available = Kind == ELxCompanionKind::Summon ? MaxSummons : MaxTeammates;
	for (const auto& Member : Members)
		if (Member.Kind == Kind) --Available;
	return Available > 0;
}

bool ULxCompanionComponent::CanInteractWith(const ALxAICharacter* Character) const
{
	const auto* Player = GetActiveLeader();
	if (!Player || IsDriving() || !IsValid(Character) || Character->GetWorld() != GetWorld()
		|| !Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive() || HasDriver(Character)) return false;
	if (Character->GetPartyLeader())
	{
		const auto* Member = FindMember(Character);
		if (Character->GetPartyLeader() != Player || !Member || Member->Kind != ELxCompanionKind::Teammate) return false;
	}
	else if (!Character->bRecruitable || Character->IsSummonedCompanion() || !HasRoom(ELxCompanionKind::Teammate)
		|| Character->GetCurrentHealthRatio() <= 0.00f || Character->IsPlayerControlled()) return false;

	return ULxPlayerInteractionProbeComponent::IsInPassiveRange(Character->GetPartyRange(), Player)
		&& HasClearPath(Player, Character->GetActorLocation(), Character);
}

bool ULxCompanionComponent::RequestPartyAction(ALxAICharacter* Character, ELxPartyInteraction Action)
{
	auto* Player = GetActiveLeader();
	if (!Player || !IsValid(Character) || Character->GetWorld() != GetWorld()) return false;
	if (Action == ELxPartyInteraction::Recruit)
	{
		if (Character->GetPartyLeader() || !CanInteractWith(Character)) return false;
	}
	else
	{
		const auto* Member = FindMember(Character);
		if (!Member || Character->GetPartyLeader() != Player) return false;
		if (Member->Kind == ELxCompanionKind::Teammate ? Action != ELxPartyInteraction::Leave
			: (Action != ELxPartyInteraction::Select && Action != ELxPartyInteraction::Dismiss)) return false;
	}
	if (!Player->HasAuthority())
	{
		if (!Player->IsLocallyControlled()) return false;
		ServerPartyAction(Character, Action);
		return true;
	}
	if (Action == ELxPartyInteraction::Recruit) return AddTeammate(Character);
	if (Action == ELxPartyInteraction::Select)
	{
		SelectedSummon = Character;
		OnRep_Party();
	}
	else
	{
		RemoveMember(Character);
		if (Action == ELxPartyInteraction::Dismiss) Character->Destroy();
	}
	return true;
}

void ULxCompanionComponent::ServerPartyAction_Implementation(ALxAICharacter* Character, ELxPartyInteraction Action)
{
	RequestPartyAction(Character, Action);
}

bool ULxCompanionComponent::AddTeammate(ALxAICharacter* Character)
{
	return IsValid(Character) && !Character->IsSummonedCompanion() && Join(Character, ELxCompanionKind::Teammate);
}

ALxAICharacter* ULxCompanionComponent::Summon(TSubclassOf<ALxAICharacter> CharacterClass, float LifetimeSeconds, ULxSummonBehaviorTree* Tree)
{
	auto* Player = GetActiveLeader();
	if (!Player || !Player->HasAuthority() || !HasRoom(ELxCompanionKind::Summon) || !CharacterClass
		|| CharacterClass->HasAnyClassFlags(CLASS_Abstract) || !FMath::IsFinite(LifetimeSeconds) || LifetimeSeconds < 0.00f) return nullptr;
	const auto* Prototype = CharacterClass.GetDefaultObject();
	if (Prototype->AutoPossessPlayer != EAutoReceiveInput::Disabled) return nullptr;
	FVector Spot;
	if (!FindSummonSpot(Player, Prototype, Spot)) return nullptr;
	const FTransform Spawn(FRotator(0.00, Player->GetActorRotation().Yaw, 0.00), Spot);
	auto* Ally = GetWorld()->SpawnActorDeferred<ALxAICharacter>(CharacterClass, Spawn, nullptr, Player,
		ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding);
	if (!IsValid(Ally)) return nullptr;
	// 在 BeginPlay 和控制器接管前确定身份，避免先执行怪物 AI 或初始化掉落。
	Ally->bSummonedCompanion = true;
	Ally->SummonTreeOverride = Tree;
	Ally->FinishSpawning(Spawn);
	if (!IsValid(Ally)) return nullptr;
	if (!Join(Ally, ELxCompanionKind::Summon))
	{
		Ally->Destroy();
		return nullptr;
	}
	Ally->SetLifeSpan(LifetimeSeconds);
	return Ally;
}

bool ULxCompanionComponent::TameBeast(ALxAICharacter* Target, float RangeMeters)
{
	return ConvertWildTarget(Target, RangeMeters, false);
}

bool ULxCompanionComponent::RaiseMonster(ALxAICharacter* Target, float RangeMeters)
{
	return ConvertWildTarget(Target, RangeMeters, true);
}

bool ULxCompanionComponent::ConvertWildTarget(ALxAICharacter* Target, float RangeMeters, bool bRaise)
{
	const auto* Player = GetActiveLeader();
	if (!Player || !Player->HasAuthority() || !IsValid(Target) || Target->GetWorld() != GetWorld()
		|| !FMath::IsFinite(RangeMeters) || RangeMeters <= 0.00f
		|| !(bRaise ? Target->CanRaiseAsSummon() : Target->IsTameableBeast())) return false;
	const FGameplayTag Profession = FGameplayTag::RequestGameplayTag(
		bRaise ? TEXT("职业.战斗.召唤师.亡灵法师") : TEXT("职业.战斗.召唤师.驯兽师"));
	FLxProfessionRuntimeData Learned;
	const auto* Jobs = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const FGameplayTag BeastKing = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.召唤师.荒野兽王"), false);
	const bool bHasTaming = !bRaise && Jobs && BeastKing.IsValid() && Jobs->HasProfession(BeastKing);
	if (!Jobs || (!Jobs->GetProfessionRuntimeData(Profession, Learned) && !bHasTaming)) return false;
	const FVector Point = Target->GetCompanionTargetLocation();
	const float EffectiveRange = bRaise ? RangeMeters : RangeMeters * Player->GetWildSenseMultiplier();
	if (FVector::DistSquared(Player->GetActorLocation(), Point) > FMath::Square(EffectiveRange * 100.00)
		|| !HasClearPath(Player, Point, Target)) return false;
	return Join(Target, ELxCompanionKind::Summon);
}

bool ULxCompanionComponent::Join(ALxAICharacter* Character, ELxCompanionKind Kind)
{
	auto* Player = GetActiveLeader();
	if (!Player || !Player->HasAuthority() || !IsValid(Character) || Character->GetWorld() != GetWorld()
		|| Character->GetPartyLeader() || Character->IsPlayerControlled() || !HasRoom(Kind) || HasDriver(Character)
		|| (GetNetMode() != NM_Standalone && !Character->GetIsReplicated())) return false;
	auto* Attributes = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Attributes) return false;
	const bool bConvert = Kind == ELxCompanionKind::Summon && !Character->IsSummonedCompanion();
	const bool bRaise = bConvert && !Attributes->IsCharacterAlive();
	FLxResourceAttributeData Health;
	FVector Spot;
	if (bRaise)
	{
		if (!Attributes->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health) || Health.ValueLimit <= 0.00f
			|| !FindReviveSpot(Player, Character, Spot)) return false;
	}
	else if (!Attributes->IsCharacterAlive() || Character->GetCurrentHealthRatio() <= 0.00f) return false;
	if (!Character->GetController()) Character->SpawnDefaultController();
	auto* AI = Cast<ALxAIController>(Character->GetController());
	if (!AI || AI->IsUpdatingCharacterBehavior()) return false;

	// 在修改归属、刷怪点或尸体之前验证最终要运行的树。
	const ULxEventBehaviorTree* Tree = nullptr;
	if (Kind == ELxCompanionKind::Teammate)
		Tree = Character->TeammateTree ? Character->TeammateTree.Get() : GetDefault<ULxTeammateBehaviorTree>();
	else if (bConvert)
		Tree = Character->SummonTree ? Character->SummonTree.Get() : GetDefault<ULxSummonBehaviorTree>();
	else Tree = Character->GetCharacterBehaviorTree();
	FText Error;
	if (!Tree || !Tree->ValidateConfiguration(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("伙伴树无效：%s"), *Error.ToString());
		return false;
	}
	Character->FlushNetDormancy();
	if (bConvert)
	{
		Character->RememberSummonAttack();
		Character->bSummonedCompanion = true;
		// 保留原实例，脱离野外数量统计，后续死亡不能再次结算怪物奖励或复活。
		Character->SetSpawnPoint(nullptr);
		if (auto* Casting = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Casting->CancelManagedCast();
		if (bRaise)
		{
			Character->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			Attributes->SetCharacterAlive();
			Attributes->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, Health.ValueLimit}});
			Character->SetCharacterState(ELxCharacterState::Idle);
		}
	}
	Character->PartyLeader = Player;
	auto& Member = Members.AddDefaulted_GetRef();
	Member.Character = Character;
	Member.Kind = Kind;
	Member.OrderId = ++LastOrderId;
	if (Kind == ELxCompanionKind::Summon)
	{
		Member.Order = ELxSummonOrder::Follow;
		SelectedSummon = Character;
	}
	Character->OnEndPlay.AddUniqueDynamic(this, &ThisClass::OnMemberEndPlay);
	Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->OnLifeEvent.AddUObject(this, &ThisClass::OnMemberLife, Character);
	Character->RefreshPartyRange();
	AI->ReloadCharacterBehavior();
	Character->ForceNetUpdate();
	OnRep_Party();
	return FindMember(Character) != nullptr;
}

void ULxCompanionComponent::RemoveMember(ALxAICharacter* Character, bool bEndingPlay)
{
	if (!FindMember(Character)) return;
	if (IsDriving() && State.Seat->GetOwner() == Character) ForceDismount();
	Members.RemoveAll([Character](const auto& M) { return M.Character == Character; });
	if (SelectedSummon == Character) SelectedSummon = nullptr;
	Character->OnEndPlay.RemoveDynamic(this, &ThisClass::OnMemberEndPlay);
	Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->OnLifeEvent.RemoveAll(this);
	Character->PartyLeader = nullptr;
	if (!bEndingPlay && IsValid(Character))
	{
		Character->RefreshPartyRange();
		if (auto* AI = Cast<ALxAIController>(Character->GetController()))
		{
			// 行为树自身完成自爆或死亡回调时，退出当前栈再重建运行实例。
			if (AI->IsUpdatingCharacterBehavior())
				GetWorld()->GetTimerManager().SetTimerForNextTick(AI, &ALxAIController::ReloadCharacterBehavior);
			else AI->ReloadCharacterBehavior();
		}
		Character->ForceNetUpdate();
	}
	OnRep_Party();
}

void ULxCompanionComponent::OnMemberEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	RemoveMember(Cast<ALxAICharacter>(Actor), true);
}

void ULxCompanionComponent::OnMemberLife(bool bAlive, FGameplayTag StateTag, ALxAICharacter* Character)
{
	if (bAlive || !FindMember(Character)) return;
	RemoveMember(Character);
	if (Character->IsSummonedCompanion()) Character->SetLifeSpan(2.00f);
}

void ULxCompanionComponent::ClearParty()
{
	if (!GetOwner()->HasAuthority() || bClearingParty || Members.IsEmpty()) return;
	TGuardValue<bool> Guard(bClearingParty, true);
	const auto Snapshot = Members;
	for (const auto& Member : Snapshot)
	{
		if (!Member.Character) continue;
		RemoveMember(Member.Character);
		if (Member.Kind == ELxCompanionKind::Summon) Member.Character->Destroy();
	}
}

void ULxCompanionComponent::OnRep_Party()
{
	if (GetOwner()->HasAuthority()) GetOwner()->ForceNetUpdate();
	if (auto* Interaction = CastChecked<ALxPlayerCharacter>(GetOwner())->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		Interaction->RefreshInteractionOptions();
	OnPartyChanged.Broadcast();
}

int32 ULxCompanionComponent::CommandSummons(ELxSummonOrder Order, ALxAICharacter* Summon,
	ALxBaseCharacter* Target, FVector Destination, bool bHasDestination)
{
	auto* Player = GetActiveLeader();
	if (!Player || !Player->HasAuthority() || Order > ELxSummonOrder::Detonate) return 0;
	// 兼容旧调用传入的瞄准目标；主动攻击由每只召唤物自行索敌。
	if (Order == ELxSummonOrder::Attack) Target = nullptr;
	const bool bAttack = Order == ELxSummonOrder::FightToDeath;
	const bool bBlast = Order == ELxSummonOrder::Detonate;
	if ((bAttack && !IsValid(Target)) || (Order == ELxSummonOrder::MoveTo && !bHasDestination)
		|| (Target && ((!bAttack && !bBlast) || bHasDestination))
		|| (bHasDestination && (Destination.ContainsNaN() || (!bBlast && Order != ELxSummonOrder::MoveTo)))) return 0;

	int32 Count = 0;
	for (auto& Member : Members)
	{
		auto* Ally = Member.Character.Get();
		if (Member.Kind != ELxCompanionKind::Summon || (Summon && Ally != Summon)
			|| !IsValid(Ally) || Ally->GetPartyLeader() != Player || HasDriver(Ally)
			|| !Ally->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive() || Ally->GetCurrentHealthRatio() <= 0.00f
			|| (Target && !FLxCompanionCombat::CanAttack(Ally, Target))) continue;
		switch (Order)
		{
		case ELxSummonOrder::Attack: Member.SummonState = ELxSummonState::Attack; break;
		case ELxSummonOrder::Guard: Member.SummonState = ELxSummonState::Guard; break;
		case ELxSummonOrder::Follow: Member.SummonState = ELxSummonState::Follow; break;
		default: break;
		}
		if (Member.Order == Order && (Order == ELxSummonOrder::Attack || Order == ELxSummonOrder::Guard))
		{
			++Count;
			continue;
		}
		Member.OrderId = ++LastOrderId;
		Member.Order = Order;
		Member.Target = Target;
		Member.bHasTarget = Target != nullptr;
		Member.bHasDestination = bHasDestination;
		Member.Destination = bHasDestination ? Destination : FVector::ZeroVector;
		++Count;
	}
	if (Count) OnRep_Party();
	return Count;
}

bool ULxCompanionComponent::IsAtDetonationPoint(const FLxCompanionMember& Member) const
{
	const auto* Ally = Member.Character.Get();
	if (!IsValid(Ally) || Member.Kind != ELxCompanionKind::Summon || Member.Order != ELxSummonOrder::Detonate) return false;
	const auto* Capsule = Ally->GetCapsuleComponent();
	const FVector From = Ally->GetActorLocation();
	if (Member.bHasTarget)
	{
		const auto* Target = Member.Target.Get();
		if (!FLxCompanionCombat::CanAttack(Ally, Target)) return false;
		const FVector To = Target->GetActorLocation();
		const double Reach = Capsule->GetScaledCapsuleRadius() + Target->GetCapsuleComponent()->GetScaledCapsuleRadius() + 50.00;
		return FVector::DistSquared2D(From, To) <= FMath::Square(Reach)
			&& FVector::DistSquared(From, To) <= FMath::Square(Ally->BlastRadiusMeters * 100.00)
			&& HasClearPath(Ally, To, Target);
	}
	if (!Member.bHasDestination) return true;
	const FVector To = Member.Destination;
	return FVector::DistSquared2D(From, To) <= FMath::Square(80.00)
		&& FMath::Abs(From.Z - To.Z) <= 2.00 * Capsule->GetScaledCapsuleHalfHeight()
		&& HasClearPath(Ally, To + FVector::UpVector * 2.00, nullptr);
}

void ULxCompanionComponent::FinishOrder(ALxAICharacter* Character, uint32 OrderId, bool bSuccess)
{
	if (!GetOwner()->HasAuthority() || !GetActiveLeader() || !IsValid(Character)
		|| Character->GetPartyLeader() != GetOwner() || HasDriver(Character)) return;
	auto* Member = Members.FindByPredicate([Character](const auto& M) { return M.Character == Character; });
	if (!Member || Member->Kind != ELxCompanionKind::Summon || Member->OrderId != OrderId) return;
	const ELxSummonOrder Order = Member->Order;
	if (Order == ELxSummonOrder::Follow || Order == ELxSummonOrder::Guard
		|| Order == ELxSummonOrder::Attack || Order == ELxSummonOrder::Stay) return;
	if (Order == ELxSummonOrder::Detonate)
		bSuccess = bSuccess && Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()
			&& Character->GetCurrentHealthRatio() > 0.00f && IsAtDetonationPoint(*Member);

	// 先消费指令，伤害与死亡回调可修改队伍，之后不再持有成员指针。
	Member->OrderId = ++LastOrderId;
	if (bSuccess && Order == ELxSummonOrder::MoveTo) Member->Order = ELxSummonOrder::Stay;
	else if (Member->SummonState == ELxSummonState::Attack) Member->Order = ELxSummonOrder::Attack;
	else if (Member->SummonState == ELxSummonState::Guard) Member->Order = ELxSummonOrder::Guard;
	else Member->Order = ELxSummonOrder::Follow;
	Member->Target = nullptr;
	Member->bHasTarget = Member->bHasDestination = false;
	Member->Destination = FVector::ZeroVector;
	if (bSuccess && Order == ELxSummonOrder::Detonate)
	{
		FLxCompanionCombat::Detonate(Character, Character->BlastRadiusMeters, Character->BlastDamage);
		if (IsValid(Character))
		{
			Character->MulticastCompanionBlast(Character->GetActorLocation(), Character->BlastRadiusMeters);
			Character->FindComponentByClass<ULxCharacterDataTransactionComponent>()->SetCharacterDead();
		}
	}
	else OnRep_Party();
	OnOrderFinished.Broadcast(Character, Order, bSuccess);
}
