#include "MeadowSceneBase.h"
#include "MeadowScatter.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "Data/PCGPointData.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "LandscapeProxy.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"

namespace
{
/** 在编辑器按区域参数采样；游戏中的显式调用也不执行生成。 */
class FMeadowSceneDispatch final : public IPCGElement
{
    /** 地形命中检查和资产读取在游戏线程完成。 */
    bool CanExecuteOnlyOnMainThread(FPCGContext*) const override{return true;}
    /** 种子、范围和场景障碍均取自区域当前状态。 */
    bool IsCacheable(const UPCGSettings*) const override{return false;}
    /** 产生网格路径、位置、方向与缩放；实例由标准 PCG 静态网格节点管理。 */
    bool ExecuteInternal(FPCGContext* Context) const override
    {
#if WITH_EDITOR
        auto* A=Cast<AMeadowSceneBase>(Context->GetTargetActor(nullptr));
        if(!A||!A->GetWorld()||A->GetWorld()->WorldType!=EWorldType::Editor)return true;
        auto* Data=FPCGContext::NewObject_AnyThread<UPCGPointData>(Context);
        auto* Meta=Data->MutableMetadata();
        auto* Attr=Meta->CreateAttribute<FSoftObjectPath>(FName(TEXT("景观网格")),FSoftObjectPath(),false,false);
        auto& Points=Data->GetMutablePoints();
        FRandomStream Rand(A->LayoutSeed);
        const double RX=FMath::Max(3.,A->LengthMeters*.5),RY=FMath::Max(3.,A->WidthMeters*.5);
        const FTransform Frame(A->GetActorRotation(), A->GetActorLocation());
        const FString Pack=TEXT("/Game/ANGRY_MESH/StylizedPack_MeadowEnvironment/Meshes/");
        TMap<FString,UStaticMesh*> Meshes;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(MeadowPCG),true,A);
        TArray<FBox2D> Blocks;
        TArray<uint8> Bytes;
        if(FFileHelper::LoadFileToArray(Bytes,*(IPluginManager::Get().FindPlugin(TEXT("TerrainSurface"))->GetBaseDir()/TEXT("Resources/GrassCover.bin")))&&Bytes.Num()>=8)
        {
            FMemoryReader Reader(Bytes);uint32 Id;int32 Count;Reader<<Id<<Count;
            if(Id==0x31564347 && Count>=0 && 8+int64(Count)*24==Bytes.Num())
            for(int32 I=0;I<Count;++I)
            {
                int32 X,Y,U,V;float Z0,Z1;Reader<<X<<Y<<U<<V<<Z0<<Z1;
                FVector2D O(A->GetActorLocation().X*.01,A->GetActorLocation().Y*.01);
                double R=RX+RY+8;
                if(X<O.X+R&&U>O.X-R&&Y<O.Y+R&&V>O.Y-R) Blocks.Emplace(FVector2D(X,Y),FVector2D(U,V));
            }
        }
        // 每个有体积的实例落在真实地表，坡面切线用于土包和倒木贴地。
        auto Add=[&](const FString& Path,double X,double Y,double Size,double Lift,bool Tilt,double FixedYaw=-9999.)->bool
        {
            if(FMath::Abs(X)>RX||FMath::Abs(Y)>RY)return false;
            FString Full=Path.StartsWith(TEXT("/"))?Path:Pack+Path;
            auto*& Mesh=Meshes.FindOrAdd(Full);
            if(!Mesh){FString Name;Full.Split(TEXT("/"),nullptr,&Name,ESearchCase::CaseSensitive,ESearchDir::FromEnd);Mesh=LoadObject<UStaticMesh>(nullptr,*(Full+TEXT(".")+Name));}
            if(!Mesh)return false;
            FVector P=Frame.TransformPosition(FVector(X*100,Y*100,0));FHitResult Hit;
            const FVector2D XY(P.X*.01,P.Y*.01);
            const double Margin=FMath::Max(.20,Mesh->GetBounds().BoxExtent.GetAbsMax()*Size*.009);
            for(const auto& B:Blocks)if(B.ComputeSquaredDistanceToPoint(XY)<FMath::Square(Margin))return false;
            if(!A->GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,15000),P-FVector(0,0,15000),ECC_Visibility,Q)||
                !Cast<ALandscapeProxy>(Hit.GetActor())||Hit.ImpactNormal.Z<.86)return false;
            double Yaw=FixedYaw<-9000?Rand.FRandRange(-180,180):FixedYaw;
            FQuat Rot=FRotator(0,Yaw+A->GetActorRotation().Yaw,0).Quaternion();
            if(Tilt) Rot=FQuat::FindBetweenNormals(FVector::UpVector,Hit.ImpactNormal)*Rot;
            auto& Pt=Points.AddDefaulted_GetRef();
            Pt.Transform=FTransform(Rot,Hit.ImpactPoint+FVector(0,0,Lift*100),FVector(Size));
            Pt.Density=1;Pt.Seed=Rand.GetUnsignedInt();Pt.MetadataEntry=Meta->AddEntry();
            Attr->SetValue(Pt.MetadataEntry,FSoftObjectPath(Mesh));
            Pt.BoundsMin=Mesh->GetBoundingBox().Min;Pt.BoundsMax=Mesh->GetBoundingBox().Max;
            return true;
        };
        const double Area=RX*RY*UE_PI;
        FMeadowScatter Scatter{Rand,RX,RY,Area,Add};
        A->BuildLayout(Scatter);
        auto& Out=Context->OutputData.TaggedData.Emplace_GetRef();Out.Data=Data;Out.Pin=PCGPinConstants::DefaultOutputLabel;
#endif
        return true;
    }
};
}
FPCGElementPtr UMeadowSceneDispatchSettings::CreateElement() const{return MakeShared<FMeadowSceneDispatch>();}
