#include "World/BCIslandPresentationSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldScheduler.h"

#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/LightComponentBase.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FXSystemComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LandscapeProxy.h"
#include "NiagaraComponent.h"

namespace
{
	/** 项目距离参数使用米，引擎世界坐标使用厘米。 */
	constexpr double CentimetersPerMeter = 100.00;
	/** 远距离状态每秒最多检查四次。 */
	constexpr float UpdateIntervalSeconds = 0.25f;
	/** 接近岛屿边界到此距离时恢复正式场景。 */
	TAutoConsoleVariable<float> NearDistanceMeters(TEXT("bc.Island.NearDistance"), 100.00f,
		TEXT("进入岛屿近景的距离（米）。"));
	/** 离开岛屿边界到此距离时启用远景，留出滞回区避免反复切换。 */
	TAutoConsoleVariable<float> FarDistanceMeters(TEXT("bc.Island.FarDistance"), 140.00f,
		TEXT("切换至岛屿远景的距离（米）。"));
	/** 由远景烘焙脚本写入的代理标签前缀。 */
	const FString ProxyPrefix = TEXT("岛屿远景.");
	/** 由远景烘焙脚本写入的持久关卡细节标签前缀。 */
	const FString DetailPrefix = TEXT("岛屿细节.");

	/** 识别由烘焙脚本生成的代理及持久关卡细节。 */
	FName ReadIslandTag(const AActor& Actor, const FString& Prefix)
	{
		for (const FName Tag : Actor.Tags)
		{
			const FString Name = Tag.ToString();
			if (Name.StartsWith(Prefix)) return FName(*Name.RightChop(Prefix.Len()));
		}
		return NAME_None;
	}

	/** 对既有流送子关卡按包名分组，兼容编辑器为运行副本添加的前缀。 */
	FName ReadIslandLevel(const AActor& Actor)
	{
		const ULevel* Level = Actor.GetLevel();
		if (!Level) return NAME_None;
		const FString Package = Level->GetOutermost()->GetName();
		if (Package.EndsWith(TEXT("M_5_Bioms_Showcase"))) return TEXT("五生境岛");
		if (Package.EndsWith(TEXT("M_StylizedForestLandscape_Showcase"))) return TEXT("风格化森林岛");
		if (Package.EndsWith(TEXT("Stylized_Village_Summer")) ||
			Package.EndsWith(TEXT("Stylized_Village_Summer_Landscape"))) return TEXT("水磨村镇岛");
		return NAME_None;
	}

	/** 识别提供画面或环境声音的组件，碰撞和交互组件保持注册。 */
	bool IsPresentationComponent(const USceneComponent& Component)
	{
		return Component.IsA<UPrimitiveComponent>() || Component.IsA<ULightComponentBase>() ||
			Component.IsA<UDecalComponent>() || Component.IsA<USceneCaptureComponent>() ||
			Component.IsA<UAudioComponent>();
	}
}

void UBCIslandPresentationSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;

	for (TActorIterator<AStaticMeshActor> It(&InWorld); It; ++It)
	{
		AStaticMeshActor& Actor = **It;
		const FName Name = ReadIslandTag(Actor, ProxyPrefix);
		if (!Name.IsNone() && Actor.GetStaticMeshComponent()->GetStaticMesh())
		{
			Islands.FindOrAdd(Name).Proxy = &Actor;
		}
	}
	if (Islands.IsEmpty()) return;

	CollectDetails();
	SpawnedHandle = InWorld.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::QueueSpawnedActor));
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);
	auto* Scheduler = InWorld.GetSubsystem<ULxWorldScheduler>();
	const auto Refresh = FSimpleDelegate::CreateUObject(this, &ThisClass::UpdateIslands);
	InitialUpdate = Scheduler->Enqueue(this, Refresh, ELxWork::Scene);
	UpdateTimer = Scheduler->Add(this, Refresh, UpdateIntervalSeconds, ELxWork::Scene);
}

void UBCIslandPresentationSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (auto* Scheduler = World->GetSubsystem<ULxWorldScheduler>())
		{
			Scheduler->Cancel(InitialUpdate);
			Scheduler->Cancel(UpdateTimer);
		}
		if (SpawnedHandle.IsValid()) World->RemoveOnActorSpawnedHandler(SpawnedHandle);
	}
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	Super::Deinitialize();
}

void UBCIslandPresentationSubsystem::CollectDetails()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (FIsland* Island = FindIslandForActor(**It)) Island->Details.Add(*It);
	}
}

void UBCIslandPresentationSubsystem::QueueSpawnedActor(AActor* Actor)
{
	PendingActors.Add(Actor);
}

void UBCIslandPresentationSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	if (World != GetWorld() || !Level) return;
	for (AActor* Actor : Level->Actors)
	{
		if (IsValid(Actor)) QueueSpawnedActor(Actor);
	}
}

UBCIslandPresentationSubsystem::FIsland* UBCIslandPresentationSubsystem::FindIslandForActor(const AActor& Actor)
{
	for (const AActor* Current = &Actor; Current; Current = Current->GetParentActor())
	{
		const FName TaggedIsland = ReadIslandTag(*Current, DetailPrefix);
		if (FIsland* Island = Islands.Find(TaggedIsland)) return Island;
		if (FIsland* Island = Islands.Find(ReadIslandLevel(*Current))) return Island;
	}
	return nullptr;
}

void UBCIslandPresentationSubsystem::UpdateIslands()
{
	TArray<FVector, TInlineAllocator<2>> Views;
	TArray<FVector, TInlineAllocator<4>> RemotePlayerLocations;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (!IsValid(Controller)) continue;
		if (!Controller->IsLocalController())
		{
			if (const APawn* Pawn = Controller->GetPawn()) RemotePlayerLocations.Add(Pawn->GetActorLocation());
		}
		else if (IsValid(Controller->GetViewTarget()))
		{
			FRotator Rotation;
			Controller->GetPlayerViewPoint(Views.AddDefaulted_GetRef(), Rotation);
		}
	}
	if (Views.IsEmpty()) return;

	for (auto It = PendingActors.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Get();
		if (Actor && !Actor->HasActorBegunPlay()) continue;
		if (Actor)
		{
			if (FIsland* Island = FindIslandForActor(*Actor))
			{
				Island->Details.Add(Actor);
				if (Island->bDistant) UpdateDetail(*Island, *Actor);
			}
		}
		It.RemoveCurrentSwap();
	}

	const double NearDistance = FMath::Max(0.00, double(NearDistanceMeters.GetValueOnGameThread()));
	const double FarDistance = FMath::Max(NearDistance + 1.00, double(FarDistanceMeters.GetValueOnGameThread()));
	for (TPair<FName, FIsland>& Entry : Islands)
	{
		FIsland& Island = Entry.Value;
		AStaticMeshActor* Proxy = Island.Proxy.Get();
		if (!Proxy) continue;

		const FBox Bounds = Proxy->GetStaticMeshComponent()->Bounds.GetBox();
		const double Limit = FMath::Square((Island.bDistant ? NearDistance : FarDistance) * CentimetersPerMeter);
		const bool bDistant = !Views.ContainsByPredicate([&](const FVector& View)
		{
			return Bounds.ComputeSquaredDistanceToPoint(View) <= Limit;
		});
		const double PlayerLimit = FMath::Square(FarDistance * CentimetersPerMeter);
		const bool bEffectsPaused = bDistant && !RemotePlayerLocations.ContainsByPredicate([&](const FVector& Location)
		{
			return Bounds.ComputeSquaredDistanceToPoint(Location) <= PlayerLimit;
		});

		if (bDistant == Island.bDistant && bEffectsPaused == Island.bEffectsPaused) continue;
		Island.bDistant = bDistant;
		Island.bEffectsPaused = bEffectsPaused;
		for (auto It = Island.Details.CreateIterator(); It; ++It)
		{
			if (AActor* Actor = It->Get()) UpdateDetail(Island, *Actor);
			else It.RemoveCurrent();
		}
		if (!bDistant)
		{
			Island.ComponentStates.Reset();
			Island.PausedDecorations.Reset();
			Island.HiddenLandscapes.Reset();
		}
		Proxy->SetActorHiddenInGame(!bDistant);
		Proxy->GetStaticMeshComponent()->SetVisibility(bDistant);
		UE_LOG(LogTemp, Verbose, TEXT("岛屿表现 %s：%s，动态效果%s"), *Entry.Key.ToString(),
			bDistant ? TEXT("远景") : TEXT("近景"), bEffectsPaused ? TEXT("已暂停") : TEXT("已启用"));
	}
}

void UBCIslandPresentationSubsystem::UpdateDetail(FIsland& Island, AActor& Actor)
{
	// 地形草异步注册，跟随地形对象的隐藏状态。
	if (Island.bDistant && Actor.IsA<ALandscapeProxy>() && !Actor.IsHidden())
	{
		Actor.SetActorHiddenInGame(true);
		Island.HiddenLandscapes.Add(&Actor);
	}
	else if (!Island.bDistant && Island.HiddenLandscapes.Remove(&Actor) != 0)
	{
		Actor.SetActorHiddenInGame(false);
	}

	// 网络角色和交互的权威更新由原有系统处理。只有本地摆放的蓝图装饰会暂停 Actor Tick。
	if (Island.bEffectsPaused && !Actor.GetIsReplicated() && !Actor.IsA<APawn>() &&
		Actor.GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) && Actor.IsActorTickEnabled())
	{
		Actor.SetActorTickEnabled(false);
		Island.PausedDecorations.Add(&Actor);
	}
	else if (!Island.bEffectsPaused && Island.PausedDecorations.Remove(&Actor) != 0)
	{
		Actor.SetActorTickEnabled(true);
	}

	TInlineComponentArray<USceneComponent*> Components(&Actor);
	for (USceneComponent* Component : Components)
	{
		if (!IsValid(Component) || !IsPresentationComponent(*Component)) continue;
		UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component);
		const TWeakObjectPtr<USceneComponent> Key(Component);
		FComponentState* State = Island.ComponentStates.Find(Key);
		if (!State)
		{
			if (!Island.bDistant) continue;
			State = &Island.ComponentStates.Add(Key, {Component->bHiddenInGame != 0, Primitive && Primitive->CastShadow,
				Component->IsComponentTickEnabled(), false});
		}

		// 游戏隐藏标记是本地状态，可保留组件自身的可见性和同步逻辑。
		Component->SetHiddenInGame(Island.bDistant || State->bHiddenInGame);
		if (Primitive) Primitive->SetCastShadow(!Island.bDistant && State->bCastShadow);

		if (UNiagaraComponent* Niagara = Cast<UNiagaraComponent>(Component))
		{
			if (Island.bEffectsPaused && !Niagara->IsPaused())
			{
				Niagara->SetPaused(true);
				State->bPaused = true;
			}
			else if (!Island.bEffectsPaused && State->bPaused)
			{
				Niagara->SetPaused(false);
				State->bPaused = false;
			}
		}
		else if (UAudioComponent* Audio = Cast<UAudioComponent>(Component))
		{
			if (Island.bEffectsPaused && Audio->IsPlaying() && Audio->GetPlayState() != EAudioComponentPlayState::Paused)
			{
				Audio->SetPaused(true);
				State->bPaused = true;
			}
			else if (!Island.bEffectsPaused && State->bPaused)
			{
				Audio->SetPaused(false);
				State->bPaused = false;
			}
		}
		else if (Component->IsA<UFXSystemComponent>() || Component->IsA<USceneCaptureComponent>() ||
			(Component->IsA<USkinnedMeshComponent>() && !Actor.IsA<APawn>() && !Actor.GetIsReplicated()))
		{
			Component->SetComponentTickEnabled(!Island.bEffectsPaused && State->bTicking);
		}
	}
}
