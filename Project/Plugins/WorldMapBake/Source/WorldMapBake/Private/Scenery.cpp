#include "CoreMinimal.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace ExpanseScenery
{
// 自制原型和着色材质的资产目录。
static const TCHAR* AssetFolder = TEXT("/Game/项目内容/勇者大陆/大世界/");
constexpr double UnitsPerMeter = 100.00;

// 一个分区内，同原型与同材质的实例共用一个层级实例组件。
struct FBatch
{
	FString Asset; // 基础形状名、项目短名或完整网格资产路径。
	FString Material; // 空名称表示保留原型的材质槽。
	TArray<FTransform> Poses; // 相对于区域原点的变换。
	TArray<FLinearColor> Colors; // 从清单中的 sRGB 转换为线性 RGB。
};

// 同一区域的实例按用途共同流送。
struct FZone
{
	FVector Origin = FVector::ZeroVector; // 首个实例的位置，减小区块内的坐标绝对值。
	TMap<FString, FBatch> Batches; // 按网格与材质划分的批次。
};

// 将外部原型、引擎基本形状和本次制作的模型短名转换成加载路径。
static FString ObjectPath(const FString& Name)
{
	static const TMap<FString, FString> Shapes = {
		{TEXT("cube"),TEXT("Cube")}, {TEXT("block"),TEXT("Cube")}, {TEXT("cone"),TEXT("Cone")},
		{TEXT("cylinder"),TEXT("Cylinder")}, {TEXT("sphere"),TEXT("Sphere")}, {TEXT("plane"),TEXT("Plane")}
	};
	FString Path;
	if (const FString* Shape = Shapes.Find(Name)) Path = TEXT("/Engine/BasicShapes/") + *Shape;
	else Path = Name.StartsWith(TEXT("/")) ? Name : FString(AssetFolder) + Name;
	if (!Path.Contains(TEXT("."))) Path += TEXT(".") + FPaths::GetBaseFilename(Path);
	return Path;
}

// 先读取完整清单并校验网格和材质，通过后再向世界中添加 Actor。
static bool Gather(const FString& Source, TMap<FString, FZone>& Zones,
	TMap<FString, UStaticMesh*>& Meshes, TMap<FString, UMaterialInterface*>& Materials)
{
	TArray<FString> Rows;
	if (!FFileHelper::LoadFileToStringArray(Rows, *Source))
	{
		UE_LOG(LogTemp, Error, TEXT("缺少景物清单 %s"), *Source);
		return false;
	}
	TArray<FString> Col;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		Rows[I].ParseIntoArray(Col, TEXT("\t"), false);
		if (Col.Num() != 12 || Col[0].IsEmpty() || Col[1].IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("清单 %s 第 %d 行需要区域、原型、颜色与九项变换。"), *Source, I + 1);
			return false;
		}
		const FString& Name = Col[0];
		const FString& Asset = Col[1];
		if (!Meshes.Contains(Asset))
		{
			auto* Mesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath(Asset));
			if (!Mesh)
			{
				UE_LOG(LogTemp, Error, TEXT("景物原型缺失 %s"), *Asset);
				return false;
			}
			Meshes.Add(Asset, Mesh);
		}
		FString Material;
		if (Name.StartsWith(TEXT("远"))) Material = TEXT("远色");
		else if (Name.StartsWith(TEXT("山石")) || Name.StartsWith(TEXT("碎岛岸石"))) Material = TEXT("岩层");
		else if (!Col[2].IsEmpty() && !Name.StartsWith(TEXT("林木")) && !Name.StartsWith(TEXT("草丛")))
			Material = Col[2].StartsWith(TEXT("+")) ? TEXT("晶光") : TEXT("彩绘");
		if (!Material.IsEmpty() && !Materials.Contains(Material))
		{
			auto* Override = LoadObject<UMaterialInterface>(nullptr, *ObjectPath(Material));
			if (!Override)
			{
				UE_LOG(LogTemp, Error, TEXT("景物材质缺失 %s"), *Material);
				return false;
			}
			Materials.Add(Material, Override);
		}
		// 位置为米，缩放无单位，最后三列依次为偏航、俯仰、翻滚。
		auto N = [&Col](int32 Index) { return FCString::Atod(*Col[Index]); };
		const FVector Position = FVector(N(3), N(4), N(5)) * UnitsPerMeter;
		FZone& Zone = Zones.FindOrAdd(Name);
		if (Zone.Batches.IsEmpty()) Zone.Origin = Position;
		auto& Batch = Zone.Batches.FindOrAdd(Asset + TEXT("|") + Material);
		if (Batch.Poses.IsEmpty())
		{
			Batch.Asset = Asset;
			Batch.Material = Material;
		}
		Batch.Poses.Emplace(FRotator(N(10), N(9), N(11)), Position - Zone.Origin, FVector(N(6), N(7), N(8)));
		if (!Material.IsEmpty() && Material != TEXT("岩层"))
		{
			Col[2].RemoveFromStart(TEXT("+"));
			Batch.Colors.Add(Col[2].IsEmpty() ? FLinearColor::White : FLinearColor(FColor::FromHex(Col[2])));
		}
	}
	UE_LOG(LogTemp, Display, TEXT("景物清单 %s，共 %d 个实例。"), *FPaths::GetCleanFilename(Source), Rows.Num());
	return true;
}

// 按景物用途设置可见距离与碰撞。实体底座、台阶、桥面、山岩以及树干均使用阻挡碰撞。
static void Configure(UHierarchicalInstancedStaticMeshComponent* Comp, const FString& Name, const FBatch& Batch)
{
	const bool Far = Name.StartsWith(TEXT("远"));
	const bool Shrubs = Name.StartsWith(TEXT("草丛"));
	const bool Ornament = Batch.Asset == TEXT("星环") || Batch.Asset == TEXT("星徽") || Batch.Asset == TEXT("星殿拱肋")
		|| Batch.Material == TEXT("晶光") || Name == TEXT("天柱山路标");
	if (Far || Shrubs || Ornament)
	{
		Comp->SetCollisionProfileName(TEXT("NoCollision"));
		Comp->SetCanEverAffectNavigation(false);
	}
	else Comp->SetCollisionProfileName(TEXT("BlockAll"));
	if (Far || Shrubs) Comp->SetCastShadow(false);
	if (Far)
	{
		Comp->SetVisibleInRayTracing(false);
		Comp->bAffectDistanceFieldLighting = false;
		if (Name.StartsWith(TEXT("远林")) || Name.StartsWith(TEXT("远树")))
			Comp->SetCullDistances(0, int32(12500.00 * UnitsPerMeter));
	}
	else if (Name.StartsWith(TEXT("林木")))
		Comp->SetCullDistances(int32(1200.00 * UnitsPerMeter), int32(1550.00 * UnitsPerMeter));
	else if (Name.StartsWith(TEXT("山石")))
		Comp->SetCullDistances(int32(900.00 * UnitsPerMeter), int32(1250.00 * UnitsPerMeter));
	else if (Shrubs)
		Comp->SetCullDistances(int32(110.00 * UnitsPerMeter), int32(150.00 * UnitsPerMeter));
	if (Batch.Asset == TEXT("block"))
	{
		Comp->SetVisibility(false);
		Comp->SetHiddenInGame(true);
		Comp->SetCastShadow(false);
	}
}
}

// 只添加各清单中的区域。山腹空间由调用方分配数据层，现有城区保持原样。
bool PlaceExpanseBatches(UWorld* W, const FString& Folder, TArray<AActor*>& Interiors)
{
	using namespace ExpanseScenery;
	if (!W || !W->GetWorldPartition()) return false;
	TMap<FString, FZone> Zones;
	TMap<FString, UStaticMesh*> Meshes;
	TMap<FString, UMaterialInterface*> Materials;
	// 宽图保留桥梁、雪谷设施和地下城原件，只替换野外植被与远景。
	const bool bWide = Folder.EndsWith(TEXT("WideWorld"));
	const bool bIsles = Folder.EndsWith(TEXT("Islands"));
	const bool bSkerries = Folder.EndsWith(TEXT("Skerries"));
	if (bSkerries)
	{
		if(!Gather(FPaths::Combine(Folder,TEXT("decor.tsv")), Zones, Meshes, Materials)) return false;
	}
	else if (bIsles)
	{
		for(const TCHAR* Name:{TEXT("life.tsv"),TEXT("farlife.tsv")})
			if(!Gather(FPaths::Combine(Folder,Name),Zones,Meshes,Materials)) return false;
	}
	else for (const TCHAR* Name : { TEXT("wilds.tsv"), TEXT("bridge.tsv"), TEXT("dungeon.tsv"), TEXT("distant.tsv"), TEXT("alpine.tsv") })
	{
		if (bWide && FCString::Strcmp(Name, TEXT("wilds.tsv")) != 0 && FCString::Strcmp(Name, TEXT("distant.tsv")) != 0) continue;
		if (!Gather(FPaths::Combine(Folder, Name), Zones, Meshes, Materials)) return false;
	}

	for (const auto& Group : Zones)
	{
		const FString& Name = Group.Key;
		const bool Interior = Name.StartsWith(TEXT("山腹"));
		const bool Far = Name.StartsWith(TEXT("远"));
		AActor* Owner = W->SpawnActor<AActor>();
		if (!Owner) return false;
		Owner->Tags.Add(TEXT("大世界景物"));
		Owner->SetActorLabel(Name);
		Owner->SetFolderPath(FName(Interior ? TEXT("山腹") : Far ? TEXT("大陆远景") : bSkerries ? TEXT("海岸/碎岛") : TEXT("大陆风物")));
		Owner->bEnableAutoLODGeneration = false;
		Owner->SetIsSpatiallyLoaded(!Interior && !Far);
		auto* Root = NewObject<USceneComponent>(Owner, TEXT("场景原点"), RF_Transactional);
		Owner->AddInstanceComponent(Root);
		Owner->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Static);
		Root->SetWorldLocation(Group.Value.Origin);
		Root->RegisterComponent();
		for (const auto& Pair : Group.Value.Batches)
		{
			const FBatch& Batch = Pair.Value;
			auto* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
			Owner->AddInstanceComponent(Comp);
			Comp->SetMobility(EComponentMobility::Static);
			Comp->SetupAttachment(Root);
			Comp->SetStaticMesh(Meshes[Batch.Asset]);
			Configure(Comp, Name, Batch);
			if (!Batch.Material.IsEmpty())
				for (int32 Slot = 0; Slot < Comp->GetNumMaterials(); ++Slot)
					Comp->SetMaterial(Slot, Materials[Batch.Material]);
			if (!Batch.Colors.IsEmpty()) Comp->NumCustomDataFloats = 3;
			// 在注册前批量写入局部变换与颜色，避免逐实例重建碰撞和层次树。
			Comp->bAutoRebuildTreeOnInstanceChanges = false;
			Comp->AddInstances(Batch.Poses, false, false, false);
			for (int32 I = 0; I < Batch.Colors.Num(); ++I)
				for (int32 C = 0; C < 3; ++C)
					Comp->SetCustomDataValue(I, C, Batch.Colors[I].Component(C), false);
			Comp->RegisterComponent();
			Comp->bAutoRebuildTreeOnInstanceChanges = true;
			Comp->BuildTreeIfOutdated(false, false);
			Comp->MarkRenderStateDirty();
		}
		if (Interior) Interiors.Add(Owner);
		Owner->MarkPackageDirty();
	}
	UE_LOG(LogTemp, Display, TEXT("已放置 %d 组大世界景物。"), Zones.Num());
	return true;
}
