#include "MeadowGroundingSettings.h"
#include "MeadowTerrainSampler.h"
#include "MeadowRegion.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "Data/PCGPointData.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "StaticMeshResources.h"
#include "Engine/StaticMesh.h"

namespace
{
#if WITH_EDITOR
/** 在已摆直的土包渲染三角形上求最高交点，使细草实际扎在土包表面。 */
TOptional<double> SurfaceZ(const UStaticMesh* M,const FTransform& T,const FVector& P)
{
    const FVector V=T.InverseTransformPosition(P); const FBox B=M->GetBoundingBox();
    if(!B.IsInsideXY(V) || !M->GetRenderData() || M->GetRenderData()->LODResources.IsEmpty())return {};
    const auto& L=M->GetRenderData()->LODResources[0];const auto Ind=L.IndexBuffer.GetArrayView();
    const auto& VB=L.VertexBuffers.PositionVertexBuffer;TOptional<double> Z;
    for(int32 I=0;I+2<Ind.Num();I+=3)
    {
        const FVector A(VB.VertexPosition(Ind[I])), D=FVector(VB.VertexPosition(Ind[I+1]))-A, E=FVector(VB.VertexPosition(Ind[I+2]))-A;
        const double Det=D.X*E.Y-D.Y*E.X;if(FMath::Abs(Det)<.00001)continue;
        const double X=V.X-A.X,Y=V.Y-A.Y,U=(X*E.Y-Y*E.X)/Det,F=(D.X*Y-D.Y*X)/Det;
        if(U<-.00001||F<-.00001||U+F>1.00001)continue;
        const double H=T.GetTranslation().Z+(A.Z+U*D.Z+F*E.Z)*T.GetScale3D().Z;
        if(!Z.IsSet()||H>Z.GetValue())Z=H;
    }
    return Z;
}
#endif

/** 在标准实例生成器前校正每个实例，原始 PCG 点和网格不被修改。 */
class FMeadowGroundingElement final:public IPCGElement
{
    /** 地形碰撞和编辑器网格读取在主线程执行。 */
    bool CanExecuteOnlyOnMainThread(FPCGContext*) const override{return true;}
    /** 地形高度可能在点不变的情况下被雕刻。 */
    bool IsCacheable(const UPCGSettings*)const override{return false;}
    /** 校正根部、网格底边及草皮表层高度。 */
    bool ExecuteInternal(FPCGContext* Context) const override
    {
#if WITH_EDITOR
        auto* A=Cast<AMeadowRegion>(Context->GetTargetActor(nullptr));if(!A||!A->GetWorld()||A->GetWorld()->WorldType!=EWorldType::Editor)return true;
        FMeadowTerrainSampler Terrain(A->GetWorld(),A->GetActorLocation(),(A->LengthMeters+A->WidthMeters)*50.+1000.);
        TMap<FSoftObjectPath,UStaticMesh*> Meshes;
        for(const FPCGTaggedData& In:Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
        {
            const auto* Source=Cast<UPCGPointData>(In.Data);if(!Source)continue;
            auto* Copy=CastChecked<UPCGPointData>(Source->DuplicateData(Context,true));
            const auto* Attr=Copy->ConstMetadata()->GetConstTypedAttribute<FSoftObjectPath>(FName(TEXT("景观网格")));if(!Attr)continue;
            auto& Points=Copy->GetMutablePoints();
            TArray<TPair<UStaticMesh*,FTransform>> Supports;
            TArray<int32> Grass;
            TArray<FPCGPoint> Kept;Kept.Reserve(Points.Num());
            for(FPCGPoint Pt:Points)
            {
                const FSoftObjectPath Path=Attr->GetValueFromItemKey(Pt.MetadataEntry);
                auto*& Mesh=Meshes.FindOrAdd(Path);if(!Mesh)Mesh=Cast<UStaticMesh>(Path.TryLoad());if(!Mesh)continue;
                FVector P=Pt.Transform.GetTranslation();auto Z=Terrain.Height(P);if(!Z.IsSet())continue;
                const FString S=Path.ToString();
                const bool GroundMesh=S.Contains(TEXT("/地表网格/")), Rock=S.Contains(TEXT("/Rocks/")), IsGrass=S.Contains(TEXT("/Grass/"));
                const double Scale=Pt.Transform.GetScale3D().Z;
                // 土包的薄裙边位于导入原点以下；其它网格以底边为锚点。石脚和根部只保留少量入土。
                const double Bottom=GroundMesh?0.:Mesh->GetBoundingBox().Min.Z*Scale;
                const double Burial=GroundMesh?2.5:Rock?8.*Scale:S.Contains(TEXT("/Trees/"))?3.*Scale:S.Contains(TEXT("/Props/"))?3.*Scale:1.*Scale;
                P.Z=Z.GetValue()-Bottom-Burial;
                Pt.Transform.SetTranslation(P);Pt.Transform.SetRotation(FRotator(0,Pt.Transform.Rotator().Yaw,0).Quaternion());
                const int32 Id=Kept.Add(Pt);
                if(GroundMesh)Supports.Emplace(Mesh,Pt.Transform);
                if(IsGrass)Grass.Add(Id);
            }
            for(int32 I:Grass)
            {
                auto& Pt=Kept[I];FVector P=Pt.Transform.GetTranslation();
                const double Root=Pt.BoundsMin.Z*Pt.Transform.GetScale3D().Z;
                for(const auto& T:Supports)
                    if(auto Top=SurfaceZ(T.Key,T.Value,P);Top.IsSet())P.Z=FMath::Max(P.Z,Top.GetValue()-Root-1.);
                Pt.Transform.SetTranslation(P);
            }
            Points=MoveTemp(Kept);
            auto& Out=Context->OutputData.TaggedData.Add_GetRef(In);Out.Data=Copy;Out.Pin=PCGPinConstants::DefaultOutputLabel;
        }
#endif
        return true;
    }
};
}
FPCGElementPtr UMeadowGroundingSettings::CreateElement()const{return MakeShared<FMeadowGroundingElement>();}
