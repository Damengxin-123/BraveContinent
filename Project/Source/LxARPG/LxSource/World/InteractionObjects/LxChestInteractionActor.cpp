#include "LxChestInteractionActor.h"
#include "LxInteractiveUnitComponent.h"
#include "LxBreakableComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "Engine/World.h"

ALxChestInteractionActor::ALxChestInteractionActor()
{
    bReplicates = true;
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("箱体"));
    SetRootComponent(Body);
    Body->SetCollisionProfileName(TEXT("BlockAll"));
    Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("盖子"));
    Lid->SetupAttachment(Body);
    Lid->SetMobility(EComponentMobility::Movable);
    Lid->SetCollisionProfileName(TEXT("BlockAll"));
    InteractionFunctions = CreateDefaultSubobject<ULxInteractiveUnitComponent>(TEXT("交互功能组件"));
    InteractionRange = CreateDefaultSubobject<UBoxComponent>(TEXT("交互范围"));
    InteractionRange->SetupAttachment(Body);
    InteractionRange->bEditableWhenInherited = true;
    InteractionRange->SetBoxExtent(FVector(1.25, 1.25, 1.00) * 100.00);
    InteractionRange->SetRelativeLocation(FVector(0.00, 0.00, 0.50) * 100.00);
    InteractionRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractionRange->SetCollisionResponseToAllChannels(ECR_Ignore);
    InteractionRange->SetCollisionObjectType(ECC_WorldDynamic);
    InteractionRange->SetGenerateOverlapEvents(false);
    InteractionRange->SetCanEverAffectNavigation(false);
    InteractionRange->ShapeColor = FColor::Red;
    InteractionRange->ComponentTags.Add(TEXT("交互范围"));
    Breakable = CreateDefaultSubobject<ULxBreakableComponent>(TEXT("可破坏组件"));
}

void ALxChestInteractionActor::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
    Body->SetCollisionObjectType(ECC_WorldDynamic);
    Lid->SetCollisionObjectType(ECC_WorldDynamic);
    Breakable->OnBroken.AddUniqueDynamic(this, &ThisClass::HandleBroken);
    Breakable->OnRestored.AddUObject(this, &ThisClass::RestoreLid);
}

void ALxChestInteractionActor::RestoreChestAppearance(bool bOpened, bool bBroken)
{
    if (!HasAuthority()) return;
    SetCanBeDamaged(!bOpened);
    const bool bWasBroken = Breakable->IsBroken();
    if (bWasBroken != bBroken) Breakable->RestoreBrokenState(bBroken);
    if (bWasBroken || bBroken)
    {
        Lid->SetHiddenInGame(bBroken);
        Lid->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : Body->GetCollisionEnabled());
    }
}

void ALxChestInteractionActor::RestoreLid()
{
    Lid->SetHiddenInGame(false);
    Lid->SetCollisionEnabled(Body->GetCollisionEnabled());
}

void ALxChestInteractionActor::HandleBroken()
{
    Lid->SetHiddenInGame(true);
    Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (HasAuthority())
    {
        for (ULxInteractionActionComponentBase* Feature : InteractionFunctions->GetInteractionFeatures())
        {
            ULxTreasureChestInteractionComponent* Chest = Cast<ULxTreasureChestInteractionComponent>(Feature);
            if (!Chest) continue;
            Chest->BreakChest();
            break;
        }
    }
    OnChestBroken();
}

void ALxChestInteractionActor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    InteractionFunctions->RefreshAppearance();
    InteractionFunctions->RefreshInteractionRangeBindings();
}
