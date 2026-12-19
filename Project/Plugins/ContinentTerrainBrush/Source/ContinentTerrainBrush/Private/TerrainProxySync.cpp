#include "TerrainProxySync.h"
#include "CompactTerrainSurface.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/HLOD/HLODSourceActors.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "DynamicMeshToMeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "StaticMeshCompiler.h"

namespace ContinentProxy
{
using namespace UE::Geometry;
using UE::MeshPartition::UMeshProviderModifier;

bool IsDedicated(const FBox& A, const FBox& B)
{
    const double Tolerance = FMath::Max(200.0, FMath::Min(A.GetSize().X, A.GetSize().Y) * 0.035);
    return FVector::Dist2D(A.Min,B.Min) < Tolerance && FVector::Dist2D(A.Max,B.Max) < Tolerance;
}

TArray<UStaticMeshComponent*> Find(UMeshProviderModifier* Base)
{
    TArray<UStaticMeshComponent*> Result;
    const auto Boxes = Base->ComputeBounds();
    if (Boxes.IsEmpty()) return Result;
    const AActor* Owner = Base->GetOwner();
    const FName LayerName = Owner->ActorHasTag(TEXT("近岸碎岛基底")) ? TEXT("碎岛远景")
        : Owner->ActorHasTag(TEXT("群岛基底")) ? TEXT("群岛远景") : TEXT("地形远景");
    for (TActorIterator<AWorldPartitionHLOD> It(Base->GetWorld()); It; ++It)
    {
        const auto* Actors = It->GetSourceActors();
        const auto* Layer = Actors ? Actors->GetHLODLayer() : nullptr;
        if (!Layer || Layer->GetFName() != LayerName) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
        for (auto* Part : Parts)
        {
            UStaticMesh* Mesh = Part->GetStaticMesh();
            if (!Mesh || Mesh->GetNumSourceModels() != 1 || Mesh->GetStaticMaterials().Num() != 1 ||
                Mesh->GetPackage() != It->GetHLODResourcesPackage()) continue;
            const FBox B = Part->Bounds.GetBox();
            if (LayerName == FName(TEXT("地形远景")) ? IsDedicated(Boxes[0], B) : Boxes[0].IntersectXY(B))
                Result.Add(Part);
        }
    }
    return Result;
}

/** 给大陆外边缘补回原远景的 5.00 米裙边，沿用顶面法线和材质。 */
static void AddSkirt(FMeshDescription& Mesh, FVector3f Down)
{
    FStaticMeshAttributes A(Mesh);
    auto Pos = A.GetVertexPositions();
    auto Normal = A.GetVertexInstanceNormals();
    auto UV = A.GetVertexInstanceUVs();
    auto Tangent = A.GetVertexInstanceTangents();
    auto Sign = A.GetVertexInstanceBinormalSigns();
    TMap<FVertexID,FVertexID> Bottom;
    TArray<FEdgeID> Boundary;
    for (FEdgeID E : Mesh.Edges().GetElementIDs())
        if (Mesh.GetNumEdgeConnectedTriangles(E) == 1) Boundary.Add(E);
    for (FEdgeID E : Boundary)
    {
        const FTriangleID Face = Mesh.GetEdgeConnectedTriangleIDs(E)[0];
        const auto Corners = Mesh.GetTriangleVertexInstances(Face);
        for (int32 I = 0; I < 3; ++I)
        {
            const FVertexInstanceID P = Corners[I], Q = Corners[(I+1)%3];
            if (Mesh.GetVertexInstancePairEdge(P,Q) != E) continue;
            const auto Lower = [&](FVertexInstanceID VI)
            {
                const FVertexID V = Mesh.GetVertexInstanceVertex(VI);
                if (!Bottom.Contains(V))
                {
                    const FVector3f Position = Pos[V] + Down;
                    const auto New = Mesh.CreateVertex();
                    Pos[New] = Position;
                    Bottom.Add(V,New);
                }
                const auto New = Mesh.CreateVertexInstance(Bottom[V]);
                Normal[New] = Normal[VI]; Tangent[New] = Tangent[VI]; Sign[New] = Sign[VI];
                for (int32 C = 0; C < UV.GetNumChannels(); ++C) UV.Set(New,C,UV.Get(VI,C));
                return New;
            };
            const auto L = Lower(P), R = Lower(Q);
            const auto Group = Mesh.GetTrianglePolygonGroup(Face);
            const FVertexInstanceID First[] = {Q,P,L}, Second[] = {Q,L,R};
            Mesh.CreateTriangle(Group,First);
            Mesh.CreateTriangle(Group,Second);
            break;
        }
    }
}

/** 垂直采样共享远景覆盖到的基底三角形，岛外返回空值。 */
static TOptional<double> Sample(const FDynamicMeshAABBTree3& Tree, const FTransform& T, FVector World, double Top)
{
    World.Z = Top;
    const FRay3d Ray(T.InverseTransformPosition(World), T.InverseTransformVector(FVector(0,0,-1)).GetSafeNormal());
    double Distance;
    int32 Triangle;
    if (!Tree.FindNearestHitTriangle(Ray, Distance, Triangle)) return {};
    return T.TransformPosition(Ray.PointAt(Distance)).Z;
}

void Update(UMeshProviderModifier* Base, const FDynamicMesh3* Before, const FDynamicMesh3& After, bool bCompact)
{
    const FTransform T = Base->GetComponentTransform();
    const auto Boxes = Base->ComputeBounds();
    if (Boxes.IsEmpty()) return;
    for (auto* Part : Find(Base))
    {
        UStaticMesh* Asset = Part->GetStaticMesh();
        FStaticMeshCompilingManager::Get().FinishCompilation({Asset});
        const FMeshDescription* Existing = Asset->GetMeshDescription(0);
        if (!Existing) continue;
        FMeshDescription Result;
        const FTransform P = Part->GetComponentTransform();
        if (IsDedicated(Boxes[0], Part->Bounds.GetBox()))
        {
            FStaticMeshAttributes A(Result);
            A.Register();
            FDynamicMesh3 Coarse;
            const bool bReduced = bCompact && CompactTerrainSurface(After, Coarse);
            FDynamicMeshToMeshDescription().Convert(bReduced ? &Coarse : &After, Result, true);
            FStaticMeshOperations::ApplyTransform(Result, T.ToMatrixWithScale() * P.ToInverseMatrixWithScale(), true);
            const auto& Slot = Asset->GetStaticMaterials()[0];
            for (auto Group : Result.PolygonGroups().GetElementIDs())
                A.GetPolygonGroupMaterialSlotNames()[Group] = Slot.ImportedMaterialSlotName.IsNone() ? Slot.MaterialSlotName : Slot.ImportedMaterialSlotName;
            FStaticMeshOperations::ComputeTriangleTangentsAndNormals(Result);
            FStaticMeshOperations::ComputeTangentsAndNormals(Result, EComputeNTBsFlags::Tangents);
            AddSkirt(Result, FVector3f(P.InverseTransformVector(FVector(0,0,-500.00))));
        }
        else
        {
            Result = *Existing;
            FStaticMeshAttributes A(Result);
            auto Pos = A.GetVertexPositions();
            FDynamicMeshAABBTree3 Current(&After,true);
            TUniquePtr<FDynamicMeshAABBTree3> Old;
            if (Before) Old = MakeUnique<FDynamicMeshAABBTree3>(Before,true);
            const double Top = FMath::Max(Boxes[0].Max.Z, FBox(FAxisAlignedBox3d(After.GetBounds(),T)).Max.Z) + 100.0;
            bool bChanged = false;
            for (auto Id : Result.Vertices().GetElementIDs())
            {
                FVector W = P.TransformPosition(FVector(Pos[Id]));
                if (!Boxes[0].IsInsideOrOnXY(W)) continue;
                const auto Z = Sample(Current,T,W,Top);
                if (!Z) continue;
                const auto Prev = Old ? Sample(*Old,T,W,Top) : TOptional<double>(W.Z);
                if (!Prev || FMath::Abs(*Z - *Prev) < 0.01) continue;
                W.Z += *Z - *Prev;
                Pos[Id] = FVector3f(P.InverseTransformPosition(W));
                bChanged = true;
            }
            if (!bChanged) continue;
            FStaticMeshOperations::ComputeTriangleTangentsAndNormals(Result);
            FStaticMeshOperations::ComputeTangentsAndNormals(Result, EComputeNTBsFlags::Normals | EComputeNTBsFlags::Tangents);
        }
        Asset->SetFlags(RF_Transactional);
        Asset->Modify();
        Asset->ModifyMeshDescription(0);
        Asset->CreateMeshDescription(0,MoveTemp(Result));
        Asset->CommitMeshDescription(0);
        Asset->PostEditChange();
        Asset->MarkPackageDirty();
        Part->GetOwner()->MarkPackageDirty();
        UE_LOG(LogTemp,Display,TEXT("地形远景同步 %s -> %s"),*Base->GetOwner()->GetActorLabel(),*Asset->GetPathName());
    }
}
}
