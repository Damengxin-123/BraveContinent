#include "BCMeadow.h"
#include "BCGrassFootprints.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "UObject/Package.h"
#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

namespace BCMeadow
{
	/** 每个已注册的草甸独立管理排草区域，卸载时释放。 */
	TMap<TWeakObjectPtr<ABCMeadow>,TSharedPtr<FBCGrassFootprints>> GrassRegions;
	// 仅在引擎接口边界换算长度。
	constexpr double Units = 100.00;
	// 地块内每个采样区种九簇草，沿命中面贴地。
	constexpr double Tile = 10.80;

	// 接受 Landscape 高度场与 Mesh Terrain 的地形碰撞，排除建筑、岩石和道具。
	bool IsTerrain(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Component)
			return false;
		static const FName Runtime(TEXT("/Script/MeshPartition"));
		static const FName Editor(TEXT("/Script/MeshPartitionEditor"));
		const FName Source = Component->GetClass()->GetOutermost()->GetFName();
		const AActor* Owner = Hit.GetActor();
		return Component->IsA<ULandscapeHeightfieldCollisionComponent>() || Source == Runtime || Source == Editor ||
			(Owner && Owner->GetClass()->GetOutermost()->GetFName() == Runtime);
	}
}

ABCMeadow::ABCMeadow()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("原点")));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	PrimaryActorTick.TickInterval = 0.04f;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
#if WITH_EDITORONLY_DATA
	SetIsSpatiallyLoaded(false);
	bEnableAutoLODGeneration = false;
#endif
}

void ABCMeadow::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	bReadHabitat = false;
	for (FPatch& Patch : Patches)
		Patch.RetryAt = 0.00;
}

bool ABCMeadow::CanPlant(double X, double Y)
{
	if (FMath::Abs(X + 50.00) < 127.00 && FMath::Abs(Y + 550.00) < 119.00)
		return false;
	if (HabitatCode.IsEmpty())
		return true;
	const int32 Col = FMath::FloorToInt32((X + 10112.00) / 2.50);
	const int32 Row = FMath::FloorToInt32((Y + 1536.00) / 2.50);
	if (Col < 0 || Col >= 10240 || Row < 0 || Row >= 12800)
		return false;
	if (!bReadHabitat)
	{
		bReadHabitat = true;
		TArray<uint8> Packed;
		Habitat.SetNumUninitialized(1280 * 12800);
		if (!FBase64::Decode(HabitatCode, Packed) || Packed.IsEmpty()
			|| !FCompression::UncompressMemory(NAME_Zlib, Habitat.GetData(), Habitat.Num(), Packed.GetData(), Packed.Num()))
		{
			Habitat.Empty();
			UE_LOG(LogTemp, Warning, TEXT("草甸生境数据无效，已暂停种植。"));
		}
	}
	return !Habitat.IsEmpty() && (Habitat[Row * 1280 + Col / 8] & (1 << (Col % 8))) != 0;
}

void ABCMeadow::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateMeadow();
}

#if WITH_EDITOR
void ABCMeadow::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsRunningCommandlet() && GetWorld() && GetWorld()->WorldType == EWorldType::Editor && !PreviewHandle.IsValid())
	{
		// 主线程低频刷新，游戏预览期间由独立的游戏世界负责更新。
		PreviewHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			if (GEditor && !GEditor->PlayWorld && GetWorld() && !GetWorld()->bIsTearingDown && !IsHiddenEd())
				UpdateMeadow();
			return true;
		}), 0.06f);
	}
}

#endif

void ABCMeadow::PostUnregisterAllComponents()
{
#if WITH_EDITOR
	FTSTicker::RemoveTicker(PreviewHandle);
	PreviewHandle.Reset();
#endif
	BCMeadow::GrassRegions.Remove(this);
	Super::PostUnregisterAllComponents();
}

void ABCMeadow::UpdateMeadow()
{
	using namespace BCMeadow;
	UWorld* World = GetWorld();
	FVector View;
#if WITH_EDITOR
	if (World->WorldType == EWorldType::Editor && GEditor)
	{
		// 编辑器的上一帧位置列表可能为空或来自正交视口。
		auto* Client = GCurrentLevelEditingViewportClient;
		if (!Client || !Client->IsPerspective() || Client->GetWorld() != World)
		{
			Client = nullptr;
			for (auto* Other : GEditor->GetLevelViewportClients())
				if (Other && Other->IsPerspective() && Other->GetWorld() == World)
				{
					Client = Other;
					break;
				}
		}
		if (!Client)
			return;
		View = Client->GetViewLocation();
	}
	else
#endif
	if (APlayerController* Player = World->GetFirstPlayerController(); Player && Player->IsLocalController())
	{
		FRotator Rotation;
		Player->GetPlayerViewPoint(View, Rotation);
	}
	else if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
		View = World->ViewLocationsRenderedLastFrame[0];
	else
		return;
	auto& Footprints=GrassRegions.FindOrAdd(this);
	if (!Footprints) Footprints=MakeShared<FBCGrassFootprints>();
	if (Footprints->Update(*World,View))
		for (FPatch& Patch : Patches) Patch.RetryAt=0.00;
	if (View.Z > 830.00 * Units || View.Z < -40.00 * Units)
		return;

	const double Now = FPlatformTime::Seconds();
	const FIntPoint Center(FMath::FloorToInt32(View.X / (Tile * Units)), FMath::FloorToInt32(View.Y / (Tile * Units)));
	int32 Budget = 3;
	// 优先显示脚下的地块；只有越过格界或等待地形流送时才补种。
	for (int32 Ring = 0; Ring <= 4; ++Ring)
	for (int32 Y = -Ring; Y <= Ring; ++Y)
	for (int32 X = -Ring; X <= Ring; ++X)
	{
		if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring || X * X + Y * Y > 20)
			continue;
		const FIntPoint Cell = Center + FIntPoint(X, Y);
		FPatch& Patch = Patches[((Cell.Y % 9 + 9) % 9) * 9 + ((Cell.X % 9 + 9) % 9)];
		if (Cell == Patch.Cell && Now < Patch.RetryAt)
			continue;
		FillPatch(Patch, Cell, Now);
		if (--Budget == 0)
			return;
	}
}

void ABCMeadow::FillPatch(FPatch& Patch, const FIntPoint& Cell, double Now)
{
	using namespace BCMeadow;
	const auto Footprints=GrassRegions.FindRef(this);
	Patch.Cell = Cell;
	Patch.RetryAt = TNumericLimits<double>::Max();
	const uint32 Seed = HashCombineFast(GetTypeHash(Cell.X), GetTypeHash(Cell.Y));
	FRandomStream Region(static_cast<int32>(Seed));
	const int32 Kind = Region.RandRange(0, 2);
	UStaticMesh* Accent = Kind == 0 ? FlowerMesh.Get() : Kind == 1 ? SecondFlowerMesh.Get() : LeafMesh.Get();
	UMaterialInterface* Color = Kind == 0 ? FlowerMaterial.Get() : Kind == 1 ? SecondFlowerMaterial.Get() : LeafMaterial.Get();
	const FVector Origin(Cell.X * Tile, Cell.Y * Tile, 0.00);
	TArray<FTransform> Items[2];
	Items[0].Reserve(324);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BCMeadow), false, this);
	for (int32 Sample = 0; Sample < 36 && (GrassMesh || Accent); ++Sample)
	{
		const double X = Origin.X + (Sample % 6 + 0.50) * 1.80;
		const double Y = Origin.Y + (Sample / 6 + 0.50) * 1.80;
		if (!CanPlant(X, Y))
			continue;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(X, Y, 780.00) * Units,
			FVector(X, Y, 2.00) * Units, ECC_Visibility, Params))
		{
			Patch.RetryAt = Now + 3.00;
			continue;
		}
		const FVector Normal = Hit.ImpactNormal;
		if (!IsTerrain(Hit) || Normal.Z < 0.84 || Hit.bStartPenetrating)
			continue;
		const FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
		// 采样区各自固定种子，地形流送的先后不会改变其它区域的位置。
		FRandomStream Rand(static_cast<int32>(HashCombineFast(Seed, Sample)));
		const bool bCluster = Accent && Rand.FRand() < 0.17f;
		for (int32 i = 0; i < 9; ++i)
		{
			const double Dx = (i % 3 - 1) * 0.60 + Rand.FRandRange(-0.27f, 0.27f);
			const double Dy = (i / 3 - 1) * 0.60 + Rand.FRandRange(-0.27f, 0.27f);
			if (!CanPlant(X + Dx, Y + Dy))
				continue;
			const bool bAccent = bCluster && Rand.FRand() < 0.46f;
			const double Dz = -(Normal.X * Dx + Normal.Y * Dy) / Normal.Z - 0.03;
			const FVector Location = Hit.ImpactPoint + (FVector(Dx, Dy, Dz) - Origin) * Units;
			if (Footprints && Footprints->Contains(Location + Origin * Units)) continue;
			const FQuat Rotation = Tilt * FQuat(FVector::UpVector, Rand.FRand() * UE_TWO_PI);
			const double Size = Rand.FRandRange(0.78f, 1.20f);
			const FVector Scale = bAccent ? FVector(Size * 0.83) : FVector(Size * 1.18, Size * 1.18, Size * 0.88);
			Items[bAccent ? 1 : 0].Emplace(Rotation, Location, Scale);
		}
	}
	for (int32 Layer = 0; Layer < 2; ++Layer)
	{
		UInstancedStaticMeshComponent* Comp = Patch.Layers[Layer].Get();
		UStaticMesh* Mesh = Layer ? Accent : GrassMesh.Get();
		if (Comp)
			Comp->ClearInstances();
		if (!Mesh || Items[Layer].IsEmpty())
			continue;
		if (!Comp)
		{
			Comp = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
			Patch.Layers[Layer] = Comp;
			Comp->SetupAttachment(GetRootComponent());
			Comp->SetAbsolute(true, true, true);
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetCanEverAffectNavigation(false);
			Comp->SetCollisionProfileName(TEXT("NoCollision"));
			Comp->SetGenerateOverlapEvents(false);
			Comp->SetCastShadow(false);
			Comp->SetVisibleInRayTracing(false);
			Comp->bAffectDistanceFieldLighting = false;
			Comp->SetCullDistances(32.00 * Units, 40.00 * Units);
		}
		Comp->SetStaticMesh(Mesh);
		Comp->SetMaterial(0, Layer ? Color : GrassMaterial.Get());
		Comp->SetWorldLocation(Origin * Units);
		Comp->AddInstances(Items[Layer], false, false, false);
		if (!Comp->IsRegistered())
			Comp->RegisterComponent();
	}
}
