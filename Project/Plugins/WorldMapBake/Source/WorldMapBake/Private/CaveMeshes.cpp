// 地下城几何和远景树冠只在建图时生成，游戏直接加载静态网格资产。
#include "Engine/StaticMesh.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "UObject/SavePackage.h"

namespace TourGeometry
{
// 闭合几何的编辑器输入，面序与 UE 的顺时针正面约定一致。
struct FShape
{
	TArray<FVector3f> Positions; // 保留输入的米制局部位置，提交网格时统一换算。
	TArray<FIntVector> Faces;    // 三角形对应的三个位置索引。
};

// 检查清单的点、面与索引，拒绝不完整数据。
static bool ReadShape(const FJsonObject& Object, FShape& Out)
{
	using FArray = TArray<TSharedPtr<FJsonValue>>;
	const FArray* Points = nullptr;
	const FArray* Faces = nullptr;
	if (!Object.TryGetArrayField(TEXT("verts"), Points) ||
		!Object.TryGetArrayField(TEXT("faces"), Faces) || Points->Num() < 4 || Faces->Num() < 4)
	{
		return false;
	}
	for (const auto& Value : *Points)
	{
		const FArray* XYZ = nullptr;
		FVector3f V;
		if (!Value->TryGetArray(XYZ) || XYZ->Num() != 3) return false;
		for (int32 K = 0; K < 3; ++K)
		{
			if (!(*XYZ)[K]->TryGetNumber(V[K]) || !FMath::IsFinite(V[K])) return false;
		}
		Out.Positions.Add(V);
	}
	for (const auto& Value : *Faces)
	{
		const FArray* Indices = nullptr;
		FIntVector Tri;
		if (!Value->TryGetArray(Indices) || Indices->Num() != 3) return false;
		for (int32 K = 0; K < 3; ++K)
		{
			if (!(*Indices)[K]->TryGetNumber(Tri[K]) || !Out.Positions.IsValidIndex(Tri[K])) return false;
		}
		Out.Faces.Add(Tri);
	}
	return true;
}

// 两层六边形与上下极点形成 24 个三角面，局部包围盒宽、高均为 1.00 米。
static FShape Crown(bool bPine)
{
	FShape Shape;
	Shape.Positions.Emplace(0.0f, 0.0f, 0.0f);
	Shape.Positions.Emplace(0.0f, 0.0f, 1.0f);
	for (int32 Ring = 0; Ring < 2; ++Ring)
	{
		const float Radius = Ring == 0 ? 0.50f : (bPine ? 0.28f : 0.44f);
		const float Elevation = Ring == 0 ? (bPine ? 0.12f : 0.36f) : (bPine ? 0.56f : 0.76f);
		for (int32 K = 0; K < 6; ++K)
		{
			const float A = K * PI / 3.0f;
			Shape.Positions.Emplace(FMath::Cos(A) * Radius, FMath::Sin(A) * Radius / 0.8660254f, Elevation);
		}
	}
	for (int32 K = 0; K < 6; ++K)
	{
		const int32 A = 2 + K, B = 2 + (K + 1) % 6;
		Shape.Faces.Emplace(0, A, B);
		Shape.Faces.Emplace(A, B + 6, B);
		Shape.Faces.Emplace(A, A + 6, B + 6);
		Shape.Faces.Emplace(1, B + 6, A + 6);
	}
	return Shape;
}

// 逐面法线表现切割的晶体与岩石，独立的 UV 三角形保证切线基不退化。
static bool SaveShape(const TCHAR* Name, const FShape& Shape, bool bCollision)
{
	const FString Path = FString(TEXT("/Game/项目内容/勇者大陆/大世界/")) + Name;
	if (FPackageName::DoesPackageExist(Path))
	{
		const FString ObjectPath = Path + TEXT(".") + Name;
		return LoadObject<UStaticMesh>(nullptr, *ObjectPath) != nullptr;
	}
	FMeshDescription Desc;
	FStaticMeshAttributes Attr(Desc);
	Attr.Register();
	const FName Slot(TEXT("彩绘"));
	const FPolygonGroupID Group = Desc.CreatePolygonGroup();
	Attr.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	auto UVs = Attr.GetVertexInstanceUVs();
	UVs.SetNumChannels(1);
	TArray<FVertexID> Vertices;
	for (const FVector3f& Pos : Shape.Positions)
	{
		FVertexID V = Desc.CreateVertex();
		Attr.GetVertexPositions()[V] = Pos * 100.0f;
		Vertices.Add(V);
	}
	const int32 Grid = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Shape.Faces.Num())));
	for (int32 I = 0; I < Shape.Faces.Num(); ++I)
	{
		const auto& Face = Shape.Faces[I];
		const FVector3f A = Shape.Positions[Face.X];
		const FVector3f Edge = Shape.Positions[Face.Y] - A;
		const FVector3f Normal = FVector3f::CrossProduct(Shape.Positions[Face.Z] - A, Edge).GetSafeNormal();
		if (Normal.IsNearlyZero()) return false;
		const FVector3f Tangent = Edge.GetSafeNormal();
		FVertexInstanceID Corners[3];
		for (int32 K = 0; K < 3; ++K)
		{
			const FVertexInstanceID V = Desc.CreateVertexInstance(Vertices[Face[K]]);
			Attr.GetVertexInstanceNormals()[V] = Normal;
			Attr.GetVertexInstanceTangents()[V] = Tangent;
			Attr.GetVertexInstanceBinormalSigns()[V] = -1.0f;
			Attr.GetVertexInstanceColors()[V] = FVector4f(1,1,1,1);
			UVs.Set(V,0,FVector2f((I % Grid + (K == 1 ? 0.93f : 0.07f)) / Grid,
				(I / Grid + (K == 2 ? 0.93f : 0.07f)) / Grid));
			Corners[K] = V;
		}
		Desc.CreateTriangle(Group, MakeArrayView(Corners));
	}

	UPackage* Package = CreatePackage(*Path);
	auto* Mesh = NewObject<UStaticMesh>(Package, FName(Name), RF_Public | RF_Standalone | RF_Transactional);
	Mesh->InitResources();
	Mesh->SetLightingGuid();
	Mesh->SetLightMapCoordinateIndex(0);
	Mesh->GetStaticMaterials().Emplace(UMaterial::GetDefaultMaterial(MD_Surface), Slot, Slot);
	FStaticMeshSourceModel& Source = Mesh->AddSourceModel();
	Source.BuildSettings.bRecomputeNormals = false;
	Source.BuildSettings.bRecomputeTangents = false;
	Source.BuildSettings.bGenerateLightmapUVs = false;
	Source.BuildSettings.bGenerateDistanceFieldAsIfTwoSided = bCollision;
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	Mesh->CommitMeshDescription(0);
	FMeshSectionInfo Section;
	Section.MaterialIndex = 0;
	Section.bEnableCollision = bCollision;
	Mesh->GetSectionInfoMap().Set(0,0,Section);
	Mesh->GetOriginalSectionInfoMap().Set(0,0,Section);
	Mesh->CreateBodySetup();
	UBodySetup* Body = Mesh->GetBodySetup();
	// 拱肋与环的中心必须可通行，内部面也接受射线和角色碰撞。
	Body->CollisionTraceFlag = bCollision ? CTF_UseComplexAsSimple : CTF_UseSimpleAsComplex;
	Body->bDoubleSidedGeometry = bCollision;
	Body->DefaultInstance.SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	if (!bCollision) Mesh->MarkAsNotHavingNavigationData();
	Mesh->SetImportVersion(EImportStaticMeshVersion::LastVersion);
	Mesh->Build(false);
	FStaticMeshCompilingManager::Get().FinishCompilation({Mesh});
	if (bCollision) Body->CreatePhysicsMeshes();
	FAssetRegistryModule::AssetCreated(Mesh);
	Mesh->MarkPackageDirty();
	const FString File = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Package, Mesh, *File, Args);
}
}

// 从本次地图的工作目录建造原型。已入库的同名资产直接复用。
bool CreateTourMeshes(const FString& Folder)
{
	using namespace TourGeometry;
	FString Input;
	TSharedPtr<FJsonObject> Objects;
	if (!FFileHelper::LoadFileToString(Input, *(Folder / TEXT("meshes.json"))) ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Input), Objects) || !Objects.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("读取地下城网格清单失败。"));
		return false;
	}
	for (const TCHAR* Name : {TEXT("星殿拱肋"),TEXT("星环"),TEXT("晶石"),TEXT("星徽"),TEXT("裂岩甲"),TEXT("裂岩乙")})
	{
		const TSharedPtr<FJsonObject>* Data = nullptr;
		FShape Model;
		if (!Objects->TryGetObjectField(Name, Data) || !ReadShape(**Data, Model) || !SaveShape(Name, Model, true))
		{
			UE_LOG(LogTemp, Error, TEXT("建造地下城网格 %s 失败。"), Name);
			return false;
		}
	}
	return SaveShape(TEXT("树冠"), Crown(false), false) && SaveShape(TEXT("松冠"), Crown(true), false);
}
