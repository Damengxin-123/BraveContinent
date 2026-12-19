#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "HAL/IConsoleManager.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeSubsystem.h"
#include "LandscapeEditTypes.h"
#include "LandscapeGrassType.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
/** 同时检查当前编辑器世界与游戏世界的草图，输出为单行以便对照。 */
void Audit(const TArray<FString>& Args)
{
    if(Args.Num()<2)return;
    const FVector P(FCString::Atod(*Args[0])*100.,FCString::Atod(*Args[1])*100.,0);
    for(const FWorldContext& WC:GEngine->GetWorldContexts())
    {
        UWorld* W=WC.World();if(!W || !(W->WorldType==EWorldType::Editor || W->WorldType==EWorldType::PIE))continue;
        int32 Count=0,Valid=0,Empty=0;
        for(TActorIterator<ALandscapeProxy> It(W);It;++It)
        {
            ALandscapeProxy* A=*It;
            for(ULandscapeComponent* C:A->LandscapeComponents)
            {
                if(!C)continue; const auto& D=C->GrassData.Get();++Count;Valid+=(D.NumElements>=0);Empty+=D.WeightOffsets.IsEmpty();
                if(!C->Bounds.GetBox().IsInsideXY(P))continue;
                const FVector Local=C->GetComponentTransform().InverseTransformPosition(P);
                const int32 Side=C->ComponentSizeQuads+1, X=FMath::Clamp(FMath::RoundToInt(Local.X),0,Side-1),Y=FMath::Clamp(FMath::RoundToInt(Local.Y),0,Side-1);
                FString Info;
                for(const auto& Pair:D.WeightOffsets)
                {
                    uint8 Max=0;int32 Nonzero=0;
                    if(Pair.Value<0 || Pair.Value+D.NumElements>D.HeightWeightData.Num() || D.NumElements<=0)continue;
                    const uint8* B=D.HeightWeightData.GetData()+Pair.Value;
                    for(int I=0;I<D.NumElements;++I){Max=FMath::Max(Max,B[I]);Nonzero+=(B[I]>0);}
                    int V=Y*Side+X<D.NumElements?B[Y*Side+X]:-1;
                    const auto& Named=C->GetNamedGrassTypes(); auto G=Named.Find(Pair.Key);
                    Info+=FString::Printf(TEXT(" %s=%s:%d/max%d/nonzero%d"),*Pair.Key.ToString(),G&&G->Get()?*G->Get()->GetName():TEXT("?"),V,Max,Nonzero);
                }
                int32 Components=0,Instances=0,Near=0;
                TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Cs(A);
                const FIntProperty* Prop=FindFProperty<FIntProperty>(UHierarchicalInstancedStaticMeshComponent::StaticClass(),TEXT("InstanceCountToRender"));
                for(auto* H:Cs){if(!H || !H->GetStaticMesh())continue;++Components;int N=Prop?Prop->GetPropertyValue_InContainer(H):0;Instances+=N;
                    auto B=H->Bounds.GetBox();if(B.Min.X<P.X+8000 && B.Max.X>P.X-8000 && B.Min.Y<P.Y+8000 && B.Max.Y>P.Y-8000)Near+=N;}
                UE_LOG(LogTemp,Display,TEXT("GrassAudit %s %s vertex %d,%d num %d weights:%s grassHISM=%d render=%d near=%d"),*W->GetName(),*A->GetActorLabel(),X,Y,D.NumElements,*Info,Components,Instances,Near);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("GrassAudit %s components=%d valid=%d noChannels=%d"),*W->GetName(),Count,Valid,Empty);
    }
}
/** 官方阻塞式草图构建，需先加载主地形代理。 */
void Bake()
{
    if(GEditor && !GEditor->PlayWorld)
        UE::Landscape::BuildGrassMaps(UE::Landscape::EBuildFlags::WriteFinalLog);
}
/** 注册项目编辑器专用核验命令。 */
class FGrassAuditModule final:public IModuleInterface
{
    /** 草图与实例诊断命令。 */
    IConsoleObject* AuditCommand=nullptr;
    /** 草图烘焙命令。 */
    IConsoleObject* BakeCommand=nullptr;
public:
    /** 加载时注册命令。 */
    void StartupModule() override
    {
        AuditCommand=IConsoleManager::Get().RegisterConsoleCommand(TEXT("MeadowGrass.Audit"),TEXT("按世界坐标 X Y（米）核对编辑器及 PIE 的草图和渲染实例。"),FConsoleCommandWithArgsDelegate::CreateStatic(&Audit));
        BakeCommand=IConsoleManager::Get().RegisterConsoleCommand(TEXT("MeadowGrass.Bake"),TEXT("为已加载地形构建草图，请在编辑器中保存。"),FConsoleCommandDelegate::CreateStatic(&Bake));
    }
    /** 卸载时注销命令。 */
    void ShutdownModule() override
    {
        IConsoleManager::Get().UnregisterConsoleObject(AuditCommand);IConsoleManager::Get().UnregisterConsoleObject(BakeCommand);
    }
};
}
IMPLEMENT_MODULE(FGrassAuditModule,LandscapeGrassAudit)
