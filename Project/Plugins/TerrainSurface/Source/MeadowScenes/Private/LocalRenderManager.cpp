#include "LocalRenderManager.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "MeadowSceneBase.h"
#include "LocalSceneryPolicyComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"
CSV_DEFINE_CATEGORY(LocalRender,true);
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

/** 一轮景观检查的目标周期，单位为秒。 */
static TAutoConsoleVariable<float> RenderInterval(TEXT("bc.Render.IntervalSeconds"),.50f,TEXT("本地景观检查期望周期（秒）"));
/** 分帧调度的单帧对象上限。 */
static TAutoConsoleVariable<int32> RenderLimit(TEXT("bc.Render.MaxPerFrame"),8,TEXT("每帧最多调度的景观对象数"));
/** 游戏线程每帧调度软预算，以毫秒计；单个回调执行完再让出。 */
static TAutoConsoleVariable<float> RenderBudget(TEXT("bc.Render.BudgetMs"),.30f,TEXT("本地渲染调度软预算（毫秒）"));
ULocalRenderManager* ULocalRenderManager::GetForWorld(const UObject* Context)
{
    UWorld* W=Context?Context->GetWorld():nullptr;
    return W?W->GetSubsystem<ULocalRenderManager>():nullptr;
}
bool ULocalRenderManager::DoesSupportWorldType(EWorldType::Type T) const{return T==EWorldType::Game || T==EWorldType::PIE;}
bool ULocalRenderManager::ShouldCreateSubsystem(UObject* Outer) const
{
    const auto* W=Cast<UWorld>(Outer);
    return W && W->GetNetMode()!=NM_DedicatedServer && Super::ShouldCreateSubsystem(Outer);
}
void ULocalRenderManager::Initialize(FSubsystemCollectionBase& C)
{
    Super::Initialize(C);
    Spawned=GetWorld()->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this,&ULocalRenderManager::Track));
    Destroyed=GetWorld()->AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateUObject(this,&ULocalRenderManager::Forget));
    LevelAdded=FWorldDelegates::LevelAddedToWorld.AddUObject(this,&ULocalRenderManager::OnLevelIn);
    LevelRemoved=FWorldDelegates::PreLevelRemovedFromWorld.AddUObject(this,&ULocalRenderManager::OnLevelOut);
    if(auto* S=C.InitializeDependency<UWorldPartitionSubsystem>())S->RegisterStreamingSourceProvider(this);
}
void ULocalRenderManager::Deinitialize()
{
    if(auto* S=GetWorld()->GetSubsystem<UWorldPartitionSubsystem>())S->UnregisterStreamingSourceProvider(this);
    FWorldDelegates::LevelAddedToWorld.Remove(LevelAdded);FWorldDelegates::PreLevelRemovedFromWorld.Remove(LevelRemoved);
    GetWorld()->RemoveOnActorSpawnedHandler(Spawned);GetWorld()->RemoveOnActorDestroyedHandler(Destroyed);
    TArray<TWeakObjectPtr<AActor>> Keys;Actors.GetKeys(Keys);for(auto K:Keys)if(auto* A=K.Get())Forget(A);
    Actors.Reset();ActorCounts.Reset();DirtyActors.Reset();Registered.Reset();Spatial.Reset();Blocks.Reset();Sleeping.Reset();
    Rootless.Reset();Wake.Reset();InWake.Reset();Slots.Reset();Policies.Reset();Observers.Reset();Views.Reset();Super::Deinitialize();
}
void ULocalRenderManager::RegisterPolicy(UObject* O)
{
    if(IsValid(O) && O->GetWorld()==GetWorld() && O->GetClass()->ImplementsInterface(ULocalRenderPolicy::StaticClass())){Registered.Add(O);Enqueue(O);Sleeping.Remove(O);}
}
void ULocalRenderManager::UnregisterPolicy(UObject* O)
{
    if(const auto* P=Spatial.Find(O);P && P->AutoMesh)
        if(auto* C=Cast<UStaticMeshComponent>(O);C && C->bOverrideMinLOD){C->bOverrideMinLOD=false;C->MinLOD=P->OriginalLOD;C->MarkRenderStateDirty();}
    RemoveSpatial(O);Sleeping.Remove(O);Registered.Remove(O);Dequeue(O);
}
void ULocalRenderManager::Enqueue(TWeakObjectPtr<UObject> O)
{
    if(!Slots.Contains(O))Slots.Add(O,Policies.Add(O));
}
void ULocalRenderManager::Dequeue(TWeakObjectPtr<UObject> O)
{
    int32 I;if(!Slots.RemoveAndCopyValue(O,I))return;
    Policies.RemoveAtSwap(I,1,EAllowShrinking::No);
    if(I<Policies.Num())Slots.FindChecked(Policies[I])=I;
    if(Cursor==I+1)Cursor=I;
}
void ULocalRenderManager::RegisterObserver(USceneComponent* C,bool bStreamCells)
{
    if(IsValid(C) && C->GetWorld()==GetWorld())Observers.Add(C,bStreamCells);
}
void ULocalRenderManager::UnregisterObserver(USceneComponent* C){Observers.Remove(C);}
bool ULocalRenderManager::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Out) const
{
    const int32 Before=Out.Num();
    for(const auto& P:Observers)if(auto* C=P.Key.Get(); P.Value && C && C->IsRegistered())
    {
        const FName Id(*FString::Printf(TEXT("LocalRenderView_%u"),C->GetUniqueID()));
        Out.Emplace(Id,C->GetComponentLocation(),C->GetComponentRotation(),EStreamingSourceTargetState::Activated,false,EStreamingSourcePriority::Default,false);
    }
    return Out.Num()!=Before;
}
TStatId ULocalRenderManager::GetStatId() const {RETURN_QUICK_DECLARE_CYCLE_STAT(ULocalRenderManager,STATGROUP_Tickables);}
void ULocalRenderManager::Tick(float DeltaSeconds)
{
    CSV_SCOPED_TIMING_STAT(LocalRender,Manager);
    LastCount=0;
    CollectViews();
    RepairDelay-=DeltaSeconds;
    if(RepairDelay<=0.f)
    {
        RepairDelay=.50f;
        for(auto I=Rootless.CreateIterator();I;++I)
            if(auto* A=I->Get()){if(A->GetRootComponent()){DirtyActors.Add(*I);I.RemoveCurrent();}}
            else I.RemoveCurrent();
    }
    UpdateGrid();
    if(Views.IsEmpty() || Policies.IsEmpty()){Credit=0.;return;}
    const int32 Max=FMath::Clamp(RenderLimit.GetValueOnGameThread(),1,256);
    Credit=FMath::Min(double(Max),Credit+Policies.Num()*FMath::Max(0.f,DeltaSeconds)/FMath::Max(.01f,RenderInterval.GetValueOnGameThread()));
    const int32 N=FMath::Min(Policies.Num(),FMath::Max(int32(Credit),FMath::Min(Max,Wake.Num())));
    const double End=FPlatformTime::Seconds()+.001*FMath::Max(.01f,RenderBudget.GetValueOnGameThread());
    for(int32 J=0;J<N && !Policies.IsEmpty();++J)
    {
        if(Cursor>=Policies.Num())Cursor=0;
        TWeakObjectPtr<UObject> K;
        bool Priority=false;
        if(!Wake.IsEmpty())
        {
            K=Wake.Pop(EAllowShrinking::No);InWake.Remove(K);
            Priority=Slots.Contains(K);
        }
        if(!Priority)K=Policies[Cursor++];
        if(ApplyPolicy(K))++LastCount;
        Credit=FMath::Max(0.,Credit-1.);
        if(FPlatformTime::Seconds()>=End)break;
    }
    CSV_CUSTOM_STAT(LocalRender,Dispatched,LastCount,ECsvCustomStatOp::Set);
}

void ULocalRenderManager::CollectViews()
{
    Views.Reset();
    auto* W=GetWorld();if(!W || W->GetNetMode()==NM_DedicatedServer)return;
    for(auto I=W->GetPlayerControllerIterator();I;++I)if(auto* PC=I->Get();PC && PC->IsLocalController())
    {
        FVector P;FRotator R;PC->GetPlayerViewPoint(P,R);Views.AddUnique(P);
    }
    for(auto I=Observers.CreateIterator();I;++I)
    {
        auto* C=I.Key().Get();if(!C){I.RemoveCurrent();continue;}
        if(C->IsRegistered())Views.AddUnique(C->GetComponentLocation());
    }
}

bool ULocalRenderManager::ApplyPolicy(TWeakObjectPtr<UObject> K)
{
    UObject* O=K.Get();
    if(!O){RemoveSpatial(K);Sleeping.Remove(K);Registered.Remove(K);Dequeue(K);return false;}
    const auto* P=Spatial.Find(O);
    const auto* Block=P?Blocks.Find(P->Key):nullptr;
    const bool Far=Block && !Block->Near;
    const bool Auto=P && P->AutoMesh;
    if(Far || Auto){Dequeue(O);if(Far)Sleeping.Add(O);}
    if(Auto)
    {
        auto* C=CastChecked<UStaticMeshComponent>(O);
        const int32 LOD=Far && C->GetStaticMesh()?FMath::Max(0,C->GetStaticMesh()->GetNumLODs()-1):P->OriginalLOD;
        if(C->bOverrideMinLOD!=Far || C->MinLOD!=LOD){C->bOverrideMinLOD=Far;C->MinLOD=LOD;C->MarkRenderStateDirty();}
    }
    else ILocalRenderPolicy::Execute_ApplyLocalViews(O,Views);
    return true;
}

bool ULocalRenderManager::PrepareFirstWorldDraw()
{
    if(FirstGridReady)return true;
    UWorld* W=GetWorld();
    if(!W || !InitialScanDone || !W->HasBegunPlay() || W->bIsTearingDown)return false;
    CollectViews();
    if(Views.IsEmpty())return false;
    // 只等本地玩家与显式登记镜头的加载范围，不请求整张世界地图。
    if(auto* S=W->GetSubsystem<UWorldPartitionSubsystem>();S && S->IsStreamingEnabled())
    {
        for(auto I=W->GetPlayerControllerIterator();I;++I)
            if(auto* PC=I->Get();PC && PC->IsLocalController() && !S->IsStreamingCompleted(PC))return false;
        if(!Observers.IsEmpty() && !S->IsStreamingCompleted(this))return false;
    }
    const double Start=FPlatformTime::Seconds();
    int32 Checked=0;
    for(ULevel* L:W->GetLevels())if(L)
        for(AActor* A:L->Actors)if(IsValid(A) && A->GetWorld()==W)
        {
            ++Checked;
            if(!Actors.Contains(A))Track(A);
            else TrackMesh(A); // 补上加载早期尚未注册网格组件的静态物体。
        }
    UpdateGrid();
    // 已在常规队列中完成远景的对象也参与首批核验。使用快照以允许蓝图回调注销对象。
    const TSet<TWeakObjectPtr<UObject>> Batch=Registered;
    int32 Applied=0;
    for(auto K:Batch)
        if(Registered.Contains(K) && ApplyPolicy(K))++Applied;
    // 若蓝图在本轮增设了新策略，给它下一次绘制前的准备机会。
    for(auto K:Registered)if(K.IsValid() && !Batch.Contains(K))return false;
    Wake.Reset();InWake.Reset();Credit=0.;FirstGridReady=true;
    UE_LOG(LogTemp,Display,TEXT("RenderGrid.Prepared map=%s frame=%llu checked=%d indexed=%d blocks=%d applied=%d retained=%d views=%d ms=%.3f"),
        *W->GetOutermost()->GetName(),uint64(GFrameCounter),Checked,Actors.Num(),ActorCounts.Num(),Applied,Sleeping.Num(),Views.Num(),1000.*(FPlatformTime::Seconds()-Start));
    return true;
}
