#include "LxDriverSeatComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxCompanionComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Net/UnrealNetwork.h"

ULxDriverSeatComponent::ULxDriverSeatComponent()
{
	SetIsReplicatedByDefault(true);
	SetCanEverAffectNavigation(false);
	ArrowColor = FColor::Red;
	SetHiddenInGame(true);
}

void ULxDriverSeatComponent::BeginPlay()
{
	Super::BeginPlay();
	// 一个对象只允许一个驾驶位，避免多个玩家同时写入运动。
	if (GetOwner()->FindComponentByClass<ULxDriverSeatComponent>() == this)
		Range = ULxPlayerInteractionProbeComponent::CreatePassiveRange(this, InteractionRadiusMeters);
}

void ULxDriverSeatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner()->HasAuthority() && Driver)
	{
		if (auto* Companion = Driver->FindComponentByClass<ULxCompanionComponent>())
			Companion->ForceDismount();
	}
	if (IsValid(Range)) Range->DestroyComponent();
	Super::EndPlay(Reason);
}

void ULxDriverSeatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxDriverSeatComponent, Driver);
}

bool ULxDriverSeatComponent::IsUsable() const
{
	auto* Target = GetOwner();
	if (!IsValid(Target) || !IsRegistered() || !Target->GetRootComponent()
		|| Target->GetRootComponent()->Mobility != EComponentMobility::Movable) return false;
	if (auto* Pawn = Cast<APawn>(Target); Pawn && (Pawn->IsPlayerControlled() || Cast<APlayerController>(Pawn->GetController()))) return false;
	if (auto* Character = Cast<ALxBaseCharacter>(Target))
	{
		if (auto* Attributes = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>(); Attributes && !Attributes->IsCharacterAlive()) return false;
		// 部分 AI 等行为树处理死亡，此时先解除驾驶，树才能继续执行。
		if (auto* AI = Cast<ALxAICharacter>(Target); AI && AI->GetCurrentHealthRatio() <= 0.00f) return false;
	}
	return true;
}

bool ULxDriverSeatComponent::CanDrive(ACharacter* Rider) const
{
	const auto* Player = Cast<ALxPlayerCharacter>(Rider);
	if (!IsValid(Player) || !Cast<APlayerController>(Player->GetController()) || Driver || !IsUsable()
		|| Player->GetWorld() != GetWorld() || GetOwner() == Player || GetOwner()->IsAttachedTo(Player)
		|| Player->GetAttachParentActor() || Player->GetCompanionComponent()->IsDriving()) return false;
	const auto* Transaction = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Transaction || Transaction->IsResting() || !Player->GetCharacterMovement()->IsMovingOnGround()
		|| !Transaction->IsCharacterAlive()) return false;
	// 入队期间仅队长可以驾驶，离队的可招募队友也不会被直接接管。
	if (const auto* Ally = Cast<ALxAICharacter>(GetOwner()); Ally &&
		(Ally->GetPartyLeader() || Ally->IsSummonedCompanion() || Ally->bRecruitable) && Ally->GetPartyLeader() != Player) return false;
	// 联机只接管主机和客户端都能引用的目标。
	if (GetNetMode() != NM_Standalone && (!GetOwner()->GetIsReplicated() || !GetOwner()->IsReplicatingMovement())) return false;
	if (const auto* Root = Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());
		!bCustomMovement && Root && Root->IsSimulatingPhysics()) return false;
	return ULxPlayerInteractionProbeComponent::IsInPassiveRange(Range, Rider);
}

void ULxDriverSeatComponent::Acquire(ACharacter* Rider)
{
	GetOwner()->FlushNetDormancy();
	Driver = Rider;
	PausedAI.Pause(GetOwner());
	if (auto* Character = Cast<ACharacter>(GetOwner()); Character && !bCustomMovement)
	{
		auto* Move = Character->GetCharacterMovement();
		bWasRunningWithoutController = Move->bRunPhysicsWithNoController;
		bWasOrienting = Move->bOrientRotationToMovement;
		bWasUsingDesiredRotation = Move->bUseControllerDesiredRotation;
		bWasStationary = !Character->GetController() && Move->MovementMode == MOVE_None;
		Move->bRunPhysicsWithNoController = true;
		Move->bUseControllerDesiredRotation = false;
		Move->bOrientRotationToMovement = bAnimal;
		if (bWasStationary) Move->SetMovementMode(MOVE_Walking);
		Move->StopMovementKeepPathing();
		Character->ConsumeMovementInputVector();
		Move->AddTickPrerequisiteComponent(Rider->FindComponentByClass<ULxCompanionComponent>());
	}
	GetOwner()->ForceNetUpdate();
}

void ULxDriverSeatComponent::Release()
{
	if (bCustomMovement) OnVehicleInput.Broadcast(FVector2D::ZeroVector, 0.00f);
	else if (auto* Character = Cast<ACharacter>(GetOwner()))
	{
		auto* Move = Character->GetCharacterMovement();
		Move->RemoveTickPrerequisiteComponent(Driver->FindComponentByClass<ULxCompanionComponent>());
		Move->StopMovementKeepPathing();
		Character->ConsumeMovementInputVector();
		Move->bRunPhysicsWithNoController = bWasRunningWithoutController;
		Move->bOrientRotationToMovement = bWasOrienting;
		Move->bUseControllerDesiredRotation = bWasUsingDesiredRotation;
		if (bWasStationary && !Character->GetController()) Move->DisableMovement();
	}
	Driver = nullptr;
	PausedAI.Resume();
	GetOwner()->ForceNetUpdate();
}

void ULxDriverSeatComponent::Drive(FVector2D Input, float ViewYaw, float DeltaSeconds)
{
	auto* Target = GetOwner();
	PausedAI.Pause(Target);
	if (bCustomMovement)
	{
		OnVehicleInput.Broadcast(Input, ViewYaw);
		return;
	}
	if (Input.IsNearlyZero()) return;

	FVector Direction;
	if (bAnimal)
	{
		Direction = FRotator(0.00, ViewYaw, 0.00).RotateVector(FVector(Input.Y, Input.X, 0.00)).GetClampedToMaxSize(1.00);
		if (!Target->IsA<ACharacter>())
			Target->SetActorRotation(Direction.Rotation());
	}
	else
	{
		Target->AddActorWorldRotation(FRotator(0.00, Input.X * TurnRate * DeltaSeconds, 0.00));
		Direction = Target->GetActorForwardVector() * Input.Y;
	}
	if (auto* Character = Cast<ACharacter>(Target))
		Character->AddMovementInput(Direction.GetSafeNormal(), Direction.Size(), true);
	else
		Target->AddActorWorldOffset(Direction * (SpeedMetersPerSecond * 100.00 * DeltaSeconds), true);
}

bool ULxDriverSeatComponent::FindExit(ACharacter* Rider, FVector& OutLocation) const
{
	const auto* Capsule = Rider->GetCapsuleComponent();
	const FCollisionShape Shape = Capsule->GetCollisionShape();
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	FCollisionQueryParams Ground(SCENE_QUERY_STAT(LxDismount), false, Rider);
	FCollisionQueryParams Passage = Ground;
	Passage.AddIgnoredActor(GetOwner());

	const FVector Center = GetComponentLocation();
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const double Distance = ExitDistanceMeters * 100.00;
	for (double Angle : {90.00, -90.00, 135.00, -135.00, 45.00, -45.00, 180.00, 0.00})
	{
		const FVector Side = Center + FRotator(0.00, GetComponentRotation().Yaw + Angle, 0.00).Vector() * Distance;
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Side + FVector::UpVector * HalfHeight,
			Side - FVector::UpVector * (Distance + HalfHeight), FQuat::Identity, Channel, Shape, Ground, Responses)
			|| Hit.bStartPenetrating || Hit.GetActor() == GetOwner() || !Rider->GetCharacterMovement()->IsWalkable(Hit)) continue;
		const FVector Spot = Hit.Location + FVector::UpVector * 2.00;
		if (GetWorld()->OverlapBlockingTestByChannel(Spot, FQuat::Identity, Channel, Shape, Ground, Responses)
			|| GetWorld()->SweepTestByChannel(Center, Spot, FQuat::Identity, Channel,
				FCollisionShape::MakeSphere(Capsule->GetScaledCapsuleRadius()), Passage, Responses)) continue;
		OutLocation = Spot;
		return true;
	}
	return false;
}
