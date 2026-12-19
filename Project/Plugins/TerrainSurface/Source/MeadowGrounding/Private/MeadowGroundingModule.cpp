#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "MeadowRegion.h"
#include "MeadowTerrainSampler.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "LevelEditorViewport.h"
#include "LandscapeComponent.h"
#include "LandscapeSubsystem.h"
#include "PCGComponent.h"
#endif

namespace
{
/** 只在关卡编辑状态预览区域贴地，停止拖动后才重新投影已生成的实例。 */
class FMeadowGroundingModule final:public IModuleInterface
{
#if WITH_EDITOR
    /** 每个区域的上次位置、地形变更和待处理时间。 */
    struct FState
    {
        /** 已处理的区域变换。 */ FTransform Last=FTransform::Identity;
        /** 是否已经取得初始变换。 */ bool Seen=false;
        /** 区域内的地形组件发生变化。 */ bool TerrainChanged=false;
        /** 等待鼠标释放后重新生成。 */ bool Pending=false;
        /** 最后一次变化的编辑器时间，秒。 */ double ChangedAt=0.;
    };
    /** 所有监视对象均为弱引用，不阻止世界分区卸载。 */
    TMap<TWeakObjectPtr<AMeadowRegion>,FState> States;
    /** 当前绑定的编辑器地形子系统。 */
    TWeakObjectPtr<ULandscapeSubsystem> Landscape;
    /** 地形更新通知句柄。 */
    FDelegateHandle ChangeHandle;
    /** 编辑器轻量预览定时器。 */
    FTSTicker::FDelegateHandle Timer;
    /** 解绑旧世界上的地形通知。 */
    void Detach()
    {
        if(auto* S=Landscape.Get())S->OnLandscapeProxyComponentDataChanged().Remove(ChangeHandle);
        Landscape.Reset();ChangeHandle.Reset();States.Empty();
    }
    /** 仅使与发生编辑的地形分块相交的景观失效。 */
    void Changed(ALandscapeProxy*,const FLandscapeProxyComponentDataChangedParams& P)
    {
        for(auto& Pair:States)if(auto* A=Pair.Key.Get())
        {
            const FVector Center=A->GetActorLocation();const double R=50.*FMath::Sqrt(FMath::Square(A->WidthMeters)+FMath::Square(A->LengthMeters));
            for(const auto* C:P.GetComponents())
                if(C && C->Bounds.GetBox().ExpandBy(R).IsInsideXY(Center))
                {Pair.Value.TerrainChanged=true;Pair.Value.ChangedAt=FPlatformTime::Seconds();break;}
        }
    }
    /** 校正区域位置和倾角；一次拖动或地形笔刷操作只触发一次最终生成。 */
    bool Tick(float)
    {
        if(!GEditor||GEditor->PlayWorld||IsGarbageCollecting()||GIsSavingPackage)return true;
        UWorld* W=GEditor->GetEditorWorldContext().World();if(!W||W->bIsTearingDown||W->WorldType!=EWorldType::Editor)return true;
        auto* Sub=W->GetSubsystem<ULandscapeSubsystem>();
        if(Sub!=Landscape.Get()){Detach();Landscape=Sub;if(Sub)ChangeHandle=Sub->OnLandscapeProxyComponentDataChanged().AddRaw(this,&FMeadowGroundingModule::Changed);}
        const double Now=FPlatformTime::Seconds();
        const bool Editing=GEditor->IsTransactionActive() || (GCurrentLevelEditingViewportClient && GCurrentLevelEditingViewportClient->IsTracking());
        for(TActorIterator<AMeadowRegion> I(W);I;++I)
        {
            auto* A=*I;if(!IsValid(A)||!A->Generator||!A->GetRootComponent()||!A->GetRootComponent()->IsRegistered())continue;
            auto& S=States.FindOrAdd(A);
            const auto T=A->GetActorTransform();
            if(!S.Seen||!T.Equals(S.Last,.001)||S.TerrainChanged)
            {
                const bool Moved=S.Seen && !T.Equals(S.Last,.001);
                const bool TerrainEdit=S.TerrainChanged;S.TerrainChanged=false;
                const FVector P=T.GetTranslation();FMeadowTerrainSampler Sampler(W,P,2.);
                auto Z=Sampler.Height(P);
                if(!Z.IsSet()){S.Seen=false;continue;}
                const auto Rot=T.Rotator();const bool Adjust=FMath::Abs(P.Z-Z.GetValue())>.05 || FMath::Abs(Rot.Pitch)>.001 || FMath::Abs(Rot.Roll)>.001;
                if(Adjust)
                    A->SetActorLocationAndRotation(FVector(P.X,P.Y,Z.GetValue()),FRotator(0,Rot.Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
                S.Last=A->GetActorTransform();S.Seen=true;
                if(Moved||Adjust||TerrainEdit){S.Pending=true;S.ChangedAt=Now;}
            }
            if(S.Pending&&!Editing&&Now-S.ChangedAt>.35&&!A->Generator->IsGenerating()&&!A->Generator->IsCleaningUp())
            {
                S.Pending=false;
                if(A->Generator->GetGraph()&&A->Generator->bGenerated)A->RebuildScene();
            }
        }
        for(auto I=States.CreateIterator();I;++I)if(!I.Key().IsValid())I.RemoveCurrent();
        return true;
    }
#endif
public:
    /** 仅在交互编辑器开启贴地预览。 */
    void StartupModule() override
    {
#if WITH_EDITOR
        if(!IsRunningCommandlet())Timer=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this,&FMeadowGroundingModule::Tick),.10f);
#endif
    }
    /** 关闭时释放预览回调。 */
    void ShutdownModule() override
    {
#if WITH_EDITOR
        FTSTicker::GetCoreTicker().RemoveTicker(Timer);Detach();
#endif
    }
};
}
IMPLEMENT_MODULE(FMeadowGroundingModule,MeadowGrounding)
