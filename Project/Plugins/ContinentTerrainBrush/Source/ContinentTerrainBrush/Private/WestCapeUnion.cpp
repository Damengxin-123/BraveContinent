#include "Editor.h"
#include "EngineUtils.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "MeshPartitionCollisionComponent.h"
#include "MeshPartitionCompiledSection.h"
#include "MeshPartition.h"
#include "MeshPartitionEditorComponent.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "Materials/MaterialInterface.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/WorldPartitionHelpers.h"

namespace
{
using namespace UE::Geometry;
using namespace UE::MeshPartition;

// 原大陆分块坐标与西岬采样坐标，皆使用米。
constexpr double West=-10112.00, South=-1536.00, Span=1280.00, Cell=10.00, Units=100.00;
constexpr double CapeX=-8012.00, CapeY=-3776.00, DeepWater=-58.00;
constexpr int32 GridX=1885, GridY=853;

/** 西岬顶点高度采用原西岬网格的三角插值。 */
struct FCapeGrid
{
    TArray<float> Heights; // 逐行保存十米采样格点，单位米。

    /** 读取铺设格点内按原对角线分片的高度。 */
    double Sample(double X,double Y) const
    {
        const double U=(X-CapeX)/Cell,V=(Y-CapeY)/Cell;
        if(U<0 || V<0 || U>GridX-1 || V>GridY-1) return DeepWater;
        const int32 I=FMath::Min(FMath::FloorToInt(U),GridX-2),J=FMath::Min(FMath::FloorToInt(V),GridY-2);
        const double A=U-I,B=V-J; const float* H=Heights.GetData()+J*GridX+I;
        if(A+B<=1.0) return H[0]*(1.0-A-B)+H[1]*A+H[GridX]*B;
        return H[GridX+1]*(A+B-1.0)+H[1]*(1.0-B)+H[GridX]*(1.0-A);
    }

    /** 相邻新区块使用同一地表法线。 */
    FVector3f Normal(double X,double Y) const
    {
        constexpr double E=1.00;
        const double DX=(Sample(X+E,Y)-Sample(X-E,Y))/(2.0*E);
        const double DY=(Sample(X,Y+E)-Sample(X,Y-E))/(2.0*E);
        return FVector3f(FVector(-DX,-DY,1.0).GetSafeNormal());
    }
};

/** 原网格分块索引对应的大纲名称。 */
FString CapeTileName(FIntPoint Key)
{
    return Key.Y>=0 ? FString::Printf(TEXT("地形_%02d_%02d"),Key.X+1,Key.Y+1)
        : FString::Printf(TEXT("西岬地形_%02d_%02d"),Key.X+1,-Key.Y);
}

/** 分区原点放在同一米制格网中心。 */
FVector TileCenter(FIntPoint Key)
{
    return FVector(West+(Key.X+0.50)*Span,South+(Key.Y+0.50)*Span,0.0);
}

/** 向大陆边界外延伸规则网格，保留西岬原网格的精确对角线和法线。 */
void BuildExtension(FDynamicMesh3& Mesh,const FCapeGrid& Cape,FIntPoint Key)
{
    Mesh.EnableAttributes();
    Mesh.Attributes()->SetNumUVLayers(1);
    auto* Normals=Mesh.Attributes()->PrimaryNormals();
    auto* UV=Mesh.Attributes()->PrimaryUV();
    const FVector Center=TileCenter(Key);
    constexpr int32 N=129;
    for(int32 J=0;J<N;++J) for(int32 I=0;I<N;++I)
    {
        const double X=Center.X-Span*0.50+I*Cell,Y=Center.Y-Span*0.50+J*Cell;
        Mesh.AppendVertex((FVector(X,Y,Cape.Sample(X,Y))-Center)*Units);
        Normals->AppendElement(Cape.Normal(X,Y));
        UV->AppendElement(FVector2f((X-West)/(20.0*Span),(Y-South)/(25.0*Span)));
    }
    const auto Face=[&](FIndex3i V)
    {
        const int32 T=Mesh.AppendTriangle(V);
        check(T>=0);
        Normals->SetTriangle(T,V);
        UV->SetTriangle(T,V);
    };
    for(int32 J=0;J<N-1;++J) for(int32 I=0;I<N-1;++I)
    {
        const int32 A=J*N+I;
        Face(FIndex3i(A,A+N,A+1));
        Face(FIndex3i(A+1,A+N,A+N+1));
    }
}

/** 只抬高被西岬覆盖的原地面；保留原大陆的细分网格、洞口和未覆盖地貌。 */
int32 JoinExisting(FDynamicMesh3& Mesh,const FTransform& Transform,const FCapeGrid& Cape)
{
    TMap<FIntPoint,int32> CapeVertices;
    TArray<int32> Elements;
    int32 Raised=0;
    auto* Normals=Mesh.HasAttributes()?Mesh.Attributes()->PrimaryNormals():nullptr;
    for(int32 ID:Mesh.VertexIndicesItr())
    {
        const FVector P=Transform.TransformPosition(Mesh.GetVertex(ID))/Units;
        const double Z=Cape.Sample(P.X,P.Y);
        if(Z<=P.Z+0.0001) continue;
        Mesh.SetVertex(ID,Transform.InverseTransformPosition(FVector(P.X,P.Y,Z)*Units));
        const auto N=FVector3f(Transform.InverseTransformVectorNoScale(FVector(Cape.Normal(P.X,P.Y))));
        if(Normals)
        {
            Elements.Reset(); Normals->GetVertexElements(ID,Elements);
            for(int32 E:Elements) Normals->SetElement(E,N);
        }
        if(Mesh.HasVertexNormals()) Mesh.SetVertexNormal(ID,N);
        const double X=(P.X-West)/Cell,Y=(P.Y-South)/Cell;
        const int32 I=FMath::RoundToInt(X),J=FMath::RoundToInt(Y);
        if(FMath::Abs(X-I)<1.e-6 && FMath::Abs(Y-J)<1.e-6)
            CapeVertices.Add(FIntPoint(I,J),ID);
        ++Raised;
    }
    // 整格都属于西岬时沿用其对角线。已有细分格不参与换边。
    for(const auto& Entry:CapeVertices)
    {
        const auto K=Entry.Key;
        const auto* B=CapeVertices.Find(K+FIntPoint(1,0));
        const auto* C=CapeVertices.Find(K+FIntPoint(0,1));
        const auto* D=CapeVertices.Find(K+FIntPoint(1,1));
        if(!B || !C || !D) continue;
        const int32 Edge=Mesh.FindEdge(Entry.Value,*D);
        if(Edge<0 || Mesh.IsBoundaryEdge(Edge)) continue;
        const auto Opposite=Mesh.GetEdgeOpposingV(Edge);
        if((Opposite.A!=*B || Opposite.B!=*C) && (Opposite.A!=*C || Opposite.B!=*B)) continue;
        FDynamicMesh3::FEdgeFlipInfo Info;
        Mesh.FlipEdge(Edge,Info);
    }
    return Raised;
}

/** 只保存本次提交的地形源包。 */
bool SaveSource(AActor& Actor)
{
    UPackage* Package=Actor.GetPackage();
    if(Package==Actor.GetWorld()->GetPackage()) return false;
    Actor.MarkPackageDirty();
    FSavePackageArgs Args; Args.TopLevelFlags=RF_Standalone;
    return UPackage::SavePackage(Package,nullptr,*FPackageName::LongPackageNameToFilename(
        Package->GetName(),FPackageName::GetAssetPackageExtension()),Args);
}

/** 保存计划内分块的公共边缘点和高度，校验并入后的共边。 */
struct FCapeOutput
{
    FIntPoint Key; // 大陆格网中的横纵分区索引。
    FString Label; // 原区块名称或新增西岬区块名称。
    FGuid Guid; // 现存地块的外部 Actor 标识。
    TUniquePtr<FDynamicMesh3> Mesh; // 待保存的源三角网。
    int32 Raised=0; // 原地块抬高的顶点数。
};

/** 比较相邻区块顶面的公共采样点，单位米。 */
bool AuditEdges(const TArray<FCapeOutput>& Outputs)
{
    struct FEdges { TMap<int32,double> Values[4]; /* 西东南北四条公共边。 */ };
    TMap<FIntPoint,FEdges> Edges;
    for(const auto& Tile:Outputs)
    {
        const FVector Center=TileCenter(Tile.Key);
        auto& Edge=Edges.Add(Tile.Key);
        for(int32 ID:Tile.Mesh->VertexIndicesItr())
        {
            const FVector P=Tile.Mesh->GetVertex(ID)/Units+Center;
            const double DX=P.X-Center.X,DY=P.Y-Center.Y;
            if(FMath::Abs(DX+Span*.50)<0.0002) Edge.Values[0].Add(FMath::RoundToInt(P.Y*1000.0),P.Z);
            if(FMath::Abs(DX-Span*.50)<0.0002) Edge.Values[1].Add(FMath::RoundToInt(P.Y*1000.0),P.Z);
            if(FMath::Abs(DY+Span*.50)<0.0002) Edge.Values[2].Add(FMath::RoundToInt(P.X*1000.0),P.Z);
            if(FMath::Abs(DY-Span*.50)<0.0002) Edge.Values[3].Add(FMath::RoundToInt(P.X*1000.0),P.Z);
        }
    }
    double MaxGap=0.0;
    int32 Pairs=0,Shared=0;
    for(const auto& Item:Edges)
    {
        for(int32 I=0;I<2;++I)
        {
            const FIntPoint Neighbor=Item.Key+(I?FIntPoint(0,1):FIntPoint(1,0));
            const auto* Other=Edges.Find(Neighbor);
            if(!Other) continue;
            ++Pairs;
            const auto& SideA=Item.Value.Values[I?3:1];
            const auto& SideB=Other->Values[I?2:0];
            for(const auto& V:SideA) if(const double* Z=SideB.Find(V.Key))
            {
                MaxGap=FMath::Max(MaxGap,FMath::Abs(*Z-V.Value));
                ++Shared;
            }
        }
    }
    UE_LOG(LogTemp,Display,TEXT("WestCapeUnion seams pairs=%d samples=%d maxMeters=%.8f"),Pairs,Shared,MaxGap);
    return Pairs>0 && MaxGap<=0.005;
}

/** 从正式分区碰撞三角网测量迁移前后的岸线、山脊、驿道和城内地面。 */
void ProbeCompiledCape(UWorld& World,const FString& Directory)
{
    struct FProbe
    {
        FVector Point; // XY 为要检查的位置，Z 为迁移前的米制高程。
        TOptional<double> Actual; // 最高的正式碰撞命中。
    };
    TArray<FString> Lines;
    if(!FFileHelper::LoadFileToStringArray(Lines,*(Directory/TEXT("probes.txt")))) return;
    TArray<FProbe> Probes;
    for(const auto& Line:Lines)
    {
        TArray<FString> Parts; Line.ParseIntoArrayWS(Parts);
        if(Parts.Num()!=4) return;
        Probes.Add({FVector(FCString::Atod(*Parts[1]),FCString::Atod(*Parts[2]),FCString::Atod(*Parts[3])),{}});
    }
    TArray<FGuid> Targets;
    int32 SectionCount=0;
    FWorldPartitionHelpers::ForEachActorDescInstance<ACompiledSection>(World.GetWorldPartition(),
    [&](const FWorldPartitionActorDescInstance* Desc)
    {
        ++SectionCount;
        const FBox Bounds=Desc->GetRuntimeBounds();
        if(Probes.ContainsByPredicate([&](const FProbe& Probe){return Bounds.ExpandBy(10.0).IsInsideOrOnXY(Probe.Point*Units);}))
            Targets.Add(Desc->GetGuid());
        return true;
    });
    for(FGuid Id:Targets)
    {
        FWorldPartitionReference Ref(World.GetWorldPartition(),Id);
        auto* Section=Cast<ACompiledSection>(Ref.GetActor());
        if(!Section) continue;
        for(UMeshPartitionCollisionComponent* Part:Section->GetCollisionComponents())
        {
            if(!Part || !Part->ContainsPhysicsTriMeshData(true)) continue;
            const FTransform T=Part->GetComponentTransform();
            const FBox Bounds=Part->CalcBounds(T).GetBox().ExpandBy(1.0);
            TArray<FProbe*> Local;
            for(auto& Probe:Probes) if(Bounds.IsInsideOrOnXY(Probe.Point*Units)) Local.Add(&Probe);
            if(Local.IsEmpty()) continue;
            const auto& Data=Part->GetMeshCollisionData()->Mesh.GetValue();
            FDynamicMesh3 Mesh;
            for(auto V:Data.Vertices) Mesh.AppendVertex(FVector(V));
            for(const auto& Tri:Data.Indices) Mesh.AppendTriangle(Tri.v0,Tri.v1,Tri.v2);
            FDynamicMeshAABBTree3 Tree(&Mesh,true);
            for(auto* Probe:Local)
            {
                FVector Start=Probe->Point*Units;
                Start.Z=Bounds.Max.Z+100.0;
                const FRay3d Ray(T.InverseTransformPosition(Start),T.InverseTransformVector(FVector(0,0,-1)).GetSafeNormal());
                double Distance;int32 Triangle;
                if(Tree.FindNearestHitTriangle(Ray,Distance,Triangle))
                {
                    const double Height=T.TransformPosition(Ray.PointAt(Distance)).Z/Units;
                    if(!Probe->Actual || Height>Probe->Actual.GetValue()) Probe->Actual=Height;
                }
            }
        }
    }
    FString Result;
    int32 Missing=0;
    double Worst=0;
    for(const auto& Probe:Probes)
    {
        const FVector P=Probe.Point;
        if(Probe.Actual)
        {
            const double Difference=Probe.Actual.GetValue()-P.Z;
            Worst=FMath::Max(Worst,FMath::Abs(Difference));
            Result+=FString::Printf(TEXT("%.2f %.2f %.3f %.3f %.5f\n"),P.X,P.Y,P.Z,Probe.Actual.GetValue(),Difference);
        }
        else
        {
            ++Missing;
            Result+=FString::Printf(TEXT("%.2f %.2f %.3f missing\n"),P.X,P.Y,P.Z);
        }
    }
    FFileHelper::SaveStringToFile(Result,*(Directory/TEXT("physical.tsv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("WestCapeUnion physical compiled=%d checked=%d missing=%d worstErrorMeters=%.5f"),
        SectionCount,Probes.Num(),Missing,Worst);
}

/** 从正式 HLOD 描述符挑选本次修改分块。 */
void ExportCapeHLODManifest(UWorld& World,const FString& Directory)
{
    TArray<FString> Lines;
    if(!FFileHelper::LoadFileToStringArray(Lines,*(Directory/TEXT("tiles.txt")))) return;
    TSet<FIntPoint> Keys;
    for(const FString& Line:Lines)
    {
        TArray<FString> Tokens;Line.ParseIntoArrayWS(Tokens);
        if(Tokens.Num()!=2) return;
        Keys.Add(FIntPoint(FCString::Atoi(*Tokens[0]),FCString::Atoi(*Tokens[1])));
    }
    FString Manifest=TEXT("[General]\nEngineVersion=")+FEngineVersion::Current().ToString()+TEXT("\n[HLODBuilder0]\n");
    int32 Found=0;
    FWorldPartitionHelpers::ForEachActorDescInstance<AWorldPartitionHLOD>(World.GetWorldPartition(),
        [&](const FWorldPartitionActorDescInstance* Desc)
        {
            if(!Desc->GetActorLabel().ToString().StartsWith(TEXT("地形远景/"))) return true;
            const FVector P=Desc->GetEditorBounds().GetCenter()/Units;
            const FIntPoint Key(FMath::FloorToInt((P.X-West)/Span),FMath::FloorToInt((P.Y-South)/Span));
            if(Keys.Contains(Key))
            {
                Manifest+=TEXT("+HLODActorGuid=")+Desc->GetGuid().ToString(EGuidFormats::Digits)+TEXT("\n");
                ++Found;
            }
            return true;
        });
    if(Found!=Keys.Num())
    {
        UE_LOG(LogTemp,Error,TEXT("WestCapeUnion HLOD manifest expected=%d actual=%d"),Keys.Num(),Found);
        return;
    }
    if(FFileHelper::SaveStringToFile(Manifest,*(Directory/TEXT("HLOD.ini")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        UE_LOG(LogTemp,Display,TEXT("WestCapeUnion HLOD manifest=%d"),Found);
}

/** 在正确关卡中校验、提交或检查已写入的西岬源网格。 */
void WestCapeUnion(const TArray<FString>& Args)
{
    UWorld* World=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!World || !World->GetWorldPartition() || World->GetOutermost()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")
        || Args.Num()!=1) return;
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("WestCapeUnion");
    if(Args[0]==TEXT("Manifest")) { ExportCapeHLODManifest(*World,Dir);return; }
    if(Args[0]==TEXT("Probe")) { ProbeCompiledCape(*World,Dir);return; }
    const bool bWrite=Args[0]==TEXT("Apply"),bCheck=Args[0]==TEXT("Check");
    if(!bWrite && !bCheck && Args[0]!=TEXT("Validate")) return;
    AMeshPartition* Land=nullptr;
    for(TActorIterator<AMeshPartition> It(World);It;++It)
        if(It->GetActorLabel()==TEXT("大陆地形")) Land=*It;
    auto* Editor=Land?Cast<UMeshPartitionEditorComponent>(Land->GetMeshPartitionComponent()):nullptr;
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/大世界/地表.地表"));
    if(!Editor || !Material) return;

    TArray<FString> Lines;
    TArray<uint8> Raw;
    if(!FFileHelper::LoadFileToStringArray(Lines,*(Dir/TEXT("tiles.txt")))
        || !FFileHelper::LoadFileToArray(Raw,*(Dir/TEXT("cape.f32"))) || Raw.Num()!=GridX*GridY*4) return;
    FCapeGrid Cape;
    Cape.Heights.SetNumUninitialized(GridX*GridY);
    FMemory::Memcpy(Cape.Heights.GetData(),Raw.GetData(),Raw.Num());
    for(float V:Cape.Heights) if(!FMath::IsFinite(V)) return;

    TMap<FString,FGuid> Names;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(World->GetWorldPartition(),
        [&](const FWorldPartitionActorDescInstance* Desc)
        {
            if(Desc->GetActorIsEditorOnly()) Names.Add(Desc->GetActorLabel().ToString(),Desc->GetGuid());
            return true;
        });

    TArray<FCapeOutput> Outputs;
    int32 NewCount=0;int64 Raised=0;
    for(const FString& Line:Lines)
    {
        TArray<FString> Tokens;Line.ParseIntoArrayWS(Tokens);
        if(Tokens.Num()!=2 || !Tokens[0].IsNumeric() || !Tokens[1].IsNumeric()) return;
        const FIntPoint Key(FCString::Atoi(*Tokens[0]),FCString::Atoi(*Tokens[1]));
        const FString Label=CapeTileName(Key);
        auto Mesh=MakeUnique<FDynamicMesh3>();
        int32 Changed=0;
        const FGuid* Existing=Names.Find(Label);
        if(Existing)
        {
            if(Key.Y<0 && !bCheck) { UE_LOG(LogTemp,Error,TEXT("WestCapeUnion already added %s"),*Label); return; }
            FWorldPartitionReference Ref(World->GetWorldPartition(),*Existing);
            AActor* A=Ref.GetActor();
            auto* Source=A?Cast<UMeshProviderModifier>(A->GetRootComponent()):nullptr;
            if(!Source || Source->GetAffectedMeshPartition()!=Land || !Source->GetMesh() ||
                !Source->GetComponentTransform().Equals(FTransform(TileCenter(Key)*Units),0.02))
            { UE_LOG(LogTemp,Error,TEXT("WestCapeUnion source transform %s"),*Label); return; }
            *Mesh=*Source->GetMesh();
            if(!bCheck) Changed=JoinExisting(*Mesh,Source->GetComponentTransform(),Cape);
        }
        else
        {
            if(Key.Y>=0 || bCheck) return;
            BuildExtension(*Mesh,Cape,Key);
            ++NewCount;
        }
        if(!bCheck && !Mesh->CheckValidity({},EValidityCheckFailMode::ReturnOnly))
        { UE_LOG(LogTemp,Error,TEXT("WestCapeUnion invalid topology %s"),*Label); return; }
        Raised+=Changed;
        Outputs.Add({Key,Label,Existing?*Existing:FGuid(),MoveTemp(Mesh),Changed});
    }
    if(!AuditEdges(Outputs)) return;
    UE_LOG(LogTemp,Display,TEXT("WestCapeUnion %s ready tiles=%d additions=%d modifiedVertices=%lld"),
        *Args[0],Outputs.Num(),NewCount,Raised);
    if(!bWrite) return;

    const FScopedTransaction Transaction(NSLOCTEXT("ContinentBrush","MergeWestCape","将西岬并入大陆地形"));
    FString Written;
    for(auto& Item:Outputs)
    {
        FWorldPartitionReference Ref;
        AActor* A=nullptr;
        if(Item.Guid.IsValid())
        {
            if(!Item.Raised) continue;
            Ref=FWorldPartitionReference(World->GetWorldPartition(),Item.Guid);
            A=Ref.GetActor();
            if(!A) return;
            A->Modify();
            auto* Source=CastChecked<UMeshProviderModifier>(A->GetRootComponent());
            Source->Modify();
            Source->SetMesh(MoveTemp(*Item.Mesh));
        }
        else
        {
            A=Editor->SpawnBaseModifier(MoveTemp(*Item.Mesh),{Material},FTransform(TileCenter(Item.Key)*Units));
            if(!A) return;
            A->SetActorLabel(Item.Label);
            A->SetFolderPath(TEXT("地形基底/大陆分区"));
        }
        if(!SaveSource(*A)) { UE_LOG(LogTemp,Error,TEXT("WestCapeUnion saving %s"),*Item.Label); return; }
        Written+=Item.Label+TEXT("\n");
    }
    if(!FFileHelper::SaveStringToFile(Written,*(Dir/TEXT("written.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return;
    UE_LOG(LogTemp,Display,TEXT("WestCapeUnion saved"));
}

/** 只针对当前大陆关卡接受预先准备好的西岬合并计划。 */
FAutoConsoleCommand WestCapeCommand(TEXT("Continent.WestCapeUnion"),TEXT("合并并检查西岬地形区块"),
    FConsoleCommandWithArgsDelegate::CreateStatic(&WestCapeUnion));
}
