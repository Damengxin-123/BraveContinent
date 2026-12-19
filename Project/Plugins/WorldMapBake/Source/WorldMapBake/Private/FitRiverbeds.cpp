#include "Editor.h"
#include "Operations/SelectiveTessellate.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "MeshPartition.h"
#include "Modifiers/MeshPartitionMeshProvider.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "UObject/SavePackage.h"

namespace FitRiverbeds
{
using namespace UE::Geometry;
using UE::MeshPartition::UMeshProviderModifier;
// 世界采样原点和分图宽度，单位米。
constexpr double West=-10112.00,North=-1536.00;
constexpr int32 Side=160;
/** 一米分辨率的河床改变量及局部细分权重。 */
struct FBedField
{
    TMap<FIntPoint,TArray<FVector2f>> Blocks; // 按世界分图坐标寻址。
    /** 从相邻格点插值，跨块顶点使用完全相同的数据。 */
    FVector2f Sample(FVector2D XY) const
    {
        const double X=XY.X-West,Y=XY.Y-North;
        const FIntPoint K(FMath::FloorToInt(X/Side),FMath::FloorToInt(Y/Side));
        const auto* Data=Blocks.Find(K);
        if(!Data)return FVector2f::ZeroVector;
        const double U=X-K.X*Side,V=Y-K.Y*Side;
        const int32 I=FMath::Clamp(FMath::FloorToInt(U),0,Side-1),J=FMath::Clamp(FMath::FloorToInt(V),0,Side-1);
        const auto* P=Data->GetData()+J*(Side+1)+I;
        return FMath::Lerp(FMath::Lerp(P[0],P[1],float(U-I)),FMath::Lerp(P[Side+1],P[Side+2],float(U-I)),float(V-J));
    }
};

/** 分裂过长的河道边，保留洞口、UV 和材质覆盖层。 */
bool Refine(FDynamicMesh3& M,const FTransform& T,const FBedField& Field)
{
    TArray<int32> Edges,Inner;
    Edges.Init(0,M.MaxEdgeID());
    Inner.Init(0,M.MaxTriangleID());
    for(int32 E:M.EdgeIndicesItr())
    {
        const auto V=M.GetEdgeV(E);
        const FVector A=T.TransformPosition(M.GetVertex(V.A))/100.0,B=T.TransformPosition(M.GetVertex(V.B))/100.0;
        const FVector2D X(A.X,A.Y),Y(B.X,B.Y);
        const double Weight=FMath::Max3(Field.Sample(X).Y,Field.Sample(Y).Y,Field.Sample((X+Y)*.5).Y);
        if(Weight<=.001)continue;
        const int32 N=FMath::Clamp(FMath::CeilToInt((X-Y).Size()/FMath::Lerp(7.0,1.65,Weight)-.00001),1,8);
        Edges[E]=N-1;
    }
    for(int32 F:M.TriangleIndicesItr())
    {
        const auto E=M.GetTriEdges(F);
        Inner[F]=FMath::Max3(Edges[E.A],Edges[E.B],Edges[E.C]);
    }
    FDynamicMesh3 Result;
    FSelectiveTessellate Tess(&M,&Result);
    auto Pattern=FSelectiveTessellate::CreateConcentricRingsTessellationPattern(&M,Edges,Inner);
    Tess.SetPattern(Pattern.Get());
    if(!Tess.Compute())return false;
    M=MoveTemp(Result);
    return true;
}

/** 在已保存的地形源上修整河床，全部几何验证通过后才写入外部包。 */
static void Apply(bool bShoals)
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || !W->GetWorldPartition() || W->GetOutermost()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图"))return;
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("RiverbedRepair");
    TArray<FString> Lines;FBedField Field;TSet<FString> Names;
    TArray<FVector> Spots; // 仅保留复测后实际过浅的小范围位置，Z 为向下修整量（米）。
    if(bShoals)
    {
        if(!FFileHelper::LoadFileToStringArray(Lines,*(Dir/TEXT("shoals.txt"))))return;
        for(const auto& L:Lines)
        {
            TArray<FString> V;L.ParseIntoArrayWS(V);if(V.Num()!=3)return;
            FVector P(FCString::Atod(*V[0]),FCString::Atod(*V[1]),FCString::Atod(*V[2]));
            if(P.ContainsNaN() || P.Z<=0 || P.Z>1.0)return;
            Spots.Add(P);
            for(int32 I:{-4,4})for(int32 J:{-4,4})
                Names.Add(FString::Printf(TEXT("地形_%02d_%02d"),1+int32(FMath::FloorToInt((P.X+I-West)/1280.0)),1+int32(FMath::FloorToInt((P.Y+J-North)/1280.0))));
        }
        Lines.Reset();
    }
    if(!FFileHelper::LoadFileToStringArray(Lines,*(Dir/TEXT("blocks.txt"))))return;
    for(auto& L:Lines)
    {
        TArray<FString> Words;L.ParseIntoArrayWS(Words);
        if(Words.Num()!=2)return;
        FIntPoint K(FCString::Atoi(*Words[0]),FCString::Atoi(*Words[1]));
        TArray<uint8> Bytes;
        if(!FFileHelper::LoadFileToArray(Bytes,*(Dir/FString::Printf(TEXT("bed_%d_%d.bin"),K.X,K.Y))) ||
            Bytes.Num()!=sizeof(FVector2f)*(Side+1)*(Side+1))return;
        auto& Values=Field.Blocks.Add(K);Values.SetNumUninitialized((Side+1)*(Side+1));
        FMemory::Memcpy(Values.GetData(),Bytes.GetData(),Bytes.Num());
        if(!bShoals) Names.Add(FString::Printf(TEXT("地形_%02d_%02d"),K.X/8+1,K.Y/8+1));
    }
    TArray<uint8> Baseline;
    if(!FFileHelper::LoadFileToArray(Baseline,*(Dir/TEXT("current.f32"))) || Baseline.Num()!=2561*3201*sizeof(float))return;
    TMap<FString,FGuid> IDs;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    {const auto Name=D->GetActorLabel().ToString();if(D->GetActorIsEditorOnly() && Names.Contains(Name))IDs.Add(Name,D->GetGuid());return true;});
    if(IDs.Num()!=Names.Num())return;
    /** 准备好且通过拓扑检查的单块数据。 */
    struct FOutput {FGuid Id; /* 现有 Actor 标识。 */ TUniquePtr<FDynamicMesh3> Mesh; /* 正式地形。 */};
    TArray<FOutput> Outputs;int64 Added=0,Moved=0;
    for(const auto& Pair:IDs)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Pair.Value);
        AActor* A=Ref.GetActor();auto* S=A?Cast<UMeshProviderModifier>(A->GetRootComponent()):nullptr;
        if(!S || !S->GetMesh() || !S->GetAffectedMeshPartition() || S->GetAffectedMeshPartition()->GetActorLabel()!=TEXT("大陆地形"))return;
        const FTransform T=S->GetComponentTransform();auto M=MakeUnique<FDynamicMesh3>(*S->GetMesh());
        for(int32 V:M->VertexIndicesItr())
        {
            const FVector P=T.TransformPosition(M->GetVertex(V))/100.0;const double X=(P.X-West)/10,Y=(P.Y-North)/10;
            const int32 I=FMath::RoundToInt(X),J=FMath::RoundToInt(Y);
            if(FMath::Abs(X-I)<.00001 && FMath::Abs(Y-J)<.00001 &&
                FMath::Abs(P.Z-reinterpret_cast<const float*>(Baseline.GetData())[I+2561*J]-(bShoals?Field.Sample(FVector2D(P.X,P.Y)).X:0.0))>.005)
            {UE_LOG(LogTemp,Error,TEXT("Riverbed changed since survey %s"),*Pair.Key);return;}
        }
        const int32 Before=M->VertexCount();
        if(!bShoals && !Refine(*M,T,Field)) { UE_LOG(LogTemp,Error,TEXT("Riverbed refinement failed %s"),*Pair.Key);return; }
        Added+=M->VertexCount()-Before;
        const auto Displace=[&](FVector2D XY)->double
        {
            if(!bShoals)return Field.Sample(XY).X;
            double Value=0;
            for(const auto& Spot:Spots)
            {
                const double W=1.0-(XY-FVector2D(Spot.X,Spot.Y)).SizeSquared()/16.0;
                if(W>0)Value=FMath::Max(Value,Spot.Z*W*W);
            }
            return -Value;
        };
        auto* N=M->HasAttributes()?M->Attributes()->PrimaryNormals():nullptr;TArray<int32> Elements;
        for(int32 V:M->VertexIndicesItr())
        {
            FVector P=T.TransformPosition(M->GetVertex(V))/100.0;const FVector2D XY(P.X,P.Y);
            const double Offset=Displace(XY);
            if(FMath::Abs(Offset)<.000001)continue;
            P.Z+=Offset;M->SetVertex(V,T.InverseTransformPosition(P*100.0));
            const double Dx=Displace(XY+FVector2D(.5,0))-Displace(XY-FVector2D(.5,0));
            const double Dy=Displace(XY+FVector2D(0,.5))-Displace(XY-FVector2D(0,.5));
            const auto Tilt=[&](FVector3f Original)
            {
                FVector Normal=T.GetRotation().RotateVector(FVector(Original)/T.GetScale3D());
                Normal.X-=Dx*Normal.Z;Normal.Y-=Dy*Normal.Z;
                return FVector3f((T.GetRotation().UnrotateVector(Normal)*T.GetScale3D()).GetSafeNormal());
            };
            if(N){Elements.Reset();N->GetVertexElements(V,Elements);for(int32 E:Elements)N->SetElement(E,Tilt(N->GetElement(E)));}
            if(M->HasVertexNormals())M->SetVertexNormal(V,Tilt(M->GetVertexNormal(V)));
            ++Moved;
        }
        if(!M->CheckValidity({},EValidityCheckFailMode::ReturnOnly)){UE_LOG(LogTemp,Error,TEXT("Invalid riverbed %s"),*Pair.Key);return;}
        Outputs.Add({Pair.Value,MoveTemp(M)});
    }
    for(auto& Out:Outputs)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Out.Id);AActor* A=Ref.GetActor();
        if(!A || A->GetPackage()==W->GetPackage())return;
        CastChecked<UMeshProviderModifier>(A->GetRootComponent())->SetMesh(MoveTemp(*Out.Mesh));
        A->MarkPackageDirty();auto* Pkg=A->GetPackage();FSavePackageArgs Args;Args.TopLevelFlags=RF_Standalone;
        if(!UPackage::SavePackage(Pkg,nullptr,*FPackageName::LongPackageNameToFilename(Pkg->GetName(),FPackageName::GetAssetPackageExtension()),Args))return;
        Out.Mesh.Reset();
    }
    UE_LOG(LogTemp,Display,TEXT("Riverbed saved tiles=%d inserted=%lld shaped=%lld"),Outputs.Num(),Added,Moved);
}
/** 按真水面复测结果，对局部浅点作羽化下压。 */
static FAutoConsoleCommand SpotCommand(TEXT("Continent.FitRiverShoals"),TEXT("修整实测浅点"),FConsoleCommandDelegate::CreateLambda([]{Apply(true);}));
/** 修整实际水面下的高分辨率砂质河床。 */
static FAutoConsoleCommand Command(TEXT("Continent.FitRiverbeds"),TEXT("细分并修整砂质河床"),FConsoleCommandDelegate::CreateLambda([]{Apply(false);}));
}
