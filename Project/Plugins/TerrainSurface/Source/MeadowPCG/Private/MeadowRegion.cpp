#include "MeadowRegion.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LandscapeProxy.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl,MeadowPCG)
AMeadowRegion::AMeadowRegion()
{
    PrimaryActorTick.bCanEverTick=false;
    RegionBounds=CreateDefaultSubobject<UBoxComponent>(TEXT("区域边界"));SetRootComponent(RegionBounds);
    RegionBounds->SetMobility(EComponentMobility::Static);RegionBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RegionBounds->SetCanEverAffectNavigation(false);RegionBounds->SetHiddenInGame(true);
    Generator=CreateDefaultSubobject<UPCGComponent>(TEXT("景观生成"));
    Generator->GenerationTrigger=EPCGComponentGenerationTrigger::GenerateOnDemand;
    Generator->bGenerateOnDropWhenTriggerOnDemand=false;
#if WITH_EDITORONLY_DATA
    Generator->bRegenerateInEditor=false;
#endif
}
void AMeadowRegion::OnConstruction(const FTransform& T)
{
    Super::OnConstruction(T);
    RegionBounds->SetBoxExtent(FVector(LengthMeters*50.,WidthMeters*50.,1600.));
}
void AMeadowRegion::RebuildScene()
{
#if WITH_EDITOR
    if(!GetWorld()||GetWorld()->WorldType!=EWorldType::Editor||Generator->IsGenerating())return;
    Modify();
    if(!Generator->GetGraph())Generator->SetGraphLocal(LoadObject<UPCGGraph>(nullptr,TEXT("/Game/项目内容/勇者大陆/PCG景观/草坡景观图.草坡景观图")));
    if(Generator->GetGraph()){Generator->Seed=LayoutSeed;Generator->GenerateLocal(true);}
#endif
}
void AMeadowRegion::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if(!Generator||IsTemplate())return;
    Generator->OnPCGGraphGeneratedExternal.AddUniqueDynamic(this,&AMeadowRegion::UpdateFootprints);
    Generator->OnPCGGraphCleanedExternal.AddUniqueDynamic(this,&AMeadowRegion::UpdateFootprints);
    UpdateFootprints(Generator);
}
void AMeadowRegion::ClearFootprints()
{
    for(auto& K:Exclusions) ALandscapeProxy::RemoveExclusionBox(K.Get());
    Exclusions.Empty();
}
void AMeadowRegion::PostUnregisterAllComponents()
{
    ClearFootprints();Super::PostUnregisterAllComponents();
}
void AMeadowRegion::UpdateFootprints(UPCGComponent*)
{
    ClearFootprints();if(IsRunningCommandlet()||!GetWorld()||GetWorld()->GetNetMode()==NM_DedicatedServer)return;
    TInlineComponentArray<UInstancedStaticMeshComponent*> Cs(this);
    for(auto* C:Cs)
    {
        UStaticMesh* M=C->GetStaticMesh();if(!M||!M->GetPathName().Contains(TEXT("/PCG景观/地表网格/")))continue;
        for(int32 I=0;I<C->GetInstanceCount();++I)
        {
            FTransform T;if(!C->GetInstanceTransform(I,T,true))continue;
            auto B=M->GetBoundingBox().TransformBy(T.ToMatrixWithScale());FVector E=B.GetExtent()*.58;
            E.Z=120.;auto* K=NewObject<UMeadowGroundCoverToken>(GetTransientPackage(),NAME_None,RF_Transient);
            Exclusions.Emplace(K);ALandscapeProxy::AddExclusionBox(K,FBox(B.GetCenter()-E,B.GetCenter()+E));
        }
    }
}
