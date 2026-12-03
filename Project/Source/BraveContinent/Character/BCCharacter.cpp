#include "Character/BCCharacter.h"
#include "LxARPG/LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "CharacterSystem/BCAttributeSet.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "CharacterSystem/BCCharacterInteractionComponent.h"
#include "Character/BCLocomotionComponent.h"
#include "Character/BCCharacterDefinition.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

ABCCharacter::ABCCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	GetCapsuleComponent()->InitCapsuleSize(0.42f * 100.00f, 0.96f * 100.00f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.00f, 540.00f, 0.00f);
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxStepHeight = 0.45f * 100.00f;
	GetMesh()->SetRelativeLocation(FVector(0.00f, 0.00f, -0.96f * 100.00f));
	GetMesh()->SetRelativeRotation(FRotator(0.00f, -90.00f, 0.00f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Content = CreateDefaultSubobject<UBCCharacterContentComponent>(TEXT("Content"));
	Effects = CreateDefaultSubobject<UBCCharacterEffectComponent>(TEXT("Effects"));
	Attack = CreateDefaultSubobject<UBCCharacterAttackComponent>(TEXT("Attack"));
	Interaction = CreateDefaultSubobject<UBCCharacterInteractionComponent>(TEXT("Interaction"));
	Locomotion = CreateDefaultSubobject<UBCLocomotionComponent>(TEXT("Locomotion"));
	CreateDefaultSubobject<ULxGameplayAudioComponent>(TEXT("角色音效组件"));
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->TargetArmLength = 4.00f * 100.00f;
	CameraBoom->SocketOffset = FVector(0.00f, 0.00f, 0.50f * 100.00f);
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	DefinitionAsset = TSoftObjectPtr<UBCCharacterDefinition>(FSoftObjectPath(TEXT("/Game/开发测试/早期原型/基础框架/配置/默认角色.默认角色")));
}

void ABCCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (!RuntimeDefinition) RuntimeDefinition = DefinitionAsset.LoadSynchronous();
	if (!RuntimeDefinition)
	{
		UE_LOG(LogTemp, Warning, TEXT("角色基础配置缺失，使用原生默认参数。"));
		RuntimeDefinition = NewObject<UBCCharacterDefinition>(this);
	}
	InitializeMechanics(RuntimeDefinition);
	CameraBoom->TargetArmLength = FMath::Clamp(RuntimeDefinition->CameraDistance, 2.00f, 7.00f) * 100.00f;
	if (USkeletalMesh* MeshAsset = RuntimeDefinition->CharacterMesh.LoadSynchronous()) GetMesh()->SetSkeletalMesh(MeshAsset);
	if (UClass* AnimClass = RuntimeDefinition->AnimationClass.LoadSynchronous()) GetMesh()->SetAnimInstanceClass(AnimClass);
	StartTransform = GetActorTransform();
	OnSnapshotChanged.Broadcast(GetSnapshot());
}

void ABCCharacter::InitializeMechanics(UBCCharacterDefinition* InDefinition)
{
	if (bMechanicsInitialized || !InDefinition) return;
	RuntimeDefinition = InDefinition;
	Content->Initialize(InDefinition);
	Effects->Initialize(Content);
	Attack->Initialize(this);
	Locomotion->Initialize(this, InDefinition);
	bMechanicsInitialized = true;
	ContentChangedHandle = Content->OnChanged.AddUObject(this, &ABCCharacter::HandleContentChanged);
	if (!InDefinition->DefaultEntries.IsEmpty())
	{
		FBCEffectPackage Package;
		Package.Entries = InDefinition->DefaultEntries;
		const FBCOperationResult Result = Effects->ApplyPackage(Package, Effects->MakeSource(EBCSourceKind::Default, TEXT("角色默认词条"), this));
		if (!Result.bSuccess) UE_LOG(LogTemp, Error, TEXT("默认词条初始化失败：%s"), *Result.Message.ToString());
	}
	if (!InDefinition->InitialEntries.IsEmpty())
	{
		FBCEffectPackage Package;
		Package.Policy = EBCApplyPolicy::Instant;
		Package.Entries = InDefinition->InitialEntries;
		const FBCOperationResult Result = Effects->ApplyPackage(Package, Effects->MakeSource(EBCSourceKind::Default, TEXT("角色初始内容"), this));
		if (!Result.bSuccess) UE_LOG(LogTemp, Error, TEXT("初始内容初始化失败：%s"), *Result.Message.ToString());
	}
	GetAttributes()->ResetResources();
}

UBCAttributeSet* ABCCharacter::GetAttributes() const { return Content->GetAttributes(); }

bool ABCCharacter::IsHostileTo(const ABCCharacter* Other) const
{
	return Other && Other != this && TeamId >= 0 && Other->TeamId >= 0 && TeamId != Other->TeamId;
}

void ABCCharacter::HandleContentChanged()
{
	const bool bDead = !Content->IsAlive();
	Attack->ValidateCurrentCast();
	if (bDead)
	{
		Locomotion->ReleaseInput();
		Interaction->CancelInteraction();
		GetCharacterMovement()->DisableMovement();
	}
	else if (bWasDead) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	bWasDead = bDead;
}

void ABCCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetActorLocation().Z < StartTransform.GetLocation().Z - 20.00f * 100.00f) ReturnToStart();
	SnapshotElapsed += DeltaSeconds;
	if (SnapshotElapsed >= 0.10f)
	{
		SnapshotElapsed = FMath::Fmod(SnapshotElapsed, 0.10f);
		OnSnapshotChanged.Broadcast(GetSnapshot());
	}
}

void ABCCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Locomotion->ReleaseInput();
	Attack->CancelCast();
	Content->OnChanged.Remove(ContentChangedHandle);
	OnSnapshotChanged.Clear();
	Super::EndPlay(EndPlayReason);
}

FBCCharacterSnapshot ABCCharacter::GetSnapshot() const
{
	FBCCharacterSnapshot Snapshot;
	GetAttributes()->FillSnapshot(Snapshot);
	Locomotion->FillSnapshot(Snapshot);
	Snapshot.bAlive = Content->IsAlive();
	Snapshot.ContentText = Content->Describe();
	Snapshot.CombatText = Attack->Describe();
	Snapshot.InteractionText = Interaction->GetPrompt();
	return Snapshot;
}

void ABCCharacter::ZoomCamera(float Steps)
{
	if (!FMath::IsFinite(Steps)) return;
	const float Distance = CameraBoom->TargetArmLength / 100.00f;
	CameraBoom->TargetArmLength = FMath::Clamp(Distance - Steps * 0.40f, 2.00f, 7.00f) * 100.00f;
}

void ABCCharacter::ReturnToStart()
{
	Locomotion->ReleaseInput();
	Attack->CancelCast();
	Interaction->CancelInteraction();
	GetCharacterMovement()->StopMovementImmediately();
	SetActorTransform(StartTransform, false, nullptr, ETeleportType::TeleportPhysics);
	GetAttributes()->ResetResources();
	OnSnapshotChanged.Broadcast(GetSnapshot());
}
