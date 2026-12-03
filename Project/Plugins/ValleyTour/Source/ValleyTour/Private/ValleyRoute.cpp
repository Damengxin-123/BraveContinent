#include "ValleyRoute.h"
#include "Modules/ModuleManager.h"
#include "Components/InputComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "TimerManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, ValleyTour)

// 本地试玩提示，不参与存档。
static void RouteHint(const TCHAR* Text)
{
    if(GEngine) GEngine->AddOnScreenDebugMessage(502319,4.00f,FColor(255,231,160),Text);
}

AValleyRoute::AValleyRoute()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("游历原点")));
    Source=CreateDefaultSubobject<UWorldPartitionStreamingSourceComponent>(TEXT("预加载"));
    Source->DisableStreamingSource();
    Source->TargetState=EStreamingSourceTargetState::Activated;
}

void AValleyRoute::BeginPlay()
{
    Super::BeginPlay();
    if(Landings.Num()<5 || GetNetMode()!=NM_Standalone) return;
    GetWorldTimerManager().SetTimer(Watch,this,&AValleyRoute::UpdateZone,0.20f,true);
}

void AValleyRoute::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(Watch);
    Super::EndPlay(Reason);
}

void AValleyRoute::NextStop()
{
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->GetPawn() || !PC->GetPawn()->ActorHasTag(TEXT("动作试验玩家"))) return;
    const FVector P=PC->GetPawn()->GetActorLocation()/100.00;
    int32 Nearest=0;
    for(int32 i=1;i<3;++i)
        if(FVector::DistSquared(P,Landings[i])<FVector::DistSquared(P,Landings[Nearest])) Nearest=i;
    Travel((Nearest+1)%3);
}

void AValleyRoute::UseLift()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->GetPawn()) return;
    for(int32 i=3;i<5;++i)
        if(FVector::Distance(PC->GetPawn()->GetActorLocation()/100.00,Landings[i])<8.00)
            Travel(7-i);
}

void AValleyRoute::NextIsland()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->GetPawn() || !PC->GetPawn()->ActorHasTag(TEXT("动作试验玩家"))
       || IslandNames.IsEmpty() || Landings.Num()!=5+IslandNames.Num()) return;
    const FVector P=PC->GetPawn()->GetActorLocation()/100.00;
    double DMin=4000.00*4000.00;
    int32 Closest=INDEX_NONE;
    for (int32 i=5;i<Landings.Num();++i)
    {
        const double D=FVector::DistSquared(P,Landings[i]);
        if(D<DMin){DMin=D; Closest=i;}
    }
    const int32 Next=Closest==INDEX_NONE ? 5 : Closest+1;
    Travel(Next<Landings.Num()?Next:0);
}

void AValleyRoute::Travel(int32 Index)
{
    if(GetNetMode()!=NM_Standalone || Landings.Num()<5 || !Landings.IsValidIndex(Index)
        || Destination!=INDEX_NONE || GetWorld()->GetTimeSeconds()-ArrivalTime<0.60) return;
    Destination=Index;
    StartTime=GetWorld()->GetTimeSeconds();
    SetActorLocation(Landings[Index]*100.00);
    Source->EnableStreamingSource();
    RouteHint(TEXT("正在加载目的地…"));
}

void AValleyRoute::UpdateZone()
{
    UWorld* World=GetWorld();
    auto* PC=World->GetFirstPlayerController();
    APawn* Player=PC?PC->GetPawn():nullptr;
    if(!Player) return;
    if(!InputComponent)
    {
        EnableInput(PC);
        InputComponent->BindKey(EKeys::K,IE_Released,this,&AValleyRoute::UseLift);
        InputComponent->BindKey(EKeys::U,IE_Released,this,&AValleyRoute::NextStop);
        if(!IslandNames.IsEmpty()) InputComponent->BindKey(EKeys::O,IE_Released,this,&AValleyRoute::NextIsland);
        if(Player->ActorHasTag(TEXT("动作试验玩家"))) RouteHint(TEXT("U 游历大陆 · O 巡游近海群岛 · K 使用山腹升降台"));
    }
    const double Now=World->GetTimeSeconds();
    const FVector P=Player->GetActorLocation()/100.00;
    bool Wanted=Destination>0 && Destination<5;
    int32 Lift=INDEX_NONE;
    for(int32 side=1;side<=2;++side)
    {
        // 入口外保留高速进洞所需的预载距离，以高度区分山顶和山腹。
        const FVector Extent=bInside ? FVector(420.00,420.00,200.00) : FVector(300.00,300.00,150.00);
        FBox Box(ForceInit);
        Box+=Landings[side]; Box+=Landings[side+2];
        Wanted|=Box.ExpandBy(Extent).IsInsideOrOn(P);
        if(FVector::Distance(P,Landings[side+2])<8.00) Lift=side+2;
    }
    if(Lift!=INDEX_NONE && Lift!=LastLift) RouteHint(TEXT("按 K 乘坐升降台"));
    LastLift=Lift;
    if(Wanted!=bInside && Interior)
    {
        if(auto* Manager=UDataLayerManager::GetDataLayerManager(World))
        {
            Manager->SetDataLayerRuntimeState(Interior,Wanted?EDataLayerRuntimeState::Activated:EDataLayerRuntimeState::Unloaded);
            bInside=Wanted;
        }
    }
    if(Destination==INDEX_NONE)
    {
        if(Now-ArrivalTime>1.00) Source->DisableStreamingSource();
        return;
    }
    if(Now-StartTime>30.00)
    {
        RouteHint(TEXT("目的地尚未就绪，已保留原位置"));
        Destination=INDEX_NONE;
        Source->DisableStreamingSource();
        return;
    }
    if(Now-StartTime<0.40 || !Source->IsStreamingCompleted()) return;
    const FVector Foot=Landings[Destination]*100.00;
    FHitResult Hit;
    FCollisionQueryParams Params(NAME_None,false,Player);
    if(!World->LineTraceSingleByChannel(Hit,Foot+FVector(0,0,155),Foot-FVector(0,0,175),ECC_Visibility,Params)
       || Hit.ImpactNormal.Z<0.64) return;
    const double Angles[]={-90,0,-90,180,90};
    const FRotator Face(0,Destination<5 ? Angles[Destination] : IslandAngles.IsValidIndex(Destination-5) ? IslandAngles[Destination-5] : 0.00,0);
    if(auto* Movement=Player->GetMovementComponent()) Movement->StopMovementImmediately();
    if(!Player->TeleportTo(Hit.ImpactPoint+FVector(0,0,107),Face)) return;
    PC->SetControlRotation(Face);
    const TCHAR* Names[]={TEXT("白石城"),TEXT("天柱山 · 山脚入口"),TEXT("天柱山 · 雪谷入口"),TEXT("下层升降台"),TEXT("上层升降台")};
    const FString Name=Destination<5 ? Names[Destination] : IslandNames.IsValidIndex(Destination-5) ? IslandNames[Destination-5].ToString() : TEXT("近海岛屿");
    RouteHint(*Name);
    ArrivalTime=Now;
    Arrived(Destination);
    Destination=INDEX_NONE;
}
