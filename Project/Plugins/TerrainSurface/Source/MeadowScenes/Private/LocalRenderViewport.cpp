#include "LocalRenderViewport.h"
#include "LocalRenderManager.h"
#include "Engine/World.h"

void ULocalRenderViewport::Draw(FViewport* InViewport,FCanvas* SceneCanvas)
{
    UWorld* W=GetWorld();
    if(!W || !W->IsGameWorld() || W->GetNetMode()==NM_DedicatedServer){Super::Draw(InViewport,SceneCanvas);return;}
    if(CheckedWorld.Get()!=W)
    {
        CheckedWorld=W;HeldDraws=0;
        const FName Map(*UWorld::RemovePIEPrefix(W->GetOutermost()->GetName()));
        Released=!StartupGridMaps.Contains(Map);
    }
    if(Released || bDisableWorldRendering){Super::Draw(InViewport,SceneCanvas);return;}
    auto* M=W->GetSubsystem<ULocalRenderManager>();
    if(!M || !M->PrepareFirstWorldDraw())
    {
        ++HeldDraws;
        // 只在这一次绘制中抑制三维场景，不暂停世界、加载界面或分区流送。
        bDisableWorldRendering=true;
        Super::Draw(InViewport,SceneCanvas);
        bDisableWorldRendering=false;
        return;
    }
    Released=true;
    UE_LOG(LogTemp,Display,TEXT("RenderGrid.FirstWorldDraw map=%s frame=%llu held=%d actors=%d blocks=%d policies=%d retained=%d views=%d"),
        *W->GetOutermost()->GetName(),uint64(GFrameCounter),HeldDraws,M->GetIndexedActorCount(),M->GetBlockCount(),M->GetPolicyCount(),M->GetRetainedCount(),M->GetViewCount());
    Super::Draw(InViewport,SceneCanvas);
}
