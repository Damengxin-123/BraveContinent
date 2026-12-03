#include "LxFloatingBodyActor.h"
#include "LxBuoyancyComponent.h"
#include "Components/StaticMeshComponent.h"

ALxFloatingBodyActor::ALxFloatingBodyActor()
{
    PrimaryActorTick.bCanEverTick = false;
    PhysicsHull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PhysicsHull"));
    SetRootComponent(PhysicsHull);
    PhysicsHull->SetMobility(EComponentMobility::Movable);
    PhysicsHull->SetCollisionProfileName(TEXT("PhysicsActor"));
    PhysicsHull->SetLinearDamping(0.05f);
    PhysicsHull->SetAngularDamping(0.10f);
    Buoyancy = CreateDefaultSubobject<ULxBuoyancyComponent>(TEXT("Buoyancy"));
}

void ALxFloatingBodyActor::BeginPlay()
{
    Super::BeginPlay();
    const float Mass = FMath::IsFinite(MassKilograms) ? FMath::Max(0.01f,MassKilograms) : 100.00f;
    PhysicsHull->SetMassOverrideInKg(NAME_None,Mass,true);
    PhysicsHull->SetCenterOfMass(CenterOfMassOffsetMeters.ContainsNaN() ? FVector::ZeroVector : CenterOfMassOffsetMeters*100.0);
    PhysicsHull->SetSimulatePhysics(true);
    Buoyancy->SetPhysicsBody(PhysicsHull);
}
