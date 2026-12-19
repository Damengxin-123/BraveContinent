#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/HLOD/HLODSourceActors.h"

namespace WideSeams
{
// 宽图的原始采样格、区块尺寸与米制坐标。
constexpr int32 Width = 2561, Height = 3201, Side = 128, Coarse = 4;
constexpr double West = -10112.00, North = -1536.00, Step = 10.00, Skirt = 5.00;
constexpr double Units = 100.00, Span = Side * Step;
constexpr int32 TriangleCount = 3704;

// 每项只涉及原生生成的单块地形 HLOD 及其所属包。
struct FTile
{
	AWorldPartitionHLOD* Actor; // 保留原分区和重建策略。
	UStaticMeshComponent* Component; // 保留当前组件与材质实例。
	FIntPoint Coord; // 从网格中心还原的列号和行号。
};

// 内部采用 40.00 米网格，边缘采用 10.00 米原始顶点。首尾区块共边完全一致。
static FMeshDescription Describe(const FTile& Tile, const float* Heights)
{
	FMeshDescription Mesh;
	FStaticMeshAttributes Attr(Mesh);
	Attr.Register();
	Mesh.ReserveNewVertices(2109);
	Mesh.ReserveNewVertexInstances(2109);
	Mesh.ReserveNewTriangles(TriangleCount);
	Mesh.ReserveNewPolygons(TriangleCount);
	Mesh.ReserveNewEdges(6100);
	auto Positions = Attr.GetVertexPositions();
	auto Normals = Attr.GetVertexInstanceNormals();
	auto Tangents = Attr.GetVertexInstanceTangents();
	auto Signs = Attr.GetVertexInstanceBinormalSigns();
	auto UVs = Attr.GetVertexInstanceUVs();
	UVs.SetNumChannels(1);
	const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
	const auto& Slot = Tile.Component->GetStaticMesh()->GetStaticMaterials()[0];
	Attr.GetPolygonGroupMaterialSlotNames()[Group] = Slot.ImportedMaterialSlotName.IsNone() ? Slot.MaterialSlotName : Slot.ImportedMaterialSlotName;
	const FTransform Transform = Tile.Component->GetComponentTransform();
	TMap<int32, FVertexInstanceID> Points;
	Points.Reserve(2109);

	// 跨区块读取相邻高度求同一法线，裙边使用上缘法线以免形成可见深色条带。
	auto Vertex = [&](FIntPoint P, bool bLower = false)
	{
		const int32 Key = (P.Y * (Side + 1) + P.X) * 2 + int32(bLower);
		if (const auto* Found = Points.Find(Key)) return *Found;
		const int32 X = Tile.Coord.X * Side + P.X, Y = Tile.Coord.Y * Side + P.Y;
		const int32 L = FMath::Max(0, X-1), R = FMath::Min(Width-1, X+1);
		const int32 B = FMath::Max(0, Y-1), T = FMath::Min(Height-1, Y+1);
		const double Dx = (Heights[Y*Width+R] - Heights[Y*Width+L]) / ((R-L) * Step);
		const double Dy = (Heights[T*Width+X] - Heights[B*Width+X]) / ((T-B) * Step);
		const double Z = Heights[Y*Width+X] - (bLower ? Skirt : 0.00);
		const FVector World = FVector(West + X * Step, North + Y * Step, Z) * Units;
		const FVertexID Id = Mesh.CreateVertex();
		const FVertexInstanceID V = Mesh.CreateVertexInstance(Id);
		Positions[Id] = FVector3f(Transform.InverseTransformPosition(World));
		Normals[V] = FVector3f(Transform.InverseTransformVectorNoScale(FVector(-Dx, -Dy, 1.00)).GetSafeNormal());
		Tangents[V] = FVector3f(Transform.InverseTransformVectorNoScale(FVector(1.00, 0.00, Dx)).GetSafeNormal());
		Signs[V] = 1.00f;
		// 裙边 UV 向外展开，避免零面积贴图三角形。地表材质实际按世界坐标采样。
		const float U = X + (bLower && P.X == 0 ? -0.50f : bLower && P.X == Side ? 0.50f : 0.00f);
		const float VCoord = Y + (bLower && P.Y == 0 ? -0.50f : bLower && P.Y == Side ? 0.50f : 0.00f);
		UVs.Set(V, 0, FVector2f(U / (Width-1), VCoord / (Height-1)));
		Points.Add(Key, V);
		return V;
	};
	// 顶面绕序和引擎原生矩形地形相同。
	auto Triangle = [&](FVertexInstanceID A, FVertexInstanceID B, FVertexInstanceID C)
	{
		const FVertexInstanceID Face[] = {A, B, C};
		Mesh.CreateTriangle(Group, Face);
	};
	for (int32 Y = 0; Y < Side; Y += Coarse)
	{
		for (int32 X = 0; X < Side; X += Coarse)
		{
			const FIntPoint Corner[] = {{X,Y}, {X,Y+Coarse}, {X+Coarse,Y+Coarse}, {X+Coarse,Y}};
			const bool Border[] = {X==0, Y+Coarse==Side, X+Coarse==Side, Y==0};
			if (!Border[0] && !Border[1] && !Border[2] && !Border[3])
			{
				Triangle(Vertex(Corner[0]), Vertex(Corner[1]), Vertex(Corner[2]));
				Triangle(Vertex(Corner[0]), Vertex(Corner[2]), Vertex(Corner[3]));
				continue;
			}
			const auto Middle = Vertex({X + Coarse/2, Y + Coarse/2});
			// 边缘单元从中心连成扇形。只有外沿细分，内沿与相邻粗网格直接拼合。
			for (int32 E = 0; E < 4; ++E)
			{
				const int32 N = Border[E] ? Coarse : 1;
				const FIntPoint Delta = (Corner[(E+1)%4] - Corner[E]) / N;
				for (int32 K = 0; K < N; ++K)
				{
					const FIntPoint A = Corner[E] + Delta * K, B = A + Delta;
					const auto P = Vertex(A), Q = Vertex(B);
					Triangle(Middle, P, Q);
					if (Border[E])
					{
						const auto BottomP = Vertex(A, true), BottomQ = Vertex(B, true);
						Triangle(P, BottomP, BottomQ);
						Triangle(P, BottomQ, Q);
					}
				}
			}
		}
	}
	return Mesh;
}

// 只修改生成器自己的外部包，绝不保存主关卡、近景或独立用户资产。
static bool SaveGenerated(UPackage* Package)
{
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Standalone;
	if (UPackage::SavePackage(Package, nullptr, *Filename, Args)) return true;
	UE_LOG(LogTemp, Error, TEXT("Seams 保存失败 %s"), *Filename);
	return false;
}

// 校验已载入的全部目标，再分批重建 LOD0。原生 Actor、流送单元和 HLOD 哈希保持不变。
static void Repair()
{
	UWorld* W = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!W || !W->GetWorldPartition() || !W->GetWorldSettings()->ActorHasTag(TEXT("大陆宽版"))
		|| W->GetPackage()->GetName() != TEXT("/Game/项目内容/关卡/勇者大陆地图"))
	{
		UE_LOG(LogTemp, Error, TEXT("Seams 需要打开宽版勇者大陆地图。"));
		return;
	}
	// 统一大陆关卡不再使用独立岛屿或旧高度图生成地表。
	if (W->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆"))) return;
	TArray<uint8> Bytes;
	const FString File = FPaths::ProjectSavedDir() / TEXT("WideWorld/height.bin");
	if (!FFileHelper::LoadFileToArray(Bytes, *File) || Bytes.Num() != Width*Height*sizeof(float))
	{
		UE_LOG(LogTemp, Error, TEXT("Seams 高程数据不完整。"));
		return;
	}
	const float* Heights = reinterpret_cast<const float*>(Bytes.GetData());
	for (int32 I = 0; I < Width*Height; ++I)
		if (!FMath::IsFinite(Heights[I])) return;
	auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地表.地表"));
	auto* Layer = LoadObject<UHLODLayer>(nullptr, TEXT("/Game/项目内容/勇者大陆/大世界/地形远景.地形远景"));
	if (!Surface || !Layer) return;
	TArray<FTile> Tiles;
	TSet<FIntPoint> Seen;
	for (TActorIterator<AWorldPartitionHLOD> It(W); It; ++It)
	{
		auto* Actor = *It;
		if (!Actor->GetSourceActors() || Actor->GetSourceActors()->GetHLODLayer() != Layer) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		for (auto* Part : Parts)
		{
			UStaticMesh* Mesh = Part->GetStaticMesh();
			if (!Mesh || !Part->GetMaterial(0) || Part->GetMaterial(0)->GetMaterial() != Surface->GetMaterial()) continue;
			const auto Transform = Part->GetComponentTransform();
			const FBox Box = Mesh->GetBoundingBox().TransformBy(Transform);
			const FVector Center = Box.GetCenter() / Units, Size = Box.GetSize() / Units;
			const int32 X = FMath::FloorToInt((Center.X-West)/Span), Y = FMath::FloorToInt((Center.Y-North)/Span);
			const FIntPoint Tile(X, Y);
			// 防止错改跨区块合并网格、手工替换的资产或超出地图范围的对象。
			if (X < 0 || X >= 20 || Y < 0 || Y >= 25 || Seen.Contains(Tile)
				|| FMath::Abs(Size.X-Span) > 80.00 || FMath::Abs(Size.Y-Span) > 80.00
				|| FMath::Abs(Center.X-West-(X+0.50)*Span) > 40.00 || FMath::Abs(Center.Y-North-(Y+0.50)*Span) > 40.00
				|| !Transform.GetScale3D().Equals(FVector::OneVector, 0.00001)
				|| Actor->GetPackage() == W->GetPackage() || Mesh->GetPackage() != Actor->GetHLODResourcesPackage()
				|| Mesh->GetNumSourceModels() != 1 || Mesh->GetStaticMaterials().IsEmpty())
			{
				UE_LOG(LogTemp, Error, TEXT("Seams 网格校验失败 %s (%d,%d) %s"), *Mesh->GetPathName(), X, Y, *Size.ToString());
				return;
			}
			Seen.Add(Tile);
			Tiles.Add({Actor, Part, Tile});
		}
	}
	UE_LOG(LogTemp, Display, TEXT("Seams loaded %d terrain HLODs"), Tiles.Num());
	if (Tiles.IsEmpty()) return;
	for (int32 Begin = 0; Begin < Tiles.Num(); Begin += 24)
	{
		const int32 End = FMath::Min(Begin + 24, Tiles.Num());
		TArray<UStaticMesh*> Meshes;
		for (int32 I = Begin; I < End; ++I)
		{
			const auto& Tile = Tiles[I];
			UStaticMesh* Mesh = Tile.Component->GetStaticMesh();
			Tile.Actor->GetPackage()->FullyLoad();
			Mesh->GetPackage()->FullyLoad();
			Meshes.Add(Mesh);
		}
		FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
		for (int32 I = Begin; I < End; ++I)
		{
			const auto& Tile = Tiles[I];
			UStaticMesh* Mesh = Tile.Component->GetStaticMesh();
			FMeshDescription Description = Describe(Tile, Heights);
			if (Description.Triangles().Num() != TriangleCount) return;
			auto& Build = Mesh->GetSourceModel(0).BuildSettings;
			Build.bRecomputeNormals = false;
			Build.bRecomputeTangents = false;
			Build.bGenerateLightmapUVs = false;
			Build.bUseFullPrecisionUVs = true;
			Build.bUseHighPrecisionTangentBasis = true;
			Mesh->CreateMeshDescription(0, MoveTemp(Description));
			UStaticMesh::FCommitMeshDescriptionParams Commit;
			Commit.bUseHashAsGuid = true;
			Mesh->CommitMeshDescription(0, Commit);
			Tile.Component->SetCollisionProfileName(TEXT("NoCollision"));
			Tile.Component->SetCastShadow(false);
			Tile.Actor->MarkPackageDirty();
		}
		UStaticMesh::BatchBuild(Meshes, true);
		FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
		for (int32 I = Begin; I < End; ++I)
		{
			const auto& Tile = Tiles[I];
			UStaticMesh* Mesh = Tile.Component->GetStaticMesh();
			if (Mesh->GetNumTriangles(0) != TriangleCount)
			{
				UE_LOG(LogTemp, Error, TEXT("Seams LOD0 三角形数错误 %s"), *Mesh->GetPathName());
				return;
			}
			if (Mesh->GetPackage() != Tile.Actor->GetPackage() && !SaveGenerated(Mesh->GetPackage())) return;
			if (!SaveGenerated(Tile.Actor->GetPackage())) return;
		}
		UE_LOG(LogTemp, Display, TEXT("Seams saved %d / %d"), End, Tiles.Num());
	}
	UE_LOG(LogTemp, Display, TEXT("Seams OK %d"), Tiles.Num());
}

// 一次性修补已载入的远景；重新强制构建官方 HLOD 后可再次运行。
static FAutoConsoleCommand Command(TEXT("Continent.Seams"), TEXT("对齐宽版地形远景接缝"), FConsoleCommandDelegate::CreateStatic(&Repair));
}
