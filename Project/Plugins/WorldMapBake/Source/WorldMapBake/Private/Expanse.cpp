#include "CoreMinimal.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MeshPartition.h"
#include "MeshPartitionDefinition.h"
#include "MeshPartitionEditorComponent.h"
#include "MeshPartitionRectangleGenerator.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/RuntimeHashSet/WorldPartitionRuntimeHashSet.h"
#include "WorldPartition/WorldPartition.h"

namespace ExpanseTerrain
{
using namespace UE::MeshPartition;

// 输入为米制世界坐标，行号沿设计图 Y 正方向递增。
constexpr double OriginY = -1536.00, Step = 10.00;
constexpr double UnitsPerMeter = 100.00;
constexpr int32 CellsY = 3200, SectionSize = 128;

// 近景格网对齐基底边线；常驻远景使用引擎聚类简化器，保留海岸与山峦轮廓。
constexpr double LoadingMeters = 2500.00, DistantEdgeMeters = 40.00;

// 保存新建的原生地形数据资产，独立于临时编辑器插件。
static bool SaveNewAsset(UObject* Asset)
{
	UPackage* Package = Asset->GetPackage();
	FAssetRegistryModule::AssetCreated(Asset);
	Asset->MarkPackageDirty();
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, Asset, *Filename, Args);
}

// 合并区块提供的低模，使用原世界坐标材质。HLOD 另存几何，避免依赖近景 Actor 里的网格。
static UHLODLayer* CreateDistantLayer()
{
	const TCHAR* Path = TEXT("/Game/项目内容/勇者大陆/大世界/地形远景");
	if (FPackageName::DoesPackageExist(Path))
	{
		auto* Layer = LoadObject<UHLODLayer>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形远景.地形远景"));
		return Layer && Layer->GetLayerType() == EHLODLayerType::MeshMerge ? Layer : nullptr;
	}
	auto* Layer = NewObject<UHLODLayer>(CreatePackage(Path), TEXT("地形远景"), RF_Public | RF_Standalone | RF_Transactional);
	Layer->SetLayerType(EHLODLayerType::MeshMerge);
	// 由官方编辑器创建与合并类型匹配的设置对象，不依赖可选插件的实现头文件。
	FPropertyChangedEvent Change(FindFProperty<FProperty>(Layer->GetClass(), UHLODLayer::GetLayerTypePropertyName()));
	static_cast<UObject*>(Layer)->PostEditChangeProperty(Change);
	auto* Settings = const_cast<UHLODBuilderSettings*>(Layer->GetHLODBuilderSettings());
	auto* MergeProperty = Settings ? FindFProperty<FStructProperty>(Settings->GetClass(), TEXT("MeshMergeSettings")) : nullptr;
	if (!MergeProperty)
	{
		UE_LOG(LogTemp, Error, TEXT("地形远景需要启用原生世界分区 HLOD 合并工具。"));
		return nullptr;
	}
	auto& Merge = *MergeProperty->ContainerPtrToValuePtr<FMeshMergingSettings>(Settings);
	Merge.bMergeMaterials = false;
	Merge.bGenerateLightMapUV = false;
	Merge.bMergePhysicsData = false;
	Merge.bAllowDistanceField = false;
	Merge.bUseLandscapeCulling = false;
	Merge.NaniteSettings.bEnabled = false;
	return SaveNewAsset(Layer) ? Layer : nullptr;
}

// 空白关卡使用二维世界分区。只有显式指定远景层的地形参加 HLOD 生成。
static bool ConfigureStreaming(UWorldPartition* Partition, UHLODLayer* DistantLayer, double OriginX)
{
	Partition->Modify();
	Partition->SetEnableStreaming(true);
	Partition->SetDefaultHLODLayer(nullptr);
	if (!Cast<UWorldPartitionRuntimeHashSet>(Partition->RuntimeHash))
	{
		Partition->SetRuntimeHashClass(UWorldPartitionRuntimeHashSet::StaticClass());
	}
	auto* Hash = Cast<UWorldPartitionRuntimeHashSet>(Partition->RuntimeHash);
	if (!Hash)
	{
		UE_LOG(LogTemp, Error, TEXT("世界分区缺少 RuntimeHashSet。"));
		return false;
	}
	const FName GridName = Hash->GetDefaultGrid();
	auto* Grid = Hash->GetRuntimePartition(GridName);
	if (!Grid) return false;
	auto* Cell = FindFProperty<FUInt32Property>(Grid->GetClass(), TEXT("CellSize"));
	auto* Origin = FindFProperty<FStructProperty>(Grid->GetClass(), TEXT("Origin"));
	auto* Planar = FindFProperty<FBoolProperty>(Grid->GetClass(), TEXT("bIs2D"));
	if (!Cell || !Origin || !Planar) return false;
	Grid->Modify();
	Cell->SetPropertyValue_InContainer(Grid, uint32(SectionSize * Step * UnitsPerMeter));
	*Origin->ContainerPtrToValuePtr<FVector>(Grid) = FVector(OriginX * UnitsPerMeter, OriginY * UnitsPerMeter, 0.00);
	Planar->SetPropertyValue_InContainer(Grid, true);
	Grid->LoadingRange = int32(LoadingMeters * UnitsPerMeter);
	Hash->OnRuntimePartitionChanged(Grid);
	// UE 5.9 将 NAME_None 对应的 HLOD 设置作为常驻分区。首次创建时通过公开接口初始化。
	FText Reason;
	if (!Hash->HasHLODSetup(GridName, NAME_None, Reason))
	{
		const FName TemporaryName(TEXT("ExpanseInit"));
		if (!Hash->AddHLODSetup(GridName, TemporaryName) || !Hash->RemoveHLODSetup(GridName, TemporaryName)) return false;
	}
	auto Layers = Hash->GetHLODSetupLayers(GridName, NAME_None);
	Layers.AddUnique(DistantLayer);
	if (!Hash->SetHLODSetupLayers(GridName, NAME_None, Layers) || !Hash->IsValidHLODLayer(GridName, FSoftObjectPath(DistantLayer)))
	{
		UE_LOG(LogTemp, Error, TEXT("未能把地形远景绑定到常驻分区。"));
		return false;
	}
	Partition->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("地形流送网格 %s，格距 %.2f 米，加载半径 %.2f 米。"), *GridName.ToString(), SectionSize * Step, LoadingMeters);
	return true;
}

// 使用原生转换器，近景包含 Nanite 和逐三角形碰撞，远景低模用作 HLOD 输入。
static UTransformerPipeline* CreateTerrainPipeline(UHLODLayer* DistantLayer)
{
	const TCHAR* Path = TEXT("/Game/项目内容/勇者大陆/大世界/地形构建");
	if (FPackageName::DoesPackageExist(Path))
	{
		return LoadObject<UTransformerPipeline>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形构建.地形构建"));
	}
	UScriptStruct* RenderType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.StaticMeshTransformer"));
	UScriptStruct* CollisionType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.CollisionTransformer"));
	UScriptStruct* PropertiesType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.WPActorPropertiesTransformer"));
	UScriptStruct* DistantType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.FarFieldTransformer"));
	if (!RenderType || !CollisionType || !PropertiesType || !DistantType)
	{
		UE_LOG(LogTemp, Error, TEXT("引擎未注册地形网格或碰撞转换器。"));
		return nullptr;
	}

	UTransformerPipeline* Pipeline = NewObject<UTransformerPipeline>(CreatePackage(Path), TEXT("地形构建"), RF_Public | RF_Standalone | RF_Transactional);
	// 5.9 尚未提供流水线写入接口，按编辑器反射字段存放官方转换器的默认配置。
	FArrayProperty* Property = FindFProperty<FArrayProperty>(Pipeline->GetClass(), TEXT("Transformers"));
	if (!Property)
	{
		return nullptr;
	}
	auto& Transformers = *Property->ContainerPtrToValuePtr<TArray<TInstancedStruct<FTransformer>>>(Pipeline);
	auto* Spatial = FindFProperty<FBoolProperty>(PropertiesType, TEXT("bIsSpatiallyLoaded"));
	auto* Include = FindFProperty<FBoolProperty>(PropertiesType, TEXT("bIncludeActorInHLOD"));
	auto* Layer = FindFProperty<FSoftObjectProperty>(PropertiesType, TEXT("HLODLayer"));
	auto* Edge = FindFProperty<FFloatProperty>(DistantType, TEXT("FarFieldMeshEdgeLength"));
	if (!Spatial || !Include || !Layer || !Edge) return nullptr;
	Transformers.Reserve(4);
	auto& ActorSettings = Transformers.Emplace_GetRef();
	ActorSettings.InitializeAsScriptStruct(PropertiesType);
	Spatial->SetPropertyValue_InContainer(ActorSettings.GetMutableMemory(), true);
	Include->SetPropertyValue_InContainer(ActorSettings.GetMutableMemory(), true);
	*Layer->ContainerPtrToValuePtr<TSoftObjectPtr<UHLODLayer>>(ActorSettings.GetMutableMemory()) = DistantLayer;
	auto& DistantSettings = Transformers.Emplace_GetRef();
	DistantSettings.InitializeAsScriptStruct(DistantType);
	Edge->SetPropertyValue_InContainer(DistantSettings.GetMutableMemory(), float(DistantEdgeMeters * UnitsPerMeter));
	Transformers.Emplace_GetRef().InitializeAsScriptStruct(RenderType);
	Transformers.Emplace_GetRef().InitializeAsScriptStruct(CollisionType);
	return SaveNewAsset(Pipeline) ? Pipeline : nullptr;
}

// 预览使用原生动态网格，正式数据由世界分区构建器生成。材质按世界坐标取样，无需烘焙权重贴图。
static UMeshPartitionDefinition* CreateTerrainDefinition(UMaterialInterface* Surface, UHLODLayer* DistantLayer)
{
	const TCHAR* Path = TEXT("/Game/项目内容/勇者大陆/大世界/地形规则");
	if (FPackageName::DoesPackageExist(Path))
	{
		auto* Existing = LoadObject<UMeshPartitionDefinition>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形规则.地形规则"));
		return Existing && Existing->GetMaterial() == Surface ? Existing : nullptr;
	}
	UTransformerPipeline* Pipeline = CreateTerrainPipeline(DistantLayer);
	if (!Pipeline)
	{
		return nullptr;
	}
	auto* Definition = NewObject<UMeshPartitionDefinition>(CreatePackage(Path), TEXT("地形规则"), RF_Public | RF_Standalone | RF_Transactional);
	auto* SurfaceProperty = FindFProperty<FObjectProperty>(Definition->GetClass(), TEXT("Material"));
	auto* VariantsProperty = FindFProperty<FArrayProperty>(Definition->GetClass(), TEXT("CompiledSectionBuildVariants"));
	auto* RuntimeProperty = FindFProperty<FStructProperty>(Definition->GetClass(), TEXT("PerPlatformRuntimeSettings"));
	if (!SurfaceProperty || !VariantsProperty || !RuntimeProperty)
	{
		return nullptr;
	}
	SurfaceProperty->SetObjectPropertyValue_InContainer(Definition, Surface);
	FCommonBuildVariant Preview;
	// 单块 16641 个顶点。保留编辑余量，避免默认把多个相邻基底合并为一个大区块。
	Preview.MaxSectionComplexity = 24000.00;
	Preview.bBuildChannelResources = false;
	Definition->SetPreviewSectionBuildVariant(Preview);
	auto& Variants = *VariantsProperty->ContainerPtrToValuePtr<TArray<FCompiledSectionBuildVariant>>(Definition);
	Variants.SetNum(1);
	Variants[0].Name = NAME_Default;
	Variants[0].MaxSectionComplexity = Preview.MaxSectionComplexity;
	Variants[0].bBuildChannelResources = false;
	Variants[0].TransformerPipeline = Pipeline;
	RuntimeProperty->ContainerPtrToValuePtr<FPerPlatformRuntimeSettings>(Definition)->Default.BuildVariantNames = { NAME_Default };
	return SaveNewAsset(Definition) ? Definition : nullptr;
}

// 在整个输入网格上计算梯度，共边两侧使用相同的法线，外围采用单边差分。
static void SetSurfaceNormals(UE::Geometry::FDynamicMesh3& Mesh, const float* Heights, int32 StartX, int32 StartY, int32 CellsX)
{
	const int32 Stride = CellsX + 1;
	auto* Normals = Mesh.Attributes()->PrimaryNormals();
	for (const int32 Id : Normals->ElementIndicesItr())
	{
		const int32 Vertex = Normals->GetParentVertex(Id);
		const int32 X = StartX + Vertex % (SectionSize + 1);
		const int32 Y = StartY + Vertex / (SectionSize + 1);
		const int32 L = FMath::Max(0, X - 1), R = FMath::Min(CellsX, X + 1);
		const int32 B = FMath::Max(0, Y - 1), T = FMath::Min(CellsY, Y + 1);
		const double Dx = (Heights[Y * Stride + R] - Heights[Y * Stride + L]) / ((R - L) * Step);
		const double Dy = (Heights[T * Stride + X] - Heights[B * Stride + X]) / ((T - B) * Step);
		Normals->SetElement(Id, FVector3f(FVector(-Dx, -Dy, 1.00).GetSafeNormal()));
	}
}

// 每行是左闭右开的格子矩形，按列、行、结束列、结束行记录。先校验，再创建资产。
static bool ReadOpenings(const FString& Path, int32 CellsX, TArray<FIntRect>& Openings)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path)) return false;
	for (const FString& Line : Lines)
	{
		TArray<FString> Parts;
		Line.ParseIntoArrayWS(Parts);
		if (Parts.IsEmpty()) continue;
		if (Parts.Num() != 4) return false;
		int32 Values[4];
		for (int32 I = 0; I < 4; ++I)
		{
			TCHAR* End = nullptr;
			const int64 Value = FCString::Strtoi64(*Parts[I], &End, 10);
			if (!End || *End != 0 || Value < 0 || Value > ((I % 2 == 0) ? CellsX : CellsY)) return false;
			Values[I] = int32(Value);
		}
		if (Values[0] >= Values[2] || Values[1] >= Values[3]) return false;
		Openings.Emplace(Values[0], Values[1], Values[2], Values[3]);
	}
	return true;
}

// 官方矩形生成器每格连续写入两个三角形。跨区块的洞口按交集裁切，重叠洞口只删除一次。
static bool CutOpenings(UE::Geometry::FDynamicMesh3& Mesh, const TArray<FIntRect>& Openings, int32 StartX, int32 StartY, int32& Removed)
{
	const int32 Before = Removed;
	for (const FIntRect& Rect : Openings)
	{
		const int32 Left = FMath::Max(StartX, Rect.Min.X), Right = FMath::Min(StartX + SectionSize, Rect.Max.X);
		const int32 Top = FMath::Max(StartY, Rect.Min.Y), Bottom = FMath::Min(StartY + SectionSize, Rect.Max.Y);
		for (int32 Y = Top; Y < Bottom; ++Y)
		{
			for (int32 X = Left; X < Right; ++X)
			{
				const int32 T = 2 * ((Y - StartY) * SectionSize + X - StartX);
				if (!Mesh.IsTriangle(T)) continue;
				if (Mesh.RemoveTriangle(T) != UE::Geometry::EMeshResult::Ok
					|| Mesh.RemoveTriangle(T + 1) != UE::Geometry::EMeshResult::Ok) return false;
				++Removed;
			}
		}
	}
	if (Removed > Before) Mesh.CompactInPlace();
	return true;
}
}

// 从按行排列的小端单精度米制高度生成可编辑的分区基底。调用方统一保存地图和外部 Actor。
bool BuildExpanse(UWorld* World, UMaterialInterface* Surface, const FString& Folder)
{
	using namespace ExpanseTerrain;
	if (!World || !World->GetWorldPartition() || !Surface)
	{
		UE_LOG(LogTemp, Error, TEXT("地形创建需要世界分区关卡和地表材质。"));
		return false;
	}
	// 宽图向西增加五列、向东增加三列区块，现有港城与两座山门附近的网格边线不变。
	const bool bWide = Folder.EndsWith(TEXT("WideWorld"));
	const int32 CellsX = bWide ? 2560 : 1536;
	const int32 Stride = CellsX + 1;
	const double OriginX = bWide ? -10112.00 : -3712.00;
	const FString HeightPath = FPaths::Combine(Folder, TEXT("height.bin"));
	TArray<FIntRect> Openings;
	if (!ReadOpenings(FPaths::Combine(Folder, TEXT("holes.txt")), CellsX, Openings))
	{
		UE_LOG(LogTemp, Error, TEXT("洞口矩形文件缺失或网格范围错误。%s"), *Folder);
		return false;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *HeightPath) || Bytes.Num() != Stride * (CellsY + 1) * sizeof(float))
	{
		UE_LOG(LogTemp, Error, TEXT("高度文件尺寸不符合 %d × %d 个单精度样本。%s"), Stride, CellsY+1, *HeightPath);
		return false;
	}
	const float* Heights = reinterpret_cast<const float*>(Bytes.GetData());
	for (int32 I = 0; I < Stride * (CellsY + 1); ++I)
	{
		if (!FMath::IsFinite(Heights[I]))
		{
			UE_LOG(LogTemp, Error, TEXT("第 %d 个地形高度无效。"), I);
			return false;
		}
	}
	UHLODLayer* DistantLayer = CreateDistantLayer();
	if (!DistantLayer || !ConfigureStreaming(World->GetWorldPartition(), DistantLayer, OriginX)) return false;
	UMeshPartitionDefinition* Definition = CreateTerrainDefinition(Surface, DistantLayer);
	if (!Definition)
	{
		UE_LOG(LogTemp, Error, TEXT("地形规则资产创建失败，或已有规则引用的材质与本次输入不符。"));
		return false;
	}
	AMeshPartition* Terrain = World->SpawnActor<AMeshPartition>(AMeshPartition::StaticClass(), FTransform::Identity);
	if (!Terrain)
	{
		return false;
	}
	Terrain->SetActorLabel(TEXT("大陆地形"));
	Terrain->SetMeshPartitionDefinition(Definition);
	auto* Editor = NewObject<UMeshPartitionEditorComponent>(Terrain, TEXT("MegaMeshEditorComponent"), RF_Transactional);
	Terrain->SetMeshPartitionComponent(Editor);

	const FVector Size(CellsX * Step * UnitsPerMeter, CellsY * Step * UnitsPerMeter, UnitsPerMeter);
	const auto Sections = FRectangleGeneratorUtils::ComputeSectionInfos({CellsX, CellsY}, {CellsX / SectionSize, CellsY / SectionSize});
	// 官方生成器传入全局 UV，并将返回值乘以 Size.Z 转成引擎单位。
	TFunction<double(FVector2f)> SampleHeight = [Heights, CellsX, Stride](FVector2f UV)
	{
		const int32 X = FMath::Clamp(FMath::RoundToInt(UV.X * CellsX), 0, CellsX);
		const int32 Y = FMath::Clamp(FMath::RoundToInt(UV.Y * CellsY), 0, CellsY);
		return double(Heights[Y * Stride + X]);
	};
	int32 Removed = 0, Created = 0;
	for (const auto& Section : Sections)
	{
		const int32 StartX = Section.IndexXY.X * SectionSize;
		const int32 StartY = Section.IndexXY.Y * SectionSize;
		// 宽图中完全平坦的深海使用共用海床，无需单独生成 Nanite 和 HLOD。
		bool bDeep = bWide;
		for (int32 Y=0; bDeep && Y<=SectionSize; ++Y)
			for (int32 X=0; bDeep && X<=SectionSize; ++X)
				bDeep = FMath::IsNearlyEqual(Heights[(StartY+Y)*Stride+StartX+X], -58.00f, 0.001f);
		if(bDeep) continue;
		UE::Geometry::FDynamicMesh3 Mesh;
		FRectangleGeneratorUtils::GenerateSectionMesh(Mesh, Section, Size, SampleHeight);
		SetSurfaceNormals(Mesh, Heights, StartX, StartY, CellsX);
		if (!CutOpenings(Mesh, Openings, StartX, StartY, Removed)) return false;
		if (!Mesh.TriangleCount()) continue;
		const FVector Center((OriginX + (StartX + SectionSize * 0.50) * Step) * UnitsPerMeter,
			(OriginY + (StartY + SectionSize * 0.50) * Step) * UnitsPerMeter, 0.00);
		AActor* Base = Editor->SpawnBaseModifier(MoveTemp(Mesh), {Surface}, FTransform(Center));
		if (!Base)
		{
			return false;
		}
		Base->SetActorLabel(FString::Printf(TEXT("地形_%02d_%02d"), Section.IndexXY.X + 1, Section.IndexXY.Y + 1));
		Base->SetFolderPath(FName(TEXT("地形基底")));
		Base->MarkPackageDirty();
		++Created;
	}
	Terrain->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("已创建 %d 个地形基底，间距 %.2f 米，%d 处洞口共移除 %d 格。"), Created, Step, Openings.Num(), Removed);
	return Created > 0 && Sections.Num() == (CellsX / SectionSize) * (CellsY / SectionSize);
}
