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
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace ContinentTerrain
{
using namespace UE::MeshPartition;

// 输入为米制世界坐标，行号沿设计图 Y 正方向递增。
constexpr double OriginX = -1152.00, OriginY = -896.00, Step = 5.00;
constexpr double UnitsPerMeter = 100.00;
constexpr int32 CellsX = 1024, CellsY = 1280, SectionSize = 128;
constexpr int32 Stride = CellsX + 1;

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

// 使用引擎自带的转换器，同一正式区块同时生成 Nanite 网格和精确的三角形碰撞。
static UTransformerPipeline* CreateTerrainPipeline()
{
	const TCHAR* Path = TEXT("/Game/项目内容/勇者大陆/地形构建");
	if (FPackageName::DoesPackageExist(Path))
	{
		return LoadObject<UTransformerPipeline>(nullptr, TEXT("/Game/项目内容/勇者大陆/地形构建.地形构建"));
	}
	UScriptStruct* RenderType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.StaticMeshTransformer"));
	UScriptStruct* CollisionType = FindObject<UScriptStruct>(nullptr, TEXT("/Script/MeshPartitionEditor.CollisionTransformer"));
	if (!RenderType || !CollisionType)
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
	Transformers.Emplace_GetRef().InitializeAsScriptStruct(RenderType);
	Transformers.Emplace_GetRef().InitializeAsScriptStruct(CollisionType);
	return SaveNewAsset(Pipeline) ? Pipeline : nullptr;
}

// 预览使用原生动态网格，正式数据由世界分区构建器生成。材质按世界坐标取样，无需烘焙权重贴图。
static UMeshPartitionDefinition* CreateTerrainDefinition(UMaterialInterface* Surface)
{
	const TCHAR* Path = TEXT("/Game/项目内容/勇者大陆/地形规则");
	if (FPackageName::DoesPackageExist(Path))
	{
		auto* Existing = LoadObject<UMeshPartitionDefinition>(nullptr, TEXT("/Game/项目内容/勇者大陆/地形规则.地形规则"));
		return Existing && Existing->GetMaterial() == Surface ? Existing : nullptr;
	}
	UTransformerPipeline* Pipeline = CreateTerrainPipeline();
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
static void SetSurfaceNormals(UE::Geometry::FDynamicMesh3& Mesh, const float* Heights, int32 StartX, int32 StartY)
{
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
}

// 从按行排列的小端单精度米制高度生成可编辑的分区基底。调用方统一保存地图和外部 Actor。
bool BuildContinentTerrain(UWorld* World, UMaterialInterface* Surface, const FString& HeightPath)
{
	using namespace ContinentTerrain;
	if (!World || !World->GetWorldPartition() || !Surface)
	{
		UE_LOG(LogTemp, Error, TEXT("地形创建需要世界分区关卡和地表材质。"));
		return false;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *HeightPath) || Bytes.Num() != Stride * (CellsY + 1) * sizeof(float))
	{
		UE_LOG(LogTemp, Error, TEXT("高度文件尺寸不符合 1025 × 1281 个单精度样本。%s"), *HeightPath);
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
	UMeshPartitionDefinition* Definition = CreateTerrainDefinition(Surface);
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
	TFunction<double(FVector2f)> SampleHeight = [Heights](FVector2f UV)
	{
		const int32 X = FMath::Clamp(FMath::RoundToInt(UV.X * CellsX), 0, CellsX);
		const int32 Y = FMath::Clamp(FMath::RoundToInt(UV.Y * CellsY), 0, CellsY);
		return double(Heights[Y * Stride + X]);
	};
	for (const auto& Section : Sections)
	{
		UE::Geometry::FDynamicMesh3 Mesh;
		FRectangleGeneratorUtils::GenerateSectionMesh(Mesh, Section, Size, SampleHeight);
		const int32 StartX = Section.IndexXY.X * SectionSize;
		const int32 StartY = Section.IndexXY.Y * SectionSize;
		SetSurfaceNormals(Mesh, Heights, StartX, StartY);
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
	}
	Terrain->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("已创建 %d 个地形基底，间距 %.2f 米。"), Sections.Num(), Step);
	return Sections.Num() == (CellsX / SectionSize) * (CellsY / SectionSize);
}
