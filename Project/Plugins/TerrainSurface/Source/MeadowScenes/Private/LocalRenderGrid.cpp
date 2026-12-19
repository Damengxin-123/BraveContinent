#include "LocalRenderManager.h"
#include "LocalSceneryPolicyComponent.h"
#include "MeadowSceneBase.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
/** 平面大区块边长为 128.00 米，负坐标按向下取整归格。 */
constexpr double CellSize=12800.0;
/** 转换世界坐标为本地渲染索引，不改变 World Partition 的运行时网格。 */
FIntPoint BlockKey(const FVector& P){return FIntPoint(FMath::FloorToInt(P.X/CellSize),FMath::FloorToInt(P.Y/CellSize));}
/** 检查影响范围是否接触镜头所在整格；预留跨边界可见的邻格。 */
bool Touches(const FBox& B,const FIntPoint& K)
{
    const double X=double(K.X)*CellSize,Y=double(K.Y)*CellSize;
    return B.IsValid && B.Min.X<=X+CellSize && B.Max.X>=X && B.Min.Y<=Y+CellSize && B.Max.Y>=Y;
}
/** 缓存可能改变远景结果的全局开关；静止时也响应调试和画质切换。 */
uint32 RenderOptions()
{
    static IConsoleVariable* Vars[]={
        IConsoleManager::Get().FindConsoleVariable(TEXT("bc.Forest.DistanceTiers")),
        IConsoleManager::Get().FindConsoleVariable(TEXT("bc.Forest.NaniteLegacyMinLOD")),
        IConsoleManager::Get().FindConsoleVariable(TEXT("bc.Forest.ShadeProxy")),
        IConsoleManager::Get().FindConsoleVariable(TEXT("r.Nanite"))};
    uint32 Key=0;for(auto* V:Vars)if(V)Key=HashCombineFast(Key,GetTypeHash(V->GetInt()));return Key;
}
}

void ULocalRenderManager::OnWorldBeginPlay(UWorld& W)
{
    Super::OnWorldBeginPlay(W);
    for(ULevel* L:W.GetLevels())OnLevelIn(L,&W);
    InitialScanDone=true;
    UE_LOG(LogTemp,Display,TEXT("RenderGrid.InitialIndex map=%s frame=%llu actors=%d blocks=%d"),*W.GetOutermost()->GetName(),uint64(GFrameCounter),Actors.Num(),ActorCounts.Num());
}
void ULocalRenderManager::OnLevelIn(ULevel* L,UWorld* W)
{
    if(!L || W!=GetWorld())return;
    for(AActor* A:L->Actors)if(IsValid(A))Track(A);
}
void ULocalRenderManager::OnLevelOut(ULevel* L,UWorld* W)
{
    if(!L || W!=GetWorld())return;
    for(AActor* A:L->Actors)if(A)Forget(A);
}
void ULocalRenderManager::RootChanged(USceneComponent* C,bool)
{
    if(C && C->GetOwner())DirtyActors.Add(C->GetOwner());
}
void ULocalRenderManager::RootMoved(USceneComponent* C,EUpdateTransformFlags,ETeleportType)
{
    if(!C)return;
    auto* A=C->GetOwner(); auto* E=Actors.Find(A);
    if(E && (BlockKey(C->GetComponentLocation())!=E->Key || !E->Members.IsEmpty()))DirtyActors.Add(A);
}
void ULocalRenderManager::Track(AActor* A)
{
    if(!IsValid(A) || A->GetWorld()!=GetWorld())return;
    if(Actors.Contains(A))return;
    FActorEntry& E=Actors.Add(A);E.Key=BlockKey(A->GetActorLocation());++ActorCounts.FindOrAdd(E.Key);
    if(auto* C=A->GetRootComponent())
    {
        E.Root=C;E.Handle=C->TransformUpdated.AddUObject(this,&ULocalRenderManager::RootMoved);
        C->IsRootComponentChanged.AddUniqueDynamic(this,&ULocalRenderManager::RootChanged);
    }
    else{DirtyActors.Add(A);Rootless.Add(A);}
    TrackMesh(A);
}
void ULocalRenderManager::Forget(AActor* A)
{
    auto* E=Actors.Find(A);if(!E)return;
    auto Members=E->Members;
    for(auto K:Members)
    {
        if(auto* O=K.Get())UnregisterPolicy(O);
        else{RemoveSpatial(K);Sleeping.Remove(K);Registered.Remove(K);Dequeue(K);}
    }
    if(auto* C=E->Root.Get()){C->TransformUpdated.Remove(E->Handle);C->IsRootComponentChanged.RemoveDynamic(this,&ULocalRenderManager::RootChanged);}
    if(--ActorCounts.FindChecked(E->Key)==0)ActorCounts.Remove(E->Key);
    DirtyActors.Remove(A);Rootless.Remove(A);Actors.Remove(A);
}
void ULocalRenderManager::RemoveSpatial(TWeakObjectPtr<UObject> O)
{
    FSpatialEntry P;if(!Spatial.RemoveAndCopyValue(O,P))return;
    if(auto* A=Actors.Find(P.Owner))A->Members.Remove(O);
    if(auto* B=Blocks.Find(P.Key))
    {
        B->Members.Remove(O);
        if(B->Members.IsEmpty())Blocks.Remove(P.Key);
        else{B->Reach.Init();for(auto K:B->Members)if(auto* E=Spatial.Find(K))B->Reach+=E->Reach;}
    }
    GridDirty=true;
}
void ULocalRenderManager::RegisterSpatialPolicy(UObject* O,AActor* A,const FBox& Bounds,double MaxMeters)
{
    if(!IsValid(O)||!IsValid(A)||A->GetWorld()!=GetWorld()||O->GetWorld()!=GetWorld())return;
    const bool Auto=Cast<UStaticMeshComponent>(O) && A->GetClass()==AStaticMeshActor::StaticClass() && O==A->GetRootComponent();
    if(!Auto && !O->GetClass()->ImplementsInterface(ULocalRenderPolicy::StaticClass()))return;
    RemoveSpatial(O);Registered.Add(O);Enqueue(O);Sleeping.Remove(O);
    if(!Bounds.IsValid || !A->GetRootComponent() || A->GetRootComponent()->Mobility!=EComponentMobility::Static)return;
    Track(A);
    auto& E=Actors.FindChecked(A);E.Members.AddUnique(O);
    FSpatialEntry P;P.Key=E.Key;P.Owner=A;P.Reach=Bounds.ExpandBy(FMath::Max(0.,MaxMeters)*100.);P.AutoMesh=Auto;
    if(Auto)P.OriginalLOD=CastChecked<UStaticMeshComponent>(O)->MinLOD;
    Spatial.Add(O,P);auto& B=Blocks.FindOrAdd(P.Key);B.Members.AddUnique(O);B.Reach+=P.Reach;GridDirty=true;
}
void ULocalRenderManager::TrackMesh(AActor* A)
{
    if(A->GetClass()!=AStaticMeshActor::StaticClass() || A->FindComponentByClass<ULocalSceneryPolicyComponent>())return;
    auto* C=CastChecked<AStaticMeshActor>(A)->GetStaticMeshComponent();
    if(!C || !C->IsRegistered() || C->Mobility!=EComponentMobility::Static || !C->GetStaticMesh() || C->HasValidNaniteData() ||
        C->GetStaticMesh()->GetNumLODs()<2 || C->ForcedLodModel || C->bOverrideMinLOD || Registered.Contains(C))return;
    RegisterSpatialPolicy(C,A,C->Bounds.GetBox(),300.00);
}
void ULocalRenderManager::RefreshPolicy(UObject* O)
{
    if(auto* A=Cast<AMeadowSceneBase>(O)){A->RegisterRenderRange();return;}
    if(auto* C=Cast<ULocalSceneryPolicyComponent>(O)){C->RegisterRenderRange();return;}
    if(auto* M=Cast<UStaticMeshComponent>(O))
    {
        if(auto* Owner=M->GetOwner()){UnregisterPolicy(M);TrackMesh(Owner);}return;
    }
    if(O && Registered.Contains(O)){RemoveSpatial(O);Sleeping.Remove(O);Enqueue(O);}
}
void ULocalRenderManager::UpdateGrid()
{
    // 优先消费跨格和根组件替换通知，不逐帧枚举全部 Actor。
    auto Dirty=MoveTemp(DirtyActors);DirtyActors.Reset();
    for(auto K:Dirty)if(auto* A=K.Get())if(auto* E=Actors.Find(K))
    {
        const auto Next=BlockKey(A->GetActorLocation());
        if(Next!=E->Key){if(--ActorCounts.FindChecked(E->Key)==0)ActorCounts.Remove(E->Key);E->Key=Next;++ActorCounts.FindOrAdd(Next);}
        auto* C=A->GetRootComponent();if(!C)Rootless.Add(A);else Rootless.Remove(A);
        if(E->Root.Get()!=C)
        {
            if(auto* Old=E->Root.Get()){Old->TransformUpdated.Remove(E->Handle);Old->IsRootComponentChanged.RemoveDynamic(this,&ULocalRenderManager::RootChanged);}
            E->Root=C;
            if(C){E->Handle=C->TransformUpdated.AddUObject(this,&ULocalRenderManager::RootMoved);C->IsRootComponentChanged.AddUniqueDynamic(this,&ULocalRenderManager::RootChanged);}
        }
        const auto Members=E->Members;
        for(auto M:Members)if(M.IsValid())RefreshPolicy(M.Get());
        TrackMesh(A);
    }
    TArray<FIntPoint,TInlineAllocator<4>> Keys;for(const FVector& P:Views)Keys.AddUnique(BlockKey(P));
    bool Changed=Keys.Num()!=CameraCells.Num();
    if(!Changed)for(auto K:Keys)if(!CameraCells.Contains(K)){Changed=true;break;}
    const uint32 Settings=RenderOptions();
    if(!GridDirty && !Changed && Settings==QualityKey)return;
    const bool Invalidate=Settings!=QualityKey;QualityKey=Settings;
    CameraCells.Reset();CameraCells.Append(Keys);GridDirty=false;
    if(CameraCells.IsEmpty())return;
    for(auto& Pair:Blocks)
    {
        auto& B=Pair.Value;bool Near=false;
        for(auto K:CameraCells)if(K==Pair.Key || Touches(B.Reach,K)){Near=true;break;}
        if(Near!=B.Near || Invalidate)
            for(auto Member:B.Members)if(Member.IsValid()){Sleeping.Remove(Member);Enqueue(Member);if(Near && !InWake.Contains(Member)){InWake.Add(Member);Wake.Add(Member);}}
        B.Near=Near;
    }
}
