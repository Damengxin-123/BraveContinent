#include "LxCharacterLifecycleAttributeObject.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Components/CapsuleComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"

ULxCharacterLifecycleAttributeObject::ULxCharacterLifecycleAttributeObject()
{
	AliveStateTag = LxTag_CharacterState_Lifecycle_Alive;
	DeadStateTag = LxTag_CharacterState_Lifecycle_Dead;
}

void ULxCharacterLifecycleAttributeObject::InitializeSpecialAttributeObject(ULxCharacterAttributeComponent* InOwnerComponent)
{
	Super::InitializeSpecialAttributeObject(InOwnerComponent);
	if (ALxBaseCharacter* OwnerCharacter = GetCharacterOwner())
	{
		if (ULxCharacterAttributeComponent* AttributeComponent = OwnerCharacter->GetCharacterAttributeComponent())
		{
			AttributeComponent->OnTypedAttributeSnapshotChanged.RemoveAll(this);
			AttributeComponent->OnTypedAttributeSnapshotChanged.AddUObject(this, &ULxCharacterLifecycleAttributeObject::HandleCharacterAttributesChanged);
		}
	}
	EvaluateDeathFromCurrentAttributes();
}

void ULxCharacterLifecycleAttributeObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterLifecycleAttributeObject, DeathImpact);
	DOREPLIFETIME(ULxCharacterLifecycleAttributeObject, bMonsterCorpse);
	DOREPLIFETIME(ULxCharacterLifecycleAttributeObject, bIsAlive);
}

void ULxCharacterLifecycleAttributeObject::SetCharacterAliveState(const bool bInAlive)
{
	const bool bStateChanged = bIsAlive != bInAlive;
	if (bStateChanged && !bInAlive && GetCharacterOwner())
	{
		DeathImpact.TravelVelocity = GetCharacterOwner()->GetVelocity();
		const ALxAICharacter* AI = Cast<ALxAICharacter>(GetCharacterOwner());
		bMonsterCorpse = AI && AI->UsesMonsterDeath();
	}
	if (bInAlive) DeathImpact = FLxDeathImpact();
	bIsAlive = bInAlive;
	ApplyLifecycleState(bIsAlive);
	if (bStateChanged && OwnerComponent != nullptr)
	{
		OwnerComponent->HandleLifecycleAttributeChanged(bIsAlive);
	}
}

void ULxCharacterLifecycleAttributeObject::OnRep_IsAlive()
{
	ApplyLifecycleState(bIsAlive);
	if (OwnerComponent != nullptr)
	{
		OwnerComponent->HandleLifecycleAttributeChanged(bIsAlive);
	}
}

void ULxCharacterLifecycleAttributeObject::DeinitializeSpecialAttributeObject()
{
	if (ALxBaseCharacter* OwnerCharacter = GetCharacterOwner())
	{
		if (ULxCharacterAttributeComponent* AttributeComponent = OwnerCharacter->GetCharacterAttributeComponent())
		{
			AttributeComponent->OnTypedAttributeSnapshotChanged.RemoveAll(this);
		}
	}
	Super::DeinitializeSpecialAttributeObject();
}

void ULxCharacterLifecycleAttributeObject::ApplyLifecycleState(const bool bInAlive)
{
	ALxBaseCharacter* OwnerCharacter = GetCharacterOwner();
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	// 死亡物理记录碰撞设置前先脱离驾驶位，避免复活后沿用驾驶期间的碰撞状态。
	const auto* Player = Cast<ALxPlayerCharacter>(OwnerCharacter);
	if (!bInAlive && Player && Player->HasAuthority())
	{
		Player->GetCompanionComponent()->ForceDismount();
		Player->GetCompanionComponent()->ClearParty();
	}
	SetDeathPhysics(!bInAlive);
	if (bDisableMovementWhenDead)
	{
		if (AController* Controller = OwnerCharacter->GetController())
		{
			Controller->SetIgnoreMoveInput(!bInAlive);
		}

		if (UCharacterMovementComponent* MovementComponent = OwnerCharacter->GetCharacterMovement())
		{
			if (bInAlive && MovementComponent->MovementMode == MOVE_None
				&& !(Player && Player->GetCompanionComponent()->IsDriving()))
			{
				MovementComponent->SetMovementMode(MOVE_Walking);
			}
			else if (!bInAlive)
			{
				MovementComponent->StopMovementImmediately();
				MovementComponent->DisableMovement();
			}
		}
	}

	if (bInAlive)
	{
		if (bMonsterCorpse && bDeathSequenceStarted)
		{
			if (ALxAICharacter* AI = Cast<ALxAICharacter>(OwnerCharacter)) AI->SetMonsterInfoVisible(true);
		}
		bDeathSequenceStarted = false;
		if (OwnerCharacter->HasAuthority())
		{
			OwnerCharacter->SetLifeSpan(0.0f);
		}
		return;
	}

	StartDeathSequence();
}

void ULxCharacterLifecycleAttributeObject::HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot)
{
	EvaluateDeathFromAttributeSnapshot(AttributeSnapshot);
}

void ULxCharacterLifecycleAttributeObject::EvaluateDeathFromAttributeSnapshot(const FLxTypedAttributeSnapshot& AttributeSnapshot) const
{
	ALxBaseCharacter* OwnerCharacter = GetCharacterOwner();
	const ALxAICharacter* AICharacter = Cast<ALxAICharacter>(OwnerCharacter);
	if (OwnerCharacter == nullptr || !OwnerCharacter->HasAuthority() || OwnerComponent == nullptr || !bIsAlive
		|| bDeferDeathForAI || (AICharacter && AICharacter->ShouldDeferDeathToBehaviorTree()))
	{
		return;
	}

	for (const FLxResourceAttributeData& ResourceAttribute : AttributeSnapshot.ResourceAttributes)
	{
		if (ResourceAttribute.AttributeIDTag == LxTag_Attribute_Resource_Health && ResourceAttribute.Value <= 0.0f)
		{
			OwnerComponent->SetCharacterDead();
			return;
		}
	}
}

void ULxCharacterLifecycleAttributeObject::EvaluateDeathFromCurrentAttributes() const
{
	const ALxBaseCharacter* OwnerCharacter = GetCharacterOwner();
	const ULxCharacterAttributeComponent* AttributeComponent = OwnerCharacter != nullptr
		? OwnerCharacter->GetCharacterAttributeComponent()
		: nullptr;
	const ULxCharacterBaseAttributeSet* AttributeSet = AttributeComponent != nullptr
		? AttributeComponent->GetRuntimeAttributeSet()
		: nullptr;
	if (AttributeSet == nullptr)
	{
		return;
	}

	FLxResourceAttributeData HealthAttribute;
	if (AttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Health, HealthAttribute))
	{
		FLxTypedAttributeSnapshot AttributeSnapshot;
		AttributeSnapshot.ResourceAttributes.Add(HealthAttribute);
		EvaluateDeathFromAttributeSnapshot(AttributeSnapshot);
	}
}

void ULxCharacterLifecycleAttributeObject::SetDeathPhysics(bool bEnable)
{
	auto* Owner = GetCharacterOwner();
	if (bEnable == bRagdollActive || !Owner) return;
	auto* Mesh = Owner->GetMesh();
	auto* Capsule = Owner->GetCapsuleComponent();
	if (!Mesh || !Capsule) return;
	if (!bEnable)
	{
		Mesh->SetAllBodiesSimulatePhysics(false);
		Mesh->SetSimulatePhysics(false);
		Mesh->SetAllBodiesPhysicsBlendWeight(0.0f);
		Mesh->SetCollisionProfileName(MeshProfile);
		Mesh->SetCollisionObjectType(MeshObjectType);
		Mesh->SetCollisionResponseToChannels(MeshResponses);
		Mesh->SetCollisionEnabled(MeshCollision);
		Capsule->SetCollisionEnabled(CapsuleCollision);
		Mesh->AttachToComponent(MeshParent.IsValid() ? MeshParent.Get() : Capsule,
			FAttachmentTransformRules::KeepRelativeTransform, MeshSocket);
		Mesh->SetRelativeTransform(MeshRelative, false, nullptr, ETeleportType::TeleportPhysics);
		bRagdollActive = false;
		return;
	}
	const auto* Process = Owner->GetCharacterAnimationProcessComponent();
	const auto* Set = Process ? Process->GetActiveMotionSet() : nullptr;
	const UPhysicsAsset* Physics = Mesh->GetPhysicsAsset();
	if (!Physics || (!bMonsterCorpse && (!Set || !Set->bDeathPhysics))) return;
	FName PhysicsRoot = Set ? Set->PelvisBone : NAME_None;
	if (Physics->FindBodyIndex(PhysicsRoot) == INDEX_NONE)
	{
		// 非人形怪物可以按自己的物理资源倒地，无需与人形共享骨盆命名。
		if (!bMonsterCorpse || Physics->SkeletalBodySetups.IsEmpty() || !Physics->SkeletalBodySetups[0]) return;
		PhysicsRoot = Physics->SkeletalBodySetups[0]->BoneName;
	}
	MeshRelative = Mesh->GetRelativeTransform();
	MeshParent = Mesh->GetAttachParent();
	MeshSocket = Mesh->GetAttachSocketName();
	MeshProfile = Mesh->GetCollisionProfileName();
	MeshObjectType = Mesh->GetCollisionObjectType();
	MeshResponses = Mesh->GetCollisionResponseToChannels();
	MeshCollision = Mesh->GetCollisionEnabled();
	CapsuleCollision = Capsule->GetCollisionEnabled();
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (bMonsterCorpse) Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Mesh->SetAllBodiesSimulatePhysics(true);
	Mesh->SetSimulatePhysics(true);
	Mesh->SetAllBodiesPhysicsBlendWeight(1.0f);
	Mesh->SetAllPhysicsLinearVelocity(DeathImpact.TravelVelocity);
	Mesh->WakeAllRigidBodies();
	bRagdollActive = true;

	FName Bone = DeathImpact.Bone;
	FVector Point = DeathImpact.Point;
	if (!Bone.IsNone() && !Mesh->GetBodyInstance(Bone)) Bone = NAME_None;
	if (DeathImpact.bHasPoint && Bone.IsNone())
	{
		FVector Normal, Closest;
		float Distance;
		if (Mesh->K2_GetClosestPointOnPhysicsAsset(Point, Closest, Normal, Bone, Distance)) Point = Closest;
	}
	if (Bone.IsNone() || !Mesh->GetBodyInstance(Bone)) Bone = PhysicsRoot;
	if (FBodyInstance* Body = Mesh->GetBodyInstance(Bone))
	{
		if (!DeathImpact.bHasPoint) Point = Body->GetCOMPosition();
		const float ImpactSpeedMeters = Set ? Set->ImpactSpeed : 1.00f;
		Mesh->AddImpulseAtLocation(DeathImpact.Direction.GetSafeNormal() * ImpactSpeedMeters * 100.00f * Body->GetBodyMass(), Point, Bone);
	}
}

void ULxCharacterLifecycleAttributeObject::StartDeathSequence()
{
	if (bDeathSequenceStarted)
	{
		return;
	}
	bDeathSequenceStarted = true;

	ALxBaseCharacter* OwnerCharacter = GetCharacterOwner();
	if (OwnerCharacter == nullptr)
	{
		return;
	}
	OwnerCharacter->SetCharacterState(ELxCharacterState::Dead);

	if (bMonsterCorpse)
	{
		if (ALxAICharacter* Monster = Cast<ALxAICharacter>(OwnerCharacter))
		{
			Monster->HandleMonsterDeath();
			if (Monster->HasAuthority()) Monster->SetLifeSpan(Monster->GetCorpseLifetimeSeconds());
		}
		if (bRagdollActive) return;
	}

	if (ULxCharacterBehaviorControlComponent* BehaviorControlComponent =
		OwnerCharacter->GetCharacterBehaviorControlComponent(); BehaviorControlComponent && !bRagdollActive)
	{
		FLxCharacterMotionSignal DeathMotionSignal;
		DeathMotionSignal.MotionType = DeathAnimationType;
		DeathMotionSignal.MotionSpeed = 1.0f;
		DeathMotionSignal.bLoop = false;
		BehaviorControlComponent->SendActionAnimationMotionSignal(DeathMotionSignal);
	}

	if (OwnerCharacter->HasAuthority() && Cast<ALxPlayerController>(OwnerCharacter->GetController()))
	{
		if (auto* Mode = OwnerCharacter->GetWorld()->GetAuthGameMode<ALxARPGGameMode>())
		{
			Mode->HandlePlayerDeath(OwnerCharacter->GetController());
			return;
		}
	}
	if (!bMonsterCorpse && bDestroyCharacterWhenDead && OwnerCharacter->HasAuthority())
	{
		if (DeathDestroyDelay <= 0.0f)
		{
			OwnerCharacter->Destroy();
		}
		else
		{
			OwnerCharacter->SetLifeSpan(DeathDestroyDelay);
		}
	}
}
