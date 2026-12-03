#include "LxBowArrow.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectTransferComponent.h"

ALxBowArrow::ALxBowArrow()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetReplicateMovement(true);
    auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("箭身"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Arrow(TEXT("/Game/项目内容/功能资产/技能资产/战技表现/羽箭/羽箭/StaticMeshes/羽箭"));
    Mesh->SetStaticMesh(Arrow.Object);
}

void ALxBowArrow::Configure(float Draw, bool bMagic)
{
    RemainingMeters = FMath::Lerp(6.00f, 30.00f, Draw);
    Speed = FMath::Lerp(12.00f, 36.00f, Draw);
    Damage = FMath::Lerp(6.00f, 24.00f, Draw) * (bMagic ? 1.25f : 1.00f);
}

void ALxBowArrow::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;
    const float Travel = FMath::Min(RemainingMeters, Speed * DeltaSeconds);
    const FVector Start = GetActorLocation();
    const FVector Direction = GetActorForwardVector();
    const FVector End = Start + Direction * (Travel * 100.00f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LxBowArrow), false, GetInstigator());
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Objects, FCollisionShape::MakeSphere(2.00f), Query))
    {
        auto* Source = Cast<ALxBaseCharacter>(GetInstigator());
        auto* Target = Cast<ALxBaseCharacter>(Hit.GetActor());
        if (Source && Target)
        {
            FLxEffectPackage Base, Out;
            Base.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
            Base.SourceContext.SourceActor = Source;
            Base.SourceContext.SourceObject = Source;
            Base.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
            Base.DamageEffects.AddDefaulted_GetRef().DamageValue = Damage;
            if (Source->GetCharacterEffectProcessComponent()->BuildOutgoingEffectPackage(Base, Target, Out))
            {
                Out.Impact.Direction = Direction;
                Out.Impact.Point = Hit.ImpactPoint;
                Out.Impact.bHasPoint = true;
                Source->GetCharacterEffectTransferComponent()->SendEffectPackageToTarget(Out, Target);
            }
        }
        else if (Hit.GetActor()) UGameplayStatics::ApplyDamage(Hit.GetActor(), Damage, GetInstigatorController(), this, nullptr);
        Destroy();
        return;
    }
    SetActorLocation(End);
    RemainingMeters -= Travel;
    if (RemainingMeters <= 0.00f) Destroy();
}
