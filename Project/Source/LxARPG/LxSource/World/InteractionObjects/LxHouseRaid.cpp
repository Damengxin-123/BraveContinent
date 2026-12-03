#include "LxHouseRaid.h"
#include "LxPlayerBuilding.h"
#include "LxHouseControl.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/TriggerBox.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LineBatchComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "LxSource/World/AISpawn/LxSceneSpawner.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectTransferComponent.h"

namespace LxRaid
{
    /** 倒地的怪物交由角色死亡流程清理。 */
    bool Alive(const ALxAICharacter* Mob)
    {
        return IsValid(Mob) && !Mob->IsActorBeingDestroyed() && Mob->GetCharacterAttributeComponent()
            && Mob->GetCharacterAttributeComponent()->IsCharacterAlive() && Mob->GetCurrentHealthRatio()>0;
    }
    /** 安全区保守判定，跨界住宅同样受到保护。 */
    bool Touches(const ATriggerBox* Volume, const FBox& Bounds)
    {
        const auto* Box=IsValid(Volume)?Cast<UBoxComponent>(Volume->GetCollisionComponent()):nullptr;
        if(!Box) return false;
        const FVector Extent=Box->GetUnscaledBoxExtent();
        return Bounds.Intersect(Box->Bounds.GetBox()) &&
            Bounds.TransformBy(Box->GetComponentTransform().ToInverseMatrixWithScale()).Intersect(FBox(-Extent,Extent));
    }
    /** 住宅中心的世界位置。 */
    FVector CenterOf(const ALxPlayerBuilding& H)
    {
        return H.GetActorTransform().TransformPosition(FVector(H.Side*50,H.Side*50,0));
    }
}

ULxHouseRaid::ULxHouseRaid()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    SetIsReplicatedByDefault(true);
    Monster=TSoftClassPtr<ALxAICharacter>(FSoftObjectPath(TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/哥布林/哥布林角色.哥布林角色_C")));
}

bool ULxHouseRaid::IsWildSite(UWorld* World,FVector Center,float Side)
{
    if(!World) return false;
    const FBox Area=FBox::BuildAABB(Center,FVector(Side*50,Side*50,100));
    for(TActorIterator<ALxSceneSpawner> It(World);It;++It)
        for(const auto& Zone:It->GetCityVolumes()) if(LxRaid::Touches(Zone.Get(),Area)) return false;
    for(TActorIterator<ATriggerBox> It(World);It;++It)
        if(It->ActorHasTag(TEXT("住宅安全区")) && LxRaid::Touches(*It,Area)) return false;
    return true;
}

void ULxHouseRaid::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ULxHouseRaid,bWild);
    DOREPLIFETIME(ULxHouseRaid,bRaiding);
}

void ULxHouseRaid::BeginPlay()
{
    Super::BeginPlay();
    const auto* H=Cast<ALxPlayerBuilding>(GetOwner());
    if(H&&H->HasAuthority())
    {
        bWild=IsWildSite(GetWorld(),LxRaid::CenterOf(*H),H->Side);
        GetWorld()->GetTimerManager().SetTimer(Timer,this,&ULxHouseRaid::Poll,.50f,true);
    }
}

void ULxHouseRaid::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorld()->GetTimerManager().ClearTimer(Timer);
    if(GetOwner()->HasAuthority()) StopWave();
    Super::EndPlay(Reason);
}

void ULxHouseRaid::Poll()
{
    auto* H=CastChecked<ALxPlayerBuilding>(GetOwner());
    const FVector Center=LxRaid::CenterOf(*H);
    ALxPlayerCharacter* Player=nullptr;
    if(H->Resident.IsValid()&&GetWorld()->GetSubsystem<ULxHouseWorld>()->Ready)
    {
        for(auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        {
            auto* PC=Cast<ALxPlayerController>(It->Get());
            if(!IsValid(PC)||PC->GetSessionCharacterIndex()!=H->Resident) continue;
            auto* P=Cast<ALxPlayerCharacter>(PC->GetPawn());
            if(P&&P->GetCharacterAttributeComponent()&&P->GetCharacterAttributeComponent()->IsCharacterAlive()&&
               FVector::Dist(P->GetActorLocation(),Center)<=Presence*100) Player=P;
            break;
        }
    }
    if(Player) bWild=IsWildSite(GetWorld(),Center,H->Side);
    if(!Player||!Enabled||!bWild||H->Pieces.IsEmpty())
    {
        if(bRaiding) StopWave();
        return;
    }

    double Now=GetWorld()->GetTimeSeconds();
    if(!bRaiding)
    {
        Elapsed+=.50;
        if(Elapsed<FMath::Max(Interval,1.f)) return;
        BeginWave(*H,Center);
        if(!bRaiding)
        {
            // 地形暂不可达时延迟重试，不持续扫描刷怪点。
            Elapsed=Interval-30.00;
            return;
        }
        Elapsed=0.00;
        Deadline=Now+Duration;
        if(auto* Control=Player->GetController()->FindComponentByClass<ULxHouseControl>())
            Control->ClientHouseNotice(TEXT("哥布林正在袭击你的住宅！"));
    }
    Attackers.RemoveAll([](const FLxHouseAttacker& Unit){ return !LxRaid::Alive(Unit.Mob.Get()); });
    if(Attackers.IsEmpty()||Now>=Deadline) { StopWave(); return; }
    if(Now>=NextShot)
    {
        NextShot=Now+2.00;
        Defend(*H,*Player);
    }
    for(auto& Unit:Attackers)
        if(LxRaid::Alive(Unit.Mob.Get())) Approach(*H,Unit,Now);
}

void ULxHouseRaid::BeginWave(ALxPlayerBuilding& House,FVector Center)
{
    UClass* Type=Monster.LoadSynchronous();
    if(!Type) return;
    const auto* Default=Type->GetDefaultObject<ALxAICharacter>();
    float HalfHeight=Default->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const int Start=FMath::RandRange(0,7);
    for(int i=0;i<8&&Attackers.Num()<2;++i)
    {
        FVector Dir=FRotator(0,(Start+i*3)*45,0).Vector();
        FVector P=Center+Dir*(House.Side*50+450)/FMath::Max(FMath::Abs(Dir.X),FMath::Abs(Dir.Y));
        FHitResult Hit;
        if(!IsWildSite(GetWorld(),P,2.f)||
            !GetWorld()->LineTraceSingleByChannel(Hit,P+FVector(0,0,150),P-FVector(0,0,150),ECC_Pawn)||
            !Hit.GetComponent()||Hit.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic||Hit.ImpactNormal.Z<.75) continue;
        P.Z=Hit.ImpactPoint.Z+HalfHeight+5;
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
        auto* Mob=GetWorld()->SpawnActor<ALxAICharacter>(Type,P,(-Dir).Rotation(),Params);
        if(!Mob) continue;
        if(!LxRaid::Alive(Mob)||Mob->IsInvulnerable()||!Mob->UsesMonsterDeath())
        {
            UE_LOG(LogTemp,Warning,TEXT("住宅袭击需要可正常死亡的怪物，请检查 %s"),*Type->GetName());
            Mob->Destroy();
            break;
        }
        Mob->Tags.AddUnique(TEXT("住宅袭击"));
        Attackers.AddDefaulted_GetRef().Mob=Mob;
    }
    bRaiding=!Attackers.IsEmpty();
    SetComponentTickEnabled(bRaiding);
    House.ForceNetUpdate();
}

void ULxHouseRaid::StopWave()
{
    SetComponentTickEnabled(false);
    for(auto& Unit:Attackers) if(LxRaid::Alive(Unit.Mob.Get())) Unit.Mob->Destroy();
    Attackers.Reset();
    bRaiding=false;
    GetOwner()->ForceNetUpdate();
}

void ULxHouseRaid::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Tick,Fn);
    for(auto& Unit:Attackers)
        if(Unit.Mob.IsValid()&&!Unit.Direction.IsNearlyZero())
            Unit.Mob->AddMovementInput(Unit.Direction,.40f);
}

void ULxHouseRaid::Approach(ALxPlayerBuilding& House,FLxHouseAttacker& Unit,double Now)
{
    auto* Mob=Unit.Mob.Get();
    if(auto* AI=Cast<ALxAIController>(Mob->GetController())) AI->SetSceneBehaviorPaused(true);
    Unit.Direction=FVector::ZeroVector;
    const FVector Here=Mob->GetActorLocation();
    const double Feet=Here.Z-Mob->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FName Farm(TEXT("农田")),Tower(TEXT("民用防御塔"));
    int Target=INDEX_NONE;
    double Best=TNumericLimits<double>::Max();
    FVector Point=Here;
    for(int i=0;i<House.Pieces.Num();++i)
    {
        const auto& Piece=House.Pieces[i];
        auto* A=House.ActorAt(i);
        if(!IsValid(A)) continue;
        auto* Mesh=House.FindPart(Piece.Kind);
        if(!Mesh) continue;
        auto Bounds=Mesh->GetBoundingBox().TransformBy(A->GetActorTransform());
        if(Bounds.Min.Z>Here.Z+50 || Bounds.Max.Z<Feet-50) continue;
        const bool Crop=Piece.Kind==Farm && Piece.Garden.Crop!=0;
        if(Crop && Here.X>=Bounds.Min.X && Here.X<=Bounds.Max.X &&
            Here.Y>=Bounds.Min.Y && Here.Y<=Bounds.Max.Y && FMath::Abs(Feet-Bounds.Max.Z)<40)
        {
            // 踩到田上才会失去当季作物。索引可能因破坏而改变，立即结束本轮。
            if(House.DamagePart(i,12,true)) Pulse(Here,Bounds.GetCenter(),false);
            Unit.NextStrike=Now+4.00;
            return;
        }
        FVector Aim=Crop?Bounds.GetCenter():Bounds.GetClosestPointTo(Here);
        // 优先攻击塔或种有作物的田，最后才拆地基。
        double Score=FVector::Dist(Here,Aim)+(Crop||Piece.Kind==Tower?0.00:
            Piece.Kind.ToString().StartsWith(TEXT("地基"))?6000.00:3000.00);
        if(Score<Best){Best=Score;Target=i;Point=Aim;}
    }
    if(Target==INDEX_NONE) return;
    FVector Delta=Point-Here;
    const bool Crop=House.Pieces[Target].Kind==Farm&&House.Pieces[Target].Garden.Crop!=0;
    // 沿接近方向检查挡路的门、围墙和栅栏，优先打破近处障碍。
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(Mob);
    for(auto& Other:Attackers) if(Other.Mob.IsValid()) Q.AddIgnoredActor(Other.Mob.Get());
    FHitResult Block;
    FVector Waist(Here.X,Here.Y,Feet+65);
    FVector End=Waist+Delta.GetSafeNormal2D()*FMath::Min(120.00,Delta.Size2D());
    if(GetWorld()->SweepSingleByChannel(Block,Waist,End,FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeSphere(22.f),Q))
    {
        if(Crop&&House.IndexOf(Block.GetActor())==Target)
        {
            // 低矮田埂可以跨过，走到田面再结算踩踏。
            Unit.Direction=Delta.GetSafeNormal2D();
            return;
        }
        Target=House.IndexOf(Block.GetActor());
        if(!House.Pieces.IsValidIndex(Target))
        {
            // 对场景障碍和其他住宅只沿边绕行。
            FVector Tangent=FVector::CrossProduct(Block.ImpactNormal,FVector::UpVector).GetSafeNormal2D();
            Unit.Direction=FVector::DotProduct(Tangent,Delta)<0?-Tangent:Tangent;
            return;
        }
        Point=Block.ImpactPoint;
    }
    else if(Crop||Delta.Size2D()>110)
    {
        Unit.Direction=Delta.GetSafeNormal2D();
        return;
    }
    if(Now<Unit.NextStrike || FVector::Dist(Here,Point)>195) return;
    FHitResult Hit;
    if(GetWorld()->LineTraceSingleByChannel(Hit,Here,Point,ECC_Pawn,Q)&&House.IndexOf(Hit.GetActor())!=Target) return;
    Unit.NextStrike=Now+4.00;
    if(House.DamagePart(Target,12)) Pulse(Here,Point,false);
}

void ULxHouseRaid::Defend(ALxPlayerBuilding& House,ALxPlayerCharacter& Player)
{
    auto* Process=Player.GetCharacterEffectProcessComponent();
    auto* Transfer=Player.GetCharacterEffectTransferComponent();
    if(!Process||!Transfer) return;
    for(int i=0;i<House.Pieces.Num();++i)
    {
        if(House.Pieces[i].Kind!=TEXT("民用防御塔")) continue;
        const AActor* Tower=House.ActorAt(i);
        if(!IsValid(Tower)) continue;
        const FVector Start=Tower->GetActorTransform().TransformPosition(FVector(50,50,227));
        ALxAICharacter* Target=nullptr;
        double Best=Range*100;
        for(auto& Unit:Attackers)
        {
            auto* Mob=Unit.Mob.Get();
            if(!LxRaid::Alive(Mob)) continue;
            double Distance=FVector::Dist(Start,Mob->GetActorLocation());
            if(Distance>Best) continue;
            FCollisionQueryParams Q;
            Q.AddIgnoredActor(Tower);
            Q.AddIgnoredActor(Mob);
            if(GetWorld()->LineTraceTestByChannel(Start,Mob->GetActorLocation(),ECC_Visibility,Q)) continue;
            Best=Distance; Target=Mob;
        }
        if(!Target) continue;
        FLxEffectPackage Base,Out;
        Base.SourceContext.SourceType=ELxEffectPackageSource::CharacterDefault;
        Base.SourceContext.SourceActor=&Player;
        Base.SourceContext.SourceObject=&House;
        Base.ApplyPolicy=ELxEffectPackageApplyPolicy::Instant;
        FLxResourceAttributeData Health;
        const auto* Attributes=Target->GetCharacterAttributeComponent()->GetRuntimeAttributeSet();
        if(!Attributes||!Attributes->GetResourceAttribute(LxTag_Attribute_Resource_Health,Health)) continue;
        Base.DamageEffects.AddDefaulted_GetRef().DamageValue=FMath::Max(1.f,float(Health.ValueLimit)*ShotFraction);
        if(!Process->BuildOutgoingEffectPackage(Base,Target,Out)) continue;
        const FVector End=Target->GetActorLocation();
        Out.Impact.Direction=(End-Start).GetSafeNormal();
        Out.Impact.Point=End;
        Out.Impact.bHasPoint=true;
        Transfer->SendEffectPackageToTarget(Out,Target);
        Pulse(Start,End,true);
    }
}

void ULxHouseRaid::Pulse_Implementation(FVector Start,FVector End,bool Tower)
{
    if(GetNetMode()==NM_DedicatedServer) return;
    auto* Lines=GetWorld()->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
    if(!Lines) return;
    const FLinearColor Color=Tower?FLinearColor(.10f,1.70f,2.40f):FLinearColor(2.f,.45f,.03f);
    Lines->DrawLine(Start,End,Color,0,5.f,.18f);
    for(int i=0;i<8;++i) Lines->DrawLine(End,End+FMath::VRand()*28,Color,0,2.f,.24f);
}
