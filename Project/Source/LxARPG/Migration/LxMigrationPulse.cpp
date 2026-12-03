#include "LxMigrationPulse.h"
#include "Components/SphereComponent.h"
#include "DrawDebugHelpers.h"

ALxMigrationPulse::ALxMigrationPulse()
{
    QuerySphere = CreateDefaultSubobject<USphereComponent>(TEXT("冲击判定"));
    QuerySphere->SetupAttachment(GetRootComponent());
    QuerySphere->SetSphereRadius(3.00f * 100.00f);
    QuerySphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    QuerySphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void ALxMigrationPulse::ActivateSkillUnit_Implementation()
{
    DrawDebugSphere(GetWorld(), GetActorLocation(), 3.00f * 100.00f, 24, FColor::Cyan, false, 0.50f);
    Super::ActivateSkillUnit_Implementation();
}
