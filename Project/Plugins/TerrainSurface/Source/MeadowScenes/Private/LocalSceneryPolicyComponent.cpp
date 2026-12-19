#include "LocalSceneryPolicyComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

void ULocalSceneryPolicyComponent::BeginPlay()
{
    Super::BeginPlay();
    RegisterRenderRange();
}
void ULocalSceneryPolicyComponent::RegisterRenderRange()
{
    if(!GetOwner())return;
    FVector Center,Extent;GetOwner()->GetActorBounds(false,Center,Extent);
    if(Extent.IsNearlyZero())Center=GetOwner()->GetActorLocation();
    if(auto* M=ULocalRenderManager::GetForWorld(this))M->RegisterSpatialPolicy(this,GetOwner(),FBox(Center-Extent,Center+Extent),FMath::Max3(NearMeters,MiddleMeters,FarMeters));
}
void ULocalSceneryPolicyComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if(auto* M=ULocalRenderManager::GetForWorld(this))M->UnregisterPolicy(this);
    Super::EndPlay(Reason);
}
void ULocalSceneryPolicyComponent::ApplyLocalViews_Implementation(const TArray<FVector>& WorldViews)
{
    if(!GetOwner() || WorldViews.IsEmpty())return;
    FVector Center,Extent;GetOwner()->GetActorBounds(false,Center,Extent);
    if(Extent.IsNearlyZero())Center=GetOwner()->GetActorLocation();
    const FBox B(Center-Extent,Center+Extent);
    double Best=MAX_dbl;
    for(const FVector& P:WorldViews)Best=FMath::Min(Best,B.ComputeSquaredDistanceToPoint(P));
    const float N=FMath::Max(0.f,NearMeters),M=FMath::Max(N,MiddleMeters),F=FMath::Max(M,FarMeters);
    auto Beyond=[&](float Limit,uint8 Boundary)
    {
        const float Margin=Initialized && uint8(Detail)>Boundary?FMath::Clamp(ReturnMarginMeters,0.f,Limit*.25f):0.f;
        return Best>FMath::Square(double(Limit-Margin)*100.);
    };
    const auto Next=Beyond(F,2)?ELocalSceneryDetail::Dormant:Beyond(M,1)?ELocalSceneryDetail::Far:Beyond(N,0)?ELocalSceneryDetail::Middle:ELocalSceneryDetail::Near;
    if(!Initialized || Next!=Detail){Initialized=true;Detail=Next;OnDetailChanged.Broadcast(Next);}
}
