#include "MeadowSceneBase.h"
#include "MixedForest.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

/** 开启树林分档，设为零时使用原有的区域距离策略，供实机对照。 */
static TAutoConsoleVariable<int32> CVarForestTiers(TEXT("bc.Forest.DistanceTiers"),1,TEXT("多树种树林距离分档开关"));
/** 为零时由 Nanite 选择几何细节；设为一可重现此前的传统最低 LOD 限制。 */
static TAutoConsoleVariable<int32> CVarForestLegacyMinLOD(TEXT("bc.Forest.NaniteLegacyMinLOD"),0,TEXT("对 Nanite 树木继续使用传统最低 LOD 限制"));
/** 可在游戏预览中单独关闭代理，测量补回远处树荫的成本。 */
static TAutoConsoleVariable<int32> CVarForestShadeProxy(TEXT("bc.Forest.ShadeProxy"),1,TEXT("启用已配置的树林简化投影"));
#include "PCGComponent.h"
#include "PCGManagedResource.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "TimerManager.h"

int32 AMeadowSceneBase::ManagedMeshCount() const
{
    int32 Count=0;
    if(Generator)Generator->ForEachManagedResource([&](UPCGManagedResource* Resource){
        if(auto* I=Cast<UPCGManagedISMComponent>(Resource);I && IsValid(I->GetComponent()) && I->GetComponent()->GetOwner()==this) ++Count;
    });
    return Count;
}
void AMeadowSceneBase::BeginPlay()
{
    Super::BeginPlay();
    if(!Generator || GetNetMode()==NM_DedicatedServer)return;
    Generator->OnPCGGraphGeneratedExternal.AddUniqueDynamic(this,&AMeadowSceneBase::RefreshManagedMeshes);
    Generator->OnPCGGraphCleanedExternal.AddUniqueDynamic(this,&AMeadowSceneBase::RefreshManagedMeshes);
    RefreshManagedMeshes(Generator);

}
void AMeadowSceneBase::RestoreMeshes()
{
    for(const auto& S:Meshes)if(auto* C=S.Mesh.Get())
    {
        if(S.Tier || (!S.Roots.IsEmpty() && C->bCastDynamicShadow!=S.Dynamic)){C->bCastDynamicShadow=S.Dynamic;C->bOverrideMinLOD=S.OverrideLOD;C->MinLOD=S.MinLOD;C->MarkRenderStateDirty();}
        if(WpoOff||S.Tier){C->SetEvaluateWorldPositionOffset(S.Wpo);C->SetEvaluateWorldPositionOffsetInRayTracing(S.RayWpo);}
        if(ShadowOff||S.Tier)C->SetCastShadow(S.Shadow);
    }
    if(ShadeProxies){ShadeProxies->DestroyComponent();ShadeProxies=nullptr;}
    ShadeGroups.Reset();
    Meshes.Reset();LocalBounds.Init();WpoOff=false;ShadowOff=false;
}
void AMeadowSceneBase::EndPlay(const EEndPlayReason::Type Reason)
{
    if(auto* M=GetWorld()->GetSubsystem<ULocalRenderManager>())M->UnregisterPolicy(this);
    if(Generator)
    {
        Generator->OnPCGGraphGeneratedExternal.RemoveDynamic(this,&AMeadowSceneBase::RefreshManagedMeshes);
        Generator->OnPCGGraphCleanedExternal.RemoveDynamic(this,&AMeadowSceneBase::RefreshManagedMeshes);
    }
    RestoreMeshes();Super::EndPlay(Reason);
}
void AMeadowSceneBase::RefreshManagedMeshes(UPCGComponent* Changed)
{
    RestoreMeshes();
    if(!Changed || !GetWorld() || !GetWorld()->IsGameWorld())return;
    const FMatrix Inverse=GetActorTransform().ToInverseMatrixWithScale();
    Changed->ForEachManagedResource([&](UPCGManagedResource* Resource)
    {
        auto* I=Cast<UPCGManagedISMComponent>(Resource);
        UInstancedStaticMeshComponent* C=I?I->GetComponent():nullptr;
        if(!IsValid(C)||C->GetOwner()!=this||!C->GetInstanceCount())return;
        Meshes.Add({C,!!C->bEvaluateWorldPositionOffset,!!C->bEvaluateWorldPositionOffsetInRayTracing,!!C->CastShadow});
        auto& S=Meshes.Last();
        if(IsA<AMixedForest>() && C->GetStaticMesh())
        {
            S.Dynamic=C->bCastDynamicShadow;S.OverrideLOD=C->bOverrideMinLOD;S.MinLOD=C->MinLOD;
            S.LastLOD=FMath::Max(0,C->GetStaticMesh()->GetNumLODs()-1);
            S.Roots.Reserve(C->GetInstanceCount());
            for(int32 J=0;J<C->GetInstanceCount();++J)
            {
                FTransform T;
                if(C->GetInstanceTransform(J,T,true)){const auto Root=GetActorTransform().InverseTransformPosition(T.GetLocation());S.Roots.Add(Root);LocalBounds+=Root;}
            }
        }
        LocalBounds+=C->Bounds.GetBox().TransformBy(Inverse);
    });
    BuildShadeProxies();
    RegisterRenderRange();
}
void AMeadowSceneBase::RegisterRenderRange()
{
    if(auto* M=GetWorld()->GetSubsystem<ULocalRenderManager>())
    {
        if(Meshes.IsEmpty() || !LocalBounds.IsValid){M->UnregisterPolicy(this);return;}
        const auto* F=Cast<AMixedForest>(this);
        M->RegisterSpatialPolicy(this,this,LocalBounds.TransformBy(GetActorTransform().ToMatrixWithScale()),FMath::Max3(WpoDistanceMeters,ShadowDistanceMeters,F?F->DynamicShadowDistanceMeters:0.f));
    }
}
void AMeadowSceneBase::BuildShadeProxies()
{
    const auto* F=Cast<AMixedForest>(this);
    if(!F || !F->ShadeProxyMesh || Meshes.IsEmpty())return;
    TMap<FIntVector,int32> Cells;
    const FVector SourceExtent=F->ShadeProxyMesh->GetBounds().BoxExtent.ComponentMax(FVector(1.));
    for(int32 I=0;I<Meshes.Num();++I)
    {
        const auto& S=Meshes[I];auto* C=S.Mesh.Get();
        if(!C || !S.Shadow || !S.Dynamic || !C->GetStaticMesh())continue;
        const FBox MeshBox=C->GetStaticMesh()->GetBoundingBox();
        for(int32 J=0;J<C->GetInstanceCount();++J)
        {
            FTransform World;
            if(!C->GetInstanceTransform(J,World,true))continue;
            const FBox B=MeshBox.TransformBy(World.GetRelativeTransform(GetActorTransform()));
            const FVector E=B.GetExtent(), P=B.GetCenter()+FVector(0,0,.36*E.Z);
            // 按 8.00 米平面网格分组；高度差大的树冠分层，保留坡地间隙。
            const FIntVector Key(FMath::FloorToInt(P.X/800.),FMath::FloorToInt(P.Y/800.),FMath::FloorToInt(P.Z/600.));
            int32* Found=Cells.Find(Key);
            const int32 Id=Found?*Found:ShadeGroups.AddDefaulted();
            if(!Found)Cells.Add(Key,Id);
            auto& G=ShadeGroups[Id];const FVector Radius=E*FVector(.76,.76,.43);
            G.Bounds+=P-Radius;G.Bounds+=P+Radius;G.Sources.Add(I);
        }
    }
    if(ShadeGroups.IsEmpty())return;
    ShadeProxies=NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
    ShadeProxies->SetupAttachment(GetRootComponent());ShadeProxies->SetMobility(EComponentMobility::Movable);
    ShadeProxies->SetStaticMesh(F->ShadeProxyMesh);ShadeProxies->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShadeProxies->SetCanEverAffectNavigation(false);ShadeProxies->SetGenerateOverlapEvents(false);
    ShadeProxies->SetRenderInMainPass(false);ShadeProxies->SetRenderInDepthPass(false);
    ShadeProxies->SetVisibleInRayTracing(false);ShadeProxies->bAffectDistanceFieldLighting=false;
    ShadeProxies->bAffectDynamicIndirectLighting=false;ShadeProxies->bUseAsOccluder=false;
    ShadeProxies->SetEvaluateWorldPositionOffset(false);ShadeProxies->SetCastShadow(true);
    ShadeProxies->ComponentTags.Add(TEXT("树林简化投影"));
    for(auto& G:ShadeGroups)
    {
        G.Transform=FTransform(FQuat::Identity,G.Bounds.GetCenter(),G.Bounds.GetExtent()/SourceExtent);
        FTransform Hidden=G.Transform;Hidden.SetScale3D(FVector::ZeroVector);
        ShadeProxies->AddInstance(Hidden);
    }
    ShadeProxies->RegisterComponent();
}
void AMeadowSceneBase::UpdateShadeProxies()
{
    if(!ShadeProxies)return;
    const bool Enable=CVarForestShadeProxy.GetValueOnGameThread()!=0;
    if(bool(ShadeProxies->CastShadow)!=Enable)ShadeProxies->SetCastShadow(Enable);
    if(!Enable)return;
    for(int32 I=0;I<ShadeGroups.Num();++I)
    {
        auto& G=ShadeGroups[I];int32 Far=0;
        for(int32 Id:G.Sources)if(auto* C=Meshes[Id].Mesh.Get())
            if(!C->CastShadow || !C->bCastDynamicShadow)++Far;
        const bool Active=Far*2>=G.Sources.Num();
        if(Active==G.Active)continue;
        FTransform T=G.Transform;if(!Active)T.SetScale3D(FVector::ZeroVector);
        ShadeProxies->UpdateInstanceTransform(I,T,false,false,true);G.Active=Active;
    }
}
void AMeadowSceneBase::ApplyLocalViews_Implementation(const TArray<FVector>& WorldViews)
{
    if(!LocalBounds.IsValid || Meshes.IsEmpty() || !GetWorld())return;
    const FBox B=LocalBounds.TransformBy(GetActorTransform().ToMatrixWithScale());
    double D=MAX_dbl;
    TArray<FVector,TInlineAllocator<2>> Eyes;
    const auto* Forest=Cast<AMixedForest>(this);
    for(const FVector& Eye:WorldViews)
    {
        if(Forest)Eyes.Add(GetActorTransform().InverseTransformPosition(Eye));
        D=FMath::Min(D,B.ComputeSquaredDistanceToPoint(Eye));
    }
    if(D==MAX_dbl)return;
    // 返回近景时留出最多 8.00 米的缓冲，跨越阈值才更新组件渲染状态；零值保留资产设置。
    auto Far=[D](double M,bool WasFar){return M>0 && D>FMath::Square((M-(WasFar?FMath::Min(8.,M*.15):0.))*100.);};
    const bool W=Far(WpoDistanceMeters,WpoOff), H=Far(ShadowDistanceMeters,ShadowOff);
    if(Forest)
    {
        const bool Enabled=CVarForestTiers.GetValueOnGameThread()!=0;
        static const auto* NaniteEnabled=IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("r.Nanite"));
        const bool AutoNanite=NaniteEnabled && NaniteEnabled->GetValueOnGameThread()!=0 && CVarForestLegacyMinLOD.GetValueOnGameThread()==0;
        for(auto& S:Meshes)if(auto* C=S.Mesh.Get())
        {
            double DistSq=MAX_dbl;
            if(Enabled)for(const FVector& Eye:Eyes)for(const FVector& Root:S.Roots)
                DistSq=FMath::Min(DistSq,GetActorTransform().TransformVector(Eye-Root).SizeSquared());
            // 每组按最近的树保留细节，防止共用组件的近树突然变成远景。
            auto Beyond=[DistSq](double M,bool Was){return M>0 && DistSq>FMath::Square(100.*(M-(Was?FMath::Min(8.,M*.15):0.)));};
            uint8 Tier=0;
            if(Enabled && !Eyes.IsEmpty() && !S.Roots.IsEmpty())
                Tier=Beyond(ShadowDistanceMeters,S.Tier==2)?2:Beyond(WpoDistanceMeters,S.Tier>=1)?1:0;
            const bool Wind=Enabled?Tier>0:W, NoShadow=Enabled?Tier==2:H;
            const bool OverrideDynamic=Enabled && Forest->DynamicShadowDistanceMeters>0.f && !Eyes.IsEmpty() && !S.Roots.IsEmpty();
            const bool Dynamic=S.Dynamic && (OverrideDynamic?!Beyond(Forest->DynamicShadowDistanceMeters,!C->bCastDynamicShadow):Tier==0);
            // 仅跳过树木距离档对传统 LOD 的限制；风动和阴影仍使用同一个档位。
            const bool SkipLOD=AutoNanite && !C->IsDisallowNanite() && !C->IsForceDisableNanite() && C->HasValidNaniteData();
            const bool UseTierLOD=Tier>0 && !SkipLOD;
            const bool Override=S.OverrideLOD || UseTierLOD;
            const int32 Min=UseTierLOD?FMath::Max(S.OverrideLOD?S.MinLOD:0,Tier==2?S.LastLOD:FMath::Max(0,S.LastLOD-1)):S.MinLOD;
            if(C->bCastDynamicShadow!=Dynamic || C->bOverrideMinLOD!=Override || C->MinLOD!=Min)
            {
                C->bCastDynamicShadow=Dynamic;C->bOverrideMinLOD=Override;C->MinLOD=Min;C->MarkRenderStateDirty();
            }
            if(C->bEvaluateWorldPositionOffset!=(S.Wpo&&!Wind))C->SetEvaluateWorldPositionOffset(S.Wpo&&!Wind);
            if(C->bEvaluateWorldPositionOffsetInRayTracing!=(S.RayWpo&&!Wind))C->SetEvaluateWorldPositionOffsetInRayTracing(S.RayWpo&&!Wind);
            if(C->CastShadow!=(S.Shadow&&!NoShadow))C->SetCastShadow(S.Shadow&&!NoShadow);
            S.Tier=Tier;
        }
        UpdateShadeProxies();
        WpoOff=!Enabled&&W;ShadowOff=!Enabled&&H;
        return;
    }
    if(W==WpoOff && H==ShadowOff)return;
    for(const auto& S:Meshes)if(auto* C=S.Mesh.Get())
    {
        if(W!=WpoOff && S.Wpo)C->SetEvaluateWorldPositionOffset(!W);
        if(W!=WpoOff && S.RayWpo)C->SetEvaluateWorldPositionOffsetInRayTracing(!W);
        if(H!=ShadowOff && S.Shadow)C->SetCastShadow(!H);
    }
    WpoOff=W;ShadowOff=H;
}
