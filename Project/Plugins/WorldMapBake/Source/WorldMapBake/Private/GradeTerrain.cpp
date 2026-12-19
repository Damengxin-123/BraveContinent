#include <limits>
#include "Editor.h"
#include "DynamicMesh/DynamicMeshAABBTree3.h"
#include "MeshPartitionCompiledSection.h"
#include "MeshPartitionCollisionComponent.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "MeshPartition.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/SavePackage.h"

namespace GradeTerrain
{
using UE::MeshPartition::UMeshProviderModifier;
using UE::Geometry::FDynamicMesh3;
// 大陆网格原点及采样步长，单位米。
constexpr double West=-10112.00, North=-1536.00, Step=10.00;
constexpr int32 Width=2561, Height=3201; // 完整大陆规则采样数。

/** 以当前保存的原生网格为输入，写出高度、应用世界坐标改变量或校验已保存的结果。 */
static void Run(const TArray<FString>& Args)
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || !W->GetWorldPartition() || W->GetOutermost()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图") || Args.Num()<1 || Args.Num()>2) return;
    const bool Export=Args[0]==TEXT("Export"), Verify=Args[0]==TEXT("Verify");
    const bool Refine=Args[0]==TEXT("ApplyRefinement");
    if(!Export && !Verify && !Refine && Args[0]!=TEXT("Apply")) return;
    if(Args.Num()==2 && Args[1]!=TEXT("NativeWaters") && Args[1]!=TEXT("RiverbedRepair")) return;
    const FString Dir=FPaths::ProjectSavedDir()/(Args.Num()==2?Args[1]:FString(TEXT("TerrainGradeWork")));
    TArray<float> Grid;
    Grid.Init(std::numeric_limits<float>::quiet_NaN(),Width*Height);
    TArray<uint8> BeforeBytes,DeltaBytes;
    if(!Export && (!FFileHelper::LoadFileToArray(BeforeBytes,*(Dir/TEXT("current.f32"))) ||
        !FFileHelper::LoadFileToArray(DeltaBytes,*(Dir/TEXT("delta.f32"))) ||
        BeforeBytes.Num()!=Grid.Num()*4 || DeltaBytes.Num()!=Grid.Num()*4)) return;
    const auto* Before=reinterpret_cast<const float*>(BeforeBytes.GetData());
    auto* Delta=reinterpret_cast<float*>(DeltaBytes.GetData());
    TArray<uint8> PreviousBytes;
    if(Refine)
    {
        if(!FFileHelper::LoadFileToArray(PreviousBytes,*(Dir/TEXT("previous_delta.f32"))) || PreviousBytes.Num()!=DeltaBytes.Num()) return;
        const auto* Prev=reinterpret_cast<const float*>(PreviousBytes.GetData());
        for(int32 I=0;I<Grid.Num();++I) Delta[I]-=Prev[I];
    }
    const auto* Previous=reinterpret_cast<const float*>(PreviousBytes.GetData());
    if(!Export) for(int32 I=0;I<Grid.Num();++I) if(!FMath::IsFinite(Delta[I])) return;
    const auto Offset=[&](double X,double Y)
    {
        const double GX=FMath::Clamp((X-West)/Step,0.0,double(Width-1)), GY=FMath::Clamp((Y-North)/Step,0.0,double(Height-1));
        const int32 I=FMath::Min(FMath::FloorToInt(GX),Width-2), J=FMath::Min(FMath::FloorToInt(GY),Height-2);
        const double U=GX-I,V=GY-J; const auto* D=Delta+J*Width+I;
        return (1-U)*(1-V)*D[0]+U*(1-V)*D[1]+(1-U)*V*D[Width]+U*V*D[Width+1];
    };
    TMap<FString,FGuid> IDs;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    { if(D->GetActorIsEditorOnly() && D->GetActorLabel().ToString().StartsWith(TEXT("地形_"))) IDs.Add(D->GetActorLabel().ToString(),D->GetGuid());return true;});
    if(IDs.Num()!=500) {UE_LOG(LogTemp,Error,TEXT("GradeTerrain unexpected terrain count %d"),IDs.Num());return;}
    /** 待保存网格；全部输入和边缘校验通过后才开始写包。 */
    struct FChange
    {
        FGuid Id; // 保留原地块标识。
        FString Label; // 写回验证用地块名。
        TUniquePtr<FDynamicMesh3> Mesh; // 保留材质、洞口和全部精细顶点。
    };
    TArray<FChange> Changes;
    int64 ChangedVertices=0,Checked=0;double MaxGap=0;
    for(auto& Pair:IDs)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Pair.Value);
        AActor* Actor=Ref.GetActor();
        auto* Base=Actor?Cast<UMeshProviderModifier>(Actor->GetRootComponent()):nullptr;
        if(!Base || !Base->GetMesh() || !Base->GetAffectedMeshPartition() || Base->GetAffectedMeshPartition()->GetActorLabel()!=TEXT("大陆地形")) return;
        const auto T=Base->GetComponentTransform(); const auto* Mesh=Base->GetMesh();
        TUniquePtr<FDynamicMesh3> Result;
        TArray<int32> Elements;
        for(int32 V:Mesh->VertexIndicesItr())
        {
            const FVector P=T.TransformPosition(Mesh->GetVertex(V))/100.0;
            const double GX=(P.X-West)/Step,GY=(P.Y-North)/Step;
            const int32 I=FMath::RoundToInt(GX),J=FMath::RoundToInt(GY);
            if(I<0 || I>=Width || J<0 || J>=Height) return;
            if(FMath::Abs(GX-I)<0.00001 && FMath::Abs(GY-J)<0.00001)
            {
                const int32 K=J*Width+I;
                if(FMath::IsFinite(Grid[K])) MaxGap=FMath::Max(MaxGap,FMath::Abs(Grid[K]-P.Z));
                Grid[K]=float(P.Z); ++Checked;
                if(!Export && (!FMath::IsFinite(Before[K]) || FMath::Abs(P.Z-(Before[K]+(Refine?Previous[K]:0)+(Verify?Delta[K]:0)))>0.005))
                { UE_LOG(LogTemp,Error,TEXT("GradeTerrain source mismatch %s (%d,%d)"),*Pair.Key,I,J);return; }
            }
            if(Export || Verify) continue;
            const double Z=Offset(P.X,P.Y);
            if(FMath::Abs(Z)<0.000001) continue;
            if(!Result) Result=MakeUnique<FDynamicMesh3>(*Mesh);
            Result->SetVertex(V,T.InverseTransformPosition((P+FVector(0,0,Z))*100.0));
            const double Dx=(Offset(P.X+1,P.Y)-Offset(P.X-1,P.Y))*0.5;
            const double Dy=(Offset(P.X,P.Y+1)-Offset(P.X,P.Y-1))*0.5;
            const auto Tilt=[&](FVector3f Local)
            {
                FVector N=T.GetRotation().RotateVector(FVector(Local)/T.GetScale3D());
                N.X-=N.Z*Dx; N.Y-=N.Z*Dy;
                return FVector3f((T.GetRotation().UnrotateVector(N)*T.GetScale3D()).GetSafeNormal());
            };
            if(auto* Normals=Result->HasAttributes()?Result->Attributes()->PrimaryNormals():nullptr)
            {
                Elements.Reset(); Normals->GetVertexElements(V,Elements);
                for(int32 E:Elements) Normals->SetElement(E,Tilt(Normals->GetElement(E)));
            }
            if(Result->HasVertexNormals()) Result->SetVertexNormal(V,Tilt(Result->GetVertexNormal(V)));
            ++ChangedVertices;
        }
        if(Result) Changes.Add({Pair.Value,Pair.Key,MoveTemp(Result)});
    }
    if(MaxGap>0.005){ UE_LOG(LogTemp,Error,TEXT("GradeTerrain preexisting seam %.4f m"),MaxGap);return; }
    if(Export && !FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(Grid.GetData()),Grid.Num()*4),*(Dir/TEXT("current.f32")))) return;
    FString Labels;
    for(auto& C:Changes)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),C.Id);AActor* Actor=Ref.GetActor();
        if(!Actor) return;
        CastChecked<UMeshProviderModifier>(Actor->GetRootComponent())->SetMesh(MoveTemp(*C.Mesh));
        Actor->MarkPackageDirty(); auto* Pkg=Actor->GetPackage();
        if(Pkg==W->GetPackage()) return;
        FSavePackageArgs Save;Save.TopLevelFlags=RF_Standalone;
        if(!UPackage::SavePackage(Pkg,nullptr,*FPackageName::LongPackageNameToFilename(Pkg->GetName(),FPackageName::GetAssetPackageExtension()),Save)) return;
        Labels+=C.Label+TEXT("\n");C.Mesh.Reset();
    }
    if(!Export && !Verify) FFileHelper::SaveStringToFile(Labels,*(Dir/TEXT("changed.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    UE_LOG(LogTemp,Display,TEXT("GradeTerrain %s OK tiles=%d changed=%d vertices=%lld checked=%lld seamMeters=%.6f"),*Args[0],IDs.Num(),Changes.Num(),ChangedVertices,Checked,MaxGap);
}
/** 从原生正式区块的物理三角形复测每条水路与陆路。 */
static void AuditCollision(const FString& ProbeDir)
{
    using namespace UE::Geometry;
    using namespace UE::MeshPartition;
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || W->GetOutermost()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")) return;
    TArray<FString> Lines;
    if(!FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectSavedDir()/ProbeDir/TEXT("probes.txt")))) return;
    /** 对应一处米制路面或河床的检测样点。 */
    struct FSample
    {
        FVector P; // 预期的地表高度与世界位置。
        bool bRiver; // 是否属于山溪中心线。
        double Water; // 设计水面高度，单位米。
        TOptional<double> Hit; // 从上往下首个碰撞高度。
    };
    TArray<FSample> Samples;
    for(const FString& L:Lines)
    {
        TArray<FString> V; L.ParseIntoArrayWS(V);
        if(V.Num()!=5) return;
        Samples.Add({FVector(FCString::Atod(*V[1]),FCString::Atod(*V[2]),FCString::Atod(*V[3])),
            V[0]==TEXT("river"),FCString::Atod(*V[4]),{}});
    }
    TArray<FGuid> IDs;
    FWorldPartitionHelpers::ForEachActorDescInstance<ACompiledSection>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D){IDs.Add(D->GetGuid());return true;});
    int32 Collidable=0;
    for(FGuid Id:IDs)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Id);
        auto* Section=Cast<ACompiledSection>(Ref.GetActor());
        if(!Section) continue;
        bool bCollision=false;
        for(UMeshPartitionCollisionComponent* Part:Section->GetCollisionComponents())
        {
            if(!Part || !Part->GetBodySetup() || !Part->ContainsPhysicsTriMeshData(true)) continue;
            bCollision=true;const auto T=Part->GetComponentTransform();
            const auto Box=Part->CalcBounds(T).GetBox().ExpandBy(1.0);
            TArray<FSample*> Local;
            for(auto& S:Samples) if(Box.IsInsideOrOnXY(S.P*100.0)) Local.Add(&S);
            if(Local.IsEmpty()) continue;
            const auto& Data=Part->GetMeshCollisionData()->Mesh.GetValue();
            FDynamicMesh3 M;
            for(auto V:Data.Vertices) M.AppendVertex(FVector(V));
            for(const auto& Tri:Data.Indices) M.AppendTriangle(Tri.v0,Tri.v1,Tri.v2);
            FDynamicMeshAABBTree3 Tree(&M,true);
            for(auto* S:Local)
            {
                FVector Start=S->P*100.0;Start.Z=Box.Max.Z+100.0;
                FRay3d Ray(T.InverseTransformPosition(Start),T.InverseTransformVector(FVector(0,0,-1)).GetSafeNormal());
                double Distance;int32 Face;
                if(Tree.FindNearestHitTriangle(Ray,Distance,Face))
                {
                    const double Z=T.TransformPosition(Ray.PointAt(Distance)).Z/100.0;
                    if(!S->Hit || Z>*S->Hit) S->Hit=Z;
                }
            }
        }
        if(bCollision) ++Collidable;
    }
    int32 Miss=0,Dry=0;double MaxError=0,MinDepth=DBL_MAX;
    for(auto& S:Samples)
    {
        if(!S.Hit){++Miss;continue;}
        MaxError=FMath::Max(MaxError,FMath::Abs(*S.Hit-S.P.Z));
        if(S.bRiver){MinDepth=FMath::Min(MinDepth,S.Water-*S.Hit);if(*S.Hit>S.Water+.05)++Dry;}
    }
    UE_LOG(LogTemp,Display,TEXT("GradeTerrain physical sections=%d collidable=%d samples=%d missed=%d dry=%d minDepthMeters=%.3f maxTerrainErrorMeters=%.4f"),
        IDs.Num(),Collidable,Samples.Num(),Miss,Dry,MinDepth,MaxError);
}
/** 核对正式碰撞中的水路和坡道。 */
static FAutoConsoleCommand AuditCmd(TEXT("Continent.CheckGradeCollision"),TEXT("检查河床与山路正式碰撞"),FConsoleCommandDelegate::CreateLambda([]{ AuditCollision(TEXT("TerrainGradeWork")); }));
/** 在原生河湖采样点检查正式碰撞。 */
static FAutoConsoleCommand WaterAudit(TEXT("Continent.CheckWaterCollision"),TEXT("检查原生河湖水深及地面"),FConsoleCommandDelegate::CreateLambda([]{ AuditCollision(TEXT("NativeWaters")); }));
/** 密集采样砂质河床的正式碰撞。 */
static FAutoConsoleCommand SandAudit(TEXT("Continent.CheckSandCollision"),TEXT("复核砂质河床过水断面"),FConsoleCommandDelegate::CreateLambda([]{ AuditCollision(TEXT("RiverbedRepair")); }));
/** 当前地形的批量高度导出、平滑和复核入口。 */
static FAutoConsoleCommand Cmd(TEXT("Continent.GradeTerrain"),TEXT("导出、更新或核对统一大陆地表"),FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
