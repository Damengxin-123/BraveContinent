#include "CharacterSystem/BCCrowdMonsterDisplay.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIBehaviorTreeAsset.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "LxARPG/LxSource/World/AISpawn/LxAISpawnPointActor.h"

namespace
{
	// 以两米滞回避免在边界附近频繁切换显示。
	constexpr double DisplayHysteresisM = 2.00;
	// 转为引擎厘米时使用的单位换算。
	constexpr double CmPerM = 100.00;
	// 路径巡逻和等待可以使用循环动作，独立动作保留正式蒙皮。
	bool CanUseLoopingDisplay(ALxAICharacter& Character)
	{
		const auto* Animation = Character.FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (!Animation || Animation->GetCurrentActionAnimationSignal().AnimationType != ELxCharacterMotionType::None)
		{
			return false;
		}
		const ALxAIController* Controller = Cast<ALxAIController>(Character.GetController());
		if (!Controller)
		{
			return Character.GetNetMode() == NM_Client;
		}
		const ELxAIBehaviorAction Action = Controller->GetCurrentBehaviorAction();
		return Action == ELxAIBehaviorAction::Wait || Action == ELxAIBehaviorAction::PointPatrol
			|| Action == ELxAIBehaviorAction::RoutePatrol || Action == ELxAIBehaviorAction::SpawnPointPatrol;
	}
}

ABCCrowdMonsterDisplay::ABCCrowdMonsterDisplay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	FarInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FarMonsters"));
	FarInstances->SetupAttachment(RootComponent);
	FarInstances->SetMobility(EComponentMobility::Movable);
	FarInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarInstances->SetNumCustomDataFloats(2);
}

void ABCCrowdMonsterDisplay::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(FarMesh && !SpawnPoints.IsEmpty() && GetNetMode() != NM_DedicatedServer);
	if (IsActorTickEnabled())
	{
		FarInstances->SetStaticMesh(FarMesh);
	}
}

void ABCCrowdMonsterDisplay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController() || !Player->GetPawn())
	{
		for (auto& Pair : Monsters)
		{
			RestoreMesh(Pair.Value);
		}
		return;
	}
	RefreshRemainingS -= DeltaSeconds;
	if (RefreshRemainingS <= 0.00f)
	{
		RefreshMonsters();
		RefreshRemainingS = 0.25f;
	}
	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const double EnterDistanceSq = FMath::Square((FarDistanceM + DisplayHysteresisM) * CmPerM);
	const double ExitDistanceSq = FMath::Square(FMath::Max(0.0, FarDistanceM - DisplayHysteresisM) * CmPerM);
	for (auto& Pair : Monsters)
	{
		ALxAICharacter* Character = Pair.Key.Get();
		FMonsterDisplay& Display = Pair.Value;
		USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
		const double DistanceSq = Character ? FVector::DistSquared(ViewLocation, Character->GetActorLocation()) : 0.0;
		const double ThresholdSq = Display.Instance.IsValid() ? ExitDistanceSq : EnterDistanceSq;
		if (Mesh && DistanceSq >= ThresholdSq && !Character->IsHidden() && !Mesh->IsSimulatingPhysics()
			&& Character->GetCurrentHealthRatio() > 0.00f && CanUseLoopingDisplay(*Character))
		{
			UpdateFarDisplay(*Character, *Mesh, Display);
		}
		else
		{
			RestoreMesh(Display);
		}
	}
}

void ABCCrowdMonsterDisplay::RefreshMonsters()
{
	// AI 控制器接管 Owner，远景表现使用单独同步的刷怪点归属。
	for (TActorIterator<ALxAICharacter> It(GetWorld()); It; ++It)
	{
		ALxAICharacter* Character = *It;
		const ALxAISpawnPointActor* Point = Character->GetSpawnPoint();
		if (Point && SpawnPoints.Contains(Point) && Character->GetCurrentHealthRatio() > 0.00f)
		{
			Monsters.FindOrAdd(Character);
		}
	}
	for (auto It = Monsters.CreateIterator(); It; ++It)
	{
		const ALxAICharacter* Character = It.Key().Get();
		if (!Character || Character->GetCurrentHealthRatio() <= 0.00f
			|| !SpawnPoints.Contains(Character->GetSpawnPoint()))
		{
			RestoreMesh(It.Value());
			It.RemoveCurrent();
		}
	}
}

void ABCCrowdMonsterDisplay::UpdateFarDisplay(ALxAICharacter& Character, USkeletalMeshComponent& Mesh, FMonsterDisplay& Display)
{
	if (Display.Instance.IsValid() && Display.HiddenMesh != &Mesh)
	{
		RestoreMesh(Display);
	}
	const FTransform Transform = Mesh.GetComponentTransform();
	if (!Display.Instance.IsValid())
	{
		if (!Mesh.IsVisible())
		{
			return;
		}
		Display.Instance = FarInstances->AddInstanceById(Transform, true);
		if (!Display.Instance.IsValid())
		{
			return;
		}
		Display.HiddenMesh = &Mesh;
		Display.LastTransform = Transform;
		Mesh.SetVisibility(false);
	}
	else if (!Transform.Equals(Display.LastTransform))
	{
		FarInstances->UpdateInstanceTransformById(Display.Instance, Transform, true);
		Display.LastTransform = Transform;
	}

	// 既有材质按移动、待机、攻击编号选动作。技能阶段已经切回角色自身表现。
	const int32 Clip = Character.GetVelocity().SizeSquared2D() > FMath::Square(0.10 * CmPerM) ? 0 : 1;
	if (Clip != Display.Clip)
	{
		const float PhaseS = static_cast<float>(0.037 * (Character.GetUniqueID() % 27) - GetWorld()->GetTimeSeconds());
		const float Playback[] = { PhaseS, static_cast<float>(Clip) };
		FarInstances->SetCustomDataById(Display.Instance, MakeArrayView(Playback));
		Display.Clip = Clip;
	}
}

void ABCCrowdMonsterDisplay::RestoreMesh(FMonsterDisplay& Display)
{
	if (!Display.Instance.IsValid())
	{
		return;
	}
	if (USkeletalMeshComponent* Mesh = Display.HiddenMesh.Get())
	{
		Mesh->SetVisibility(true);
	}
	FarInstances->RemoveInstanceById(Display.Instance);
	Display = FMonsterDisplay();
}

int32 ABCCrowdMonsterDisplay::GetFarMonsterCount() const
{
	return FarInstances->GetInstanceCount();
}

void ABCCrowdMonsterDisplay::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (auto& Pair : Monsters)
	{
		RestoreMesh(Pair.Value);
	}
	Monsters.Reset();
	Super::EndPlay(EndPlayReason);
}
