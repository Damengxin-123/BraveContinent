#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "MeshPartitionCollisionComponent.h"
#include "MeshPartitionCompiledSection.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/HLOD/HLODSourceActors.h"
#include "StaticMeshAttributes.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "MeshPartition.h"
#include "MeshPartitionEditorComponent.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/RuntimeHashSet/WorldPartitionRuntimeHashSet.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/WorldSettings.h"

namespace UnifyIslandTerrain
{
using namespace UE::Geometry;
using namespace UE::MeshPartition;
// 大陆原有世界坐标、分块尺寸和水下过渡宽度，单位米。
constexpr double West = -10112.00, North = -1536.00, Span = 1280.00, Cell = 10.00, Apron = 60.00;
// 横向和纵向的世界分区数量。
constexpr int32 CountX = 20, CountY = 25;

/** 单座原生岛屿的平面三角网及其真实标高。 */
struct FIsland
{
    FDynamicMesh3 Footprint; // 统一到世界米制坐标的平面三角形。
    TArray<double> Heights; // 按平面顶点编号对应的已编辑高度。
    FBox2D Bounds{ForceInit}; // 包含水下过渡的影响边界。
    TUniquePtr<FDynamicMeshAABBTree3> Tree; // 平面三角形的距离查询索引。
    int32 Density = 2; // 大岛进一步细分至 5.00 米，碎岛至 1.25 米。
    /** 合并同一座岛的全部源块，区块之间不会生成假岸坡。 */
    bool Append(const UMeshProviderModifier* Source)
    {
        const auto& Mesh = *Source->GetMesh();
        TArray<int32> IDs;
        IDs.SetNum(Mesh.MaxVertexID());
        for (int32 V : Mesh.VertexIndicesItr())
        {
            const FVector P = Source->GetComponentTransform().TransformPosition(Mesh.GetVertex(V)) / 100.00;
            if (P.ContainsNaN()) return false;
            IDs[V] = Footprint.AppendVertex(FVector(P.X,P.Y,0));
            Heights.Add(P.Z);
            Bounds += FVector2D(P.X,P.Y);
        }
        for (int32 Id : Mesh.TriangleIndicesItr())
        {
            const auto T = Mesh.GetTriangle(Id);
            if (Footprint.AppendTriangle(IDs[T.A],IDs[T.B],IDs[T.C]) < 0) return false;
        }
        return true;
    }
    /** 读取岛内真实三角面；沿水下外边界平缓接回原地表。 */
    double Surface(FVector2D XY, double Base) const
    {
        if (!Bounds.IsInsideOrOn(XY)) return Base;
        const FVector P(XY.X,XY.Y,0);
        double D2;
        const int32 Id = Tree->FindNearestTriangle(P,D2);
        if (Id < 0 || D2 >= Apron*Apron) return Base;
        const auto Query = TMeshQueries<FDynamicMesh3>::TriangleDistance(Footprint,Id,P);
        const auto B = Query.TriangleBaryCoords;
        const auto T = Footprint.GetTriangle(Id);
        const double Z = B.X*Heights[T.A]+B.Y*Heights[T.B]+B.Z*Heights[T.C];
        const double U = 1.0 - FMath::Sqrt(D2)/Apron;
        return FMath::Max(Base,FMath::Lerp(Base,Z,U*U*(3.0-2.0*U)));
    }
};

/** 采样点携带原大陆的世界标高和单位法线。 */
struct FPoint
{
    FVector P; // 世界位置，单位米。
    FVector N; // 编辑源的顶面法线。
    /** 沿原始边线线性插值。 */
    static FPoint Mix(const FPoint& A,const FPoint& B,double T)
    { return {FMath::Lerp(A.P,B.P,T),FMath::Lerp(A.N,B.N,T)}; }
};

/** 某一大陆区块的单层输出和顶点索引。 */
struct FTile
{
    FVector Center; // 区块原点，单位米。
    FDynamicMesh3 Mesh; // 单一顶面，不含海底重叠层。
    TArray<FIsland*> Islands; // 影响本块及边缘邻格的岛屿。
    TMap<FIntPoint,int32> Points; // 按毫米以下精度复用公共顶点。
    TMap<FIntPoint,int32> Counts; // 已计算的十米单元细分率。
    bool bValid = true; // 检查源是否为单值高度场和流形。
    /** 查询相邻单元也能复现的细分率。 */
    int32 Density(FVector2D P)
    {
        const FIntPoint Key(FMath::FloorToInt((P.X-West)/Cell),FMath::FloorToInt((P.Y-North)/Cell));
        if (auto* Old=Counts.Find(Key)) return *Old;
        const FVector2D Corner(West+Key.X*Cell,North+Key.Y*Cell);
        const FBox2D Box(Corner,Corner+FVector2D(Cell,Cell));
        int32 N=1;
        for (auto* Isle:Islands) if (Isle->Bounds.Intersect(Box)) N=FMath::Max(N,Isle->Density);
        Counts.Add(Key,N);
        return N;
    }
    /** 在同一 XY 只保留最高的真实地表。 */
    double Height(FVector2D P, double Base) const
    {
        double Z=Base;
        for (auto* Isle:Islands) Z=FMath::Max(Z,Isle->Surface(P,Base));
        return Z;
    }
    /** 创建共享顶点，过渡区域按同一世界采样求法线。 */
    int32 Vertex(FPoint P)
    {
        const FIntPoint Key(FMath::RoundToInt(P.P.X*10000.0),FMath::RoundToInt(P.P.Y*10000.0));
        if (auto* Old=Points.Find(Key)) return *Old;
        const FVector2D XY(P.P.X,P.P.Y);
        const double H=Height(XY,P.P.Z);
        FVector Normal=P.N.GetSafeNormal();
        if (Normal.Z<0.0001) Normal=FVector::UpVector;
        if (H>P.P.Z+0.00001)
        {
            const double Dx=-Normal.X/Normal.Z,Dy=-Normal.Y/Normal.Z;
            const double Ex=0.25;
            Normal=FVector(-(Height(XY+FVector2D(Ex,0),P.P.Z+Dx*Ex)-Height(XY-FVector2D(Ex,0),P.P.Z-Dx*Ex))/(2*Ex),
                -(Height(XY+FVector2D(0,Ex),P.P.Z+Dy*Ex)-Height(XY-FVector2D(0,Ex),P.P.Z-Dy*Ex))/(2*Ex),1).GetSafeNormal();
        }
        P.P.Z=H;
        const int32 V=Mesh.AppendVertex((P.P-Center)*100.00);
        Mesh.Attributes()->PrimaryNormals()->AppendElement(FVector3f(Normal));
        Mesh.Attributes()->PrimaryUV()->AppendElement(FVector2f((XY.X-West)/(Span*CountX),(XY.Y-North)/(Span*CountY)));
        Points.Add(Key,V);
        return V;
    }
    /** 建立三角形及同编号的法线和 UV 覆盖层。 */
    void Face(const FPoint& A,const FPoint& B,const FPoint& C)
    {
        const FIndex3i V(Vertex(A),Vertex(B),Vertex(C));
        const int32 Id=Mesh.AppendTriangle(V);
        if (Id<0) { bValid=false; return; }
        Mesh.Attributes()->PrimaryNormals()->SetTriangle(Id,V);
        Mesh.Attributes()->PrimaryUV()->SetTriangle(Id,V);
    }
    /** 只在分辨率交界处给粗侧三角形补入细侧的边点。 */
    void Stitch(const FPoint& A,const FPoint& B,const FPoint& C,int32 N)
    {
        const FPoint Corners[]={A,B,C};
        TArray<FPoint,TInlineAllocator<24>> Ring;
        for (int32 I=0;I<3;++I)
        {
            const auto& U=Corners[I]; const auto& V=Corners[(I+1)%3];
            const FVector M=(U.P+V.P)*0.5;
            const FVector2D XY(M.X,M.Y);
            int32 Adj=N;
            if (FMath::Abs(U.P.X-V.P.X)<0.0001 && FMath::Abs((M.X-West)/Cell-FMath::RoundToDouble((M.X-West)/Cell))<0.00001)
                Adj=FMath::Max(Density(XY+FVector2D(0.01,0)),Density(XY-FVector2D(0.01,0)));
            if (FMath::Abs(U.P.Y-V.P.Y)<0.0001 && FMath::Abs((M.Y-North)/Cell-FMath::RoundToDouble((M.Y-North)/Cell))<0.00001)
                Adj=FMath::Max(Density(XY+FVector2D(0,0.01)),Density(XY-FVector2D(0,0.01)));
            const int32 Steps=FMath::Max(1,Adj/N);
            for (int32 K=0;K<Steps;++K) Ring.Add(FPoint::Mix(U,V,double(K)/Steps));
        }
        if (Ring.Num()==3) { Face(A,B,C); return; }
        const FPoint Mid{(A.P+B.P+C.P)/3,(A.N+B.N+C.N)/3};
        for (int32 I=0;I<Ring.Num();++I) Face(Mid,Ring[I],Ring[(I+1)%Ring.Num()]);
    }
    /** 在原始三角形内进行重采样，原来留出的洞口自然保留。 */
    void Triangle(const FPoint& A,const FPoint& B,const FPoint& C)
    {
        const FVector Mid=(A.P+B.P+C.P)/3;
        const int32 N=Density(FVector2D(Mid.X,Mid.Y));
        const auto At=[&](int32 X,int32 Y)->FPoint
        {
            const double U=double(X)/N,V=double(Y)/N;
            return {A.P+U*(B.P-A.P)+V*(C.P-A.P), A.N+U*(B.N-A.N)+V*(C.N-A.N)};
        };
        for(int32 J=0;J<N;++J) for(int32 I=0;I<N-J;++I)
        {
            const auto P=At(I,J),Q=At(I+1,J),R=At(I,J+1);
            Stitch(P,Q,R,N);
            if(I+J+1<N) Stitch(Q,At(I+1,J+1),R,N);
        }
    }
    /** 从编辑源或已有海床的平面高度生成一个正式区块。 */
    bool Build(UMeshProviderModifier* Source)
    {
        Mesh.EnableAttributes();
        if (Source)
        {
            const auto* Old=Source->GetMesh();
            const auto* Normals=Old->HasAttributes()?Old->Attributes()->PrimaryNormals():nullptr;
            const FTransform T=Source->GetComponentTransform();
            for(int32 Id:Old->TriangleIndicesItr())
            {
                const FIndex3i V=Old->GetTriangle(Id);
                const bool HasNormals=Normals && Normals->IsSetTriangle(Id);
                FPoint P[3];
                for(int32 I=0;I<3;++I)
                {
                    const FVector Normal=HasNormals?FVector(Normals->GetElement(Normals->GetTriangle(Id)[I])):FVector::UpVector;
                    P[I]={T.TransformPosition(Old->GetVertex(V[I]))/100.0,T.TransformVectorNoScale(Normal)};
                }
                Triangle(P[0],P[1],P[2]);
            }
        }
        else
        {
            const auto At=[&](int32 X,int32 Y)->FPoint {return {FVector(Center.X-Span*0.5+Cell*X,Center.Y-Span*0.5+Cell*Y,-58.00),FVector::UpVector};};
            for(int32 Y=0;Y<128;++Y) for(int32 X=0;X<128;++X)
            { Triangle(At(X,Y),At(X+1,Y+1),At(X+1,Y)); Triangle(At(X,Y),At(X,Y+1),At(X+1,Y+1)); }
        }
        Points.Reset(); Counts.Reset();
        return bValid && Mesh.TriangleCount()>0 && Mesh.CheckValidity({},EValidityCheckFailMode::ReturnOnly);
    }
};

/** 存储新生成或修改的外部区块包。 */
static bool Save(AActor* Actor)
{
    UPackage* Package=Actor->GetPackage();
    if (Package==Actor->GetWorld()->GetPackage()) return false;
    Actor->MarkPackageDirty();
    FSavePackageArgs Args; Args.TopLevelFlags=RF_Standalone;
    return UPackage::SavePackage(Package,nullptr,*FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension()),Args);
}

/** 验证、构造并保存大陆区块；旧 Actor 由迁移调用者在写回成功后清理。 */
static void Run()
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图") || !W->GetWorldPartition()) return;
    AMeshPartition* Land=nullptr;
    TMap<FString,TUniquePtr<FIsland>> Isles;
    for(TActorIterator<AMeshPartition> It(W);It;++It)
    {
        if(It->GetActorLabel()==TEXT("大陆地形")) Land=*It;
        else if(It->ActorHasTag(TEXT("独立群岛")) || It->ActorHasTag(TEXT("独立近岸碎岛")))
        {
            auto Island=MakeUnique<FIsland>();
            Island->Density=It->ActorHasTag(TEXT("独立近岸碎岛"))?8:2;
            Isles.Add(It->GetActorLabel(),MoveTemp(Island));
        }
    }
    if(!Land || Isles.Num()!=41) {UE_LOG(LogTemp,Error,TEXT("岛屿合并：分区目录不符"));return;}
    auto* Editor=Cast<UMeshPartitionEditorComponent>(Land->GetMeshPartitionComponent());
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/大世界/地表.地表"));
    if(!Editor || !Mat) return;
    TMap<FString,FGuid> Labels;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    {
        if(D->GetActorIsEditorOnly() && D->GetActorNativeClass()==AActor::StaticClass())
            Labels.Add(D->GetActorLabel().ToString(),D->GetGuid());
        return true;
    });
    int32 IslandTiles=0;
    for(const auto& Entry:Labels)
    {
        FString Prefix,Y,Name,X;
        if(!Entry.Key.Split(TEXT("_"),&Prefix,&Y,ESearchCase::CaseSensitive,ESearchDir::FromEnd) ||
            !Prefix.Split(TEXT("_"),&Name,&X,ESearchCase::CaseSensitive,ESearchDir::FromEnd) || !Isles.Contains(Name) || !X.IsNumeric() || !Y.IsNumeric()) continue;
        FWorldPartitionReference Ref(W->GetWorldPartition(),Entry.Value);
        auto* A=Ref.GetActor();
        auto* S=A?Cast<UMeshProviderModifier>(A->GetRootComponent()):nullptr;
        if(!S || !S->GetMesh() || !S->GetAffectedMeshPartition() || S->GetAffectedMeshPartition()->GetActorLabel()!=Name || !Isles[Name]->Append(S))
        {UE_LOG(LogTemp,Error,TEXT("岛屿合并：无法读取 %s"),*Entry.Key);return;}
        ++IslandTiles;
    }
    if(IslandTiles!=65) {UE_LOG(LogTemp,Error,TEXT("岛屿合并：源块数 %d"),IslandTiles);return;}
    for(auto& Entry:Isles)
    {
        if(Entry.Value->Footprint.TriangleCount()==0) return;
        Entry.Value->Tree=MakeUnique<FDynamicMeshAABBTree3>(&Entry.Value->Footprint,true);
        Entry.Value->Bounds=Entry.Value->Bounds.ExpandBy(Apron);
    }
    /** 已校验的区块输出，写入后释放网格。 */
    struct FOutput
    {
        FString Label; // 场景大纲中的大陆地块名称。
        FGuid Guid; // 保留已有地块的 Actor 标识。
        TUniquePtr<FTile> Tile; // 校验通过的网格数据。
    };
    TArray<FOutput> Outputs;
    int64 Faces=0;
    for(int32 Y=0;Y<CountY;++Y) for(int32 X=0;X<CountX;++X)
    {
        const FString Label=FString::Printf(TEXT("地形_%02d_%02d"),X+1,Y+1);
        const FVector2D Min(West+Span*X,North+Span*Y);
        const FBox2D Box(Min-FVector2D(Cell,Cell),Min+FVector2D(Span+Cell,Span+Cell));
        auto Tile=MakeUnique<FTile>();
        for(auto& Entry:Isles) if(Box.Intersect(Entry.Value->Bounds)) Tile->Islands.Add(Entry.Value.Get());
        const auto* Existing=Labels.Find(Label);
        if(Existing && Tile->Islands.IsEmpty()) continue;
        FWorldPartitionReference Ref;
        UMeshProviderModifier* Source=nullptr;
        Tile->Center=FVector(Min.X+Span*0.5,Min.Y+Span*0.5,0);
        if(Existing)
        {
            Ref=FWorldPartitionReference(W->GetWorldPartition(),*Existing);
            auto* A=Ref.GetActor(); Source=A?Cast<UMeshProviderModifier>(A->GetRootComponent()):nullptr;
            if(!Source || Source->GetAffectedMeshPartition()!=Land || !Source->GetMesh() ||
                !Source->GetComponentTransform().Equals(FTransform(Tile->Center*100.0),0.01))
            {UE_LOG(LogTemp,Error,TEXT("岛屿合并：坐标不符 %s"),*Label);return;}
        }
        if(!Tile->Build(Source)) {UE_LOG(LogTemp,Error,TEXT("岛屿合并：拓扑不符 %s"),*Label);return;}
        Faces+=Tile->Mesh.TriangleCount();
        Outputs.Add({Label,Existing?*Existing:FGuid(),MoveTemp(Tile)});
    }
    UE_LOG(LogTemp,Display,TEXT("IslandUnion validated %d tiles, %lld triangles"),Outputs.Num(),Faces);
    for(auto& Out:Outputs)
    {
        AActor* A=nullptr;
        FWorldPartitionReference Ref;
        if(Out.Guid.IsValid())
        {
            Ref=FWorldPartitionReference(W->GetWorldPartition(),Out.Guid);
            A=Ref.GetActor();
            if(!A) return;
            CastChecked<UMeshProviderModifier>(A->GetRootComponent())->SetMesh(MoveTemp(Out.Tile->Mesh));
        }
        else
        {
            A=Editor->SpawnBaseModifier(MoveTemp(Out.Tile->Mesh),{Mat},FTransform(Out.Tile->Center*100.0));
            if(!A) return;
            A->SetActorLabel(Out.Label);
            A->SetFolderPath(TEXT("地形基底"));
        }
        if(!Save(A)) {UE_LOG(LogTemp,Error,TEXT("岛屿合并：保存失败 %s"),*Out.Label);return;}
        Out.Tile.Reset();
    }
    UE_LOG(LogTemp,Display,TEXT("IslandUnion SAVED %d tiles from %d island bases"),Outputs.Num(),IslandTiles);
}
/** 只在独立源已从场景移除后，解除两套旧岛屿远景的流送注册。 */
static void FinishLayers()
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if (!W || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图") ||
        !W->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆"))) return;
    for (TActorIterator<AMeshPartition> It(W);It;++It) if (It->GetActorLabel()!=TEXT("大陆地形")) return;
    auto* Hash=Cast<UWorldPartitionRuntimeHashSet>(W->GetWorldPartition()->RuntimeHash);
    if (!Hash) return;
    const auto Grid=Hash->GetDefaultGrid();
    auto Layers=Hash->GetHLODSetupLayers(Grid,NAME_None);
    const int32 Removed=Layers.RemoveAll([](const auto& Layer)
    {
        const FString Path=FSoftObjectPath(Layer).ToString();
        return Path==TEXT("/Game/项目内容/勇者大陆/群岛/群岛远景.群岛远景") ||
            Path==TEXT("/Game/项目内容/勇者大陆/近岸碎岛/碎岛远景.碎岛远景");
    });
    if (Removed)
    {
        Hash->Modify();
        if (!Hash->SetHLODSetupLayers(Grid,NAME_None,Layers)) return;
        W->MarkPackageDirty();
    }
    UE_LOG(LogTemp,Display,TEXT("IslandUnion obsolete HLOD layer bindings removed=%d"),Removed);
}

/** 全图检查统一的源类型、逐格投影面积以及相邻区块的完整边缘。 */
static void Audit()
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")) return;
    AMeshPartition* Land=nullptr;
    for(TActorIterator<AMeshPartition> It(W);It;++It) if(It->GetActorLabel()==TEXT("大陆地形")) Land=*It;
    if(!Land) return;
    TMap<FString,FGuid> Labels;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    { if(D->GetActorIsEditorOnly()) Labels.Add(D->GetActorLabel().ToString(),D->GetGuid()); return true; });
    /** 保存一个区块四条边的顶点坐标和高度。 */
    struct FBoundary { TMap<int32,double> Sides[4]; /* 左右上下边缘，以厘米编号。 */ };
    TArray<FBoundary> Edges;
    Edges.SetNum(CountX*CountY);
    int32 Tiles=0,BadType=0,Overlapping=0,Missing=0,Pairs=0,EmptyCells=0,Inverted=0;
    double MaxGap=0.0;
    for(int32 Y=0;Y<CountY;++Y) for(int32 X=0;X<CountX;++X)
    {
        const FString Name=FString::Printf(TEXT("地形_%02d_%02d"),X+1,Y+1);
        const FGuid* Id=Labels.Find(Name);
        if(!Id){++BadType;continue;}
        FWorldPartitionReference Ref(W->GetWorldPartition(),*Id);
        auto* A=Ref.GetActor();
        auto* S=A?Cast<UMeshProviderModifier>(A->GetRootComponent()):nullptr;
        if(!S || S->GetAffectedMeshPartition()!=Land || !S->GetMesh()){++BadType;continue;}
        const auto& Mesh=*S->GetMesh();
        const auto T=S->GetComponentTransform();
        const double L=West+Span*X,R=L+Span,U=North+Span*Y,B=U+Span;
        auto& Tile=Edges[Y*CountX+X];
        for(int32 V:Mesh.VertexIndicesItr())
        {
            const FVector P=T.TransformPosition(Mesh.GetVertex(V))/100.0;
            if(FMath::Abs(P.X-L)<0.005) Tile.Sides[0].Add(FMath::RoundToInt(P.Y*100),P.Z);
            if(FMath::Abs(P.X-R)<0.005) Tile.Sides[1].Add(FMath::RoundToInt(P.Y*100),P.Z);
            if(FMath::Abs(P.Y-U)<0.005) Tile.Sides[2].Add(FMath::RoundToInt(P.X*100),P.Z);
            if(FMath::Abs(P.Y-B)<0.005) Tile.Sides[3].Add(FMath::RoundToInt(P.X*100),P.Z);
        }
        TArray<double> Areas; Areas.SetNumZeroed(128*128);
        for(int32 F:Mesh.TriangleIndicesItr())
        {
            FVector P,Q,Z;Mesh.GetTriVertices(F,P,Q,Z);
            P=T.TransformPosition(P)/100.0;Q=T.TransformPosition(Q)/100.0;Z=T.TransformPosition(Z)/100.0;
            const FVector Mid=(P+Q+Z)/3.0;
            const double Area=FVector::CrossProduct(Q-P,Z-P).Z*(-0.5);
            if(Area<=0) ++Inverted;
            const int32 I=FMath::Clamp(FMath::FloorToInt((Mid.X-L)/Cell),0,127);
            const int32 J=FMath::Clamp(FMath::FloorToInt((Mid.Y-U)/Cell),0,127);
            Areas[J*128+I]+=FMath::Abs(Area);
        }
        for(double Area:Areas){if(Area>100.02)++Overlapping; if(Area<0.01)++EmptyCells;}
        ++Tiles;
    }
    const auto Compare=[&](const auto& A,const auto& B)
    {
        for(auto& P:A) if(const auto* H=B.Find(P.Key)){++Pairs;MaxGap=FMath::Max(MaxGap,FMath::Abs(P.Value-*H));}else ++Missing;
        for(auto& P:B) if(!A.Contains(P.Key))++Missing;
    };
    for(int32 Y=0;Y<CountY;++Y)for(int32 X=0;X<CountX;++X)
    {
        const int32 I=Y*CountX+X;
        if(X) Compare(Edges[I-1].Sides[1],Edges[I].Sides[0]);
        if(Y) Compare(Edges[I-CountX].Sides[3],Edges[I].Sides[2]);
    }
    UE_LOG(LogTemp,Display,TEXT("IslandUnion audit tiles=%d badType=%d overlappingCells=%d invertedFaces=%d originalOpenCells=%d seamPairs=%d missingEdgeVertices=%d maxGapMeters=%.8f"),
        Tiles,BadType,Overlapping,Inverted,EmptyCells,Pairs,Missing,MaxGap);
    TSet<FIntPoint> SeenFar;
    int32 NearFarMissing=0;
    double NearFarMax=0.0;
    for(TActorIterator<AWorldPartitionHLOD> It(W);It;++It)
    {
        auto* Sources=It->GetSourceActors();
        auto* Layer=Sources?Sources->GetHLODLayer():nullptr;
        if(!Layer || Layer->GetFName()!=FName(TEXT("地形远景"))) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
        for(auto* Part:Parts)
        {
            UStaticMesh* SM=Part->GetStaticMesh();
            const FMeshDescription* Desc=SM?SM->GetMeshDescription(0):nullptr;
            if(!Desc) continue;
            const auto C=Part->Bounds.Origin/100.0;
            const int32 X=FMath::FloorToInt((C.X-West)/Span),Y=FMath::FloorToInt((C.Y-North)/Span);
            if(X<0 || Y<0 || X>=CountX || Y>=CountY) continue;
            FBoundary Far;
            const double L=West+Span*X,R=L+Span,U=North+Span*Y,B=U+Span;
            auto Pos=FStaticMeshConstAttributes(*Desc).GetVertexPositions();
            for(auto V:Desc->Vertices().GetElementIDs())
            {
                const FVector P=Part->GetComponentTransform().TransformPosition(FVector(Pos[V]))/100.0;
                const auto Record=[&](int32 SideIndex,double Coordinate)
                {
                    double& Z=Far.Sides[SideIndex].FindOrAdd(FMath::RoundToInt(Coordinate*100),-DBL_MAX);
                    Z=FMath::Max(Z,P.Z);
                };
                if(FMath::Abs(P.X-L)<0.005) Record(0,P.Y);
                if(FMath::Abs(P.X-R)<0.005) Record(1,P.Y);
                if(FMath::Abs(P.Y-U)<0.005) Record(2,P.X);
                if(FMath::Abs(P.Y-B)<0.005) Record(3,P.X);
            }
            SeenFar.Add(FIntPoint(X,Y));
            for(int32 K=0;K<4;++K)
            {
                const auto& Near=Edges[Y*CountX+X].Sides[K];
                for(const auto& P:Near) if(const double* Z=Far.Sides[K].Find(P.Key))
                    NearFarMax=FMath::Max(NearFarMax,FMath::Abs(*Z-P.Value)); else ++NearFarMissing;
                for(const auto& P:Far.Sides[K]) if(!Near.Contains(P.Key)) ++NearFarMissing;
            }
        }
    }
    TArray<FGuid> Compiled;
    FWorldPartitionHelpers::ForEachActorDescInstance<ACompiledSection>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    {Compiled.Add(D->GetGuid());return true;});
    /** 合并时采集的基底顶面坐标及运行时碰撞查询结果，单位厘米。 */
    struct FProbe { FVector Position; /* 源表面坐标。 */ TOptional<double> Height; /* 已构建的碰撞高度。 */ };
    TArray<FProbe> Probes;
    FString ProbeText;
    TArray<TSharedPtr<FJsonValue>> Rows;
    if (FFileHelper::LoadFileToString(ProbeText,*(FPaths::ProjectSavedDir()/TEXT("IslandUnionQA.json"))) &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ProbeText),Rows))
        for (const auto& Row:Rows)
        {
            const auto& Values=Row->AsArray();
            if(Values.Num()==7) Probes.Add({FVector(Values[3]->AsNumber(),Values[4]->AsNumber(),Values[6]->AsNumber()),{}});
        }
    int32 WithCollision=0;
    for(const FGuid& Guid:Compiled)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Guid);
        auto* Section=Cast<ACompiledSection>(Ref.GetActor());
        if(!Section || Section->GetParentMegaMesh()!=Land) continue;
        bool bHas=false;
        for(UMeshPartitionCollisionComponent* Part:Section->GetCollisionComponents())
        {
            if(!Part || !Part->GetBodySetup() || !Part->ContainsPhysicsTriMeshData(true)) continue;
            bHas=true;
            const auto& Data=Part->GetMeshCollisionData()->Mesh.GetValue();
            const auto T=Part->GetComponentTransform();
            TArray<FProbe*> Relevant;
            for(auto& Probe:Probes) if(Part->CalcBounds(T).GetBox().ExpandBy(1.0).IsInsideOrOnXY(Probe.Position)) Relevant.Add(&Probe);
            if(Relevant.IsEmpty()) continue;
            TArray<FVector> Vertices; Vertices.Reserve(Data.Vertices.Num());
            for(const auto& V:Data.Vertices) Vertices.Add(T.TransformPosition(FVector(V)));
            for(const auto& Tri:Data.Indices)
            {
                const FVector A=Vertices[Tri.v0],B=Vertices[Tri.v1]-A,C=Vertices[Tri.v2]-A;
                const double Det=B.X*C.Y-B.Y*C.X;
                if(FMath::Abs(Det)<1.e-8) continue;
                for(auto* Probe:Relevant)
                {
                    const FVector D=Probe->Position-A;
                    const double U=(D.X*C.Y-D.Y*C.X)/Det,V=(B.X*D.Y-B.Y*D.X)/Det;
                    if(U < -1.e-7 || V < -1.e-7 || U+V>1.0000001) continue;
                    const double Z=A.Z+U*B.Z+V*C.Z;
                    if(!Probe->Height || Z>*Probe->Height) Probe->Height=Z;
                }
            }
        }
        if(bHas) ++WithCollision;
    }
    int32 Hits=0;
    double CollisionGap=0;
    for(const auto& Probe:Probes) if(Probe.Height) {++Hits;CollisionGap=FMath::Max(CollisionGap,FMath::Abs(*Probe.Height-Probe.Position.Z)/100.00);}
    UE_LOG(LogTemp,Display,TEXT("IslandUnion collision probes=%d hits=%d maxHeightErrorMeters=%.8f"),Probes.Num(),Hits,CollisionGap);
    UE_LOG(LogTemp,Display,TEXT("IslandUnion runtime compiled=%d withCollision=%d farTiles=%d nearFarMissing=%d nearFarMaxGapMeters=%.8f"),
        Compiled.Num(),WithCollision,SeenFar.Num(),NearFarMissing,NearFarMax);
}
/** 终检主地图的原生地形基底。 */
static FAutoConsoleCommand AuditCommand(TEXT("Continent.AuditUnifiedTerrain"),TEXT("检查大陆地形覆盖与接缝"),FConsoleCommandDelegate::CreateStatic(&Audit));
/** 清理关卡流送层旧岛屿引用。 */
static FAutoConsoleCommand FinishCommand(TEXT("Continent.FinishIslandLayers"),TEXT("清理独立岛屿远景注册"),FConsoleCommandDelegate::CreateStatic(&FinishLayers));
/** 运行一次岛屿合并。 */
static FAutoConsoleCommand Command(TEXT("Continent.UnifyIslandTerrain"),TEXT("将现有岛屿曲面与海床并入大陆基底"),FConsoleCommandDelegate::CreateStatic(&Run));
}
