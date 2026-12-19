#include "LxPlayerInteractionProbeComponent.h"
#include "LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxDriverSeatComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"

USphereComponent* ULxPlayerInteractionProbeComponent::CreatePassiveRange(USceneComponent* Parent, float RadiusMeters)
{
    if (!IsValid(Parent) || !IsValid(Parent->GetOwner())) return nullptr;
    AActor* Target = Parent->GetOwner();
    auto* Range = NewObject<USphereComponent>(Target,
        MakeUniqueObjectName(Target, USphereComponent::StaticClass(), TEXT("交互范围")), RF_Transient);
    Range->SetupAttachment(Parent);
    Range->SetAbsolute(false, false, true);
    Range->InitSphereRadius(FMath::Max(0.01f, RadiusMeters) * 100.00f);
    Range->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Range->SetCollisionObjectType(ECC_WorldDynamic);
    Range->SetCollisionResponseToAllChannels(ECR_Ignore);
    Range->SetGenerateOverlapEvents(false);
    Range->SetCanEverAffectNavigation(false);
    Range->SetHiddenInGame(true);
    Range->RegisterComponent();
    return Range;
}

bool ULxPlayerInteractionProbeComponent::IsInPassiveRange(const USphereComponent* Range, const ACharacter* Character)
{
    const auto* Capsule = IsValid(Character) ? Character->GetCapsuleComponent() : nullptr;
    return IsValid(Range) && Range->IsRegistered() && Range->IsQueryCollisionEnabled()
        && IsValid(Capsule) && Capsule->IsRegistered() && Capsule->IsQueryCollisionEnabled()
        && Range->GetWorld() == Capsule->GetWorld()
        && Range->OverlapComponent(Capsule->GetComponentLocation(), Capsule->GetComponentQuat(), Capsule->GetCollisionShape());
}

ULxPlayerInteractionProbeComponent::ULxPlayerInteractionProbeComponent()
{
    InteractionModule = CreateDefaultSubobject<ULxPlayerInteractionModule>(TEXT("玩家交互模块"));
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    PrimaryComponentTick.TickInterval = 0.05f;
}

void ULxPlayerInteractionProbeComponent::BeginPlay()
{
    Super::BeginPlay();
    SetComponentTickInterval(FMath::Max(0.01f, QueryIntervalSeconds));
}

void ULxPlayerInteractionProbeComponent::ClearDetectedProviders()
{
    const auto Previous = MoveTemp(PreviousProviders);
    PreviousProviders.Reset();
    for (const auto& Provider : Previous)
        if (Provider.IsValid()) Provider->UpdatePassivePlayerOverlap(GetOwner(), false);
    if (auto* Player = Cast<ALxPlayerCharacter>(GetOwner()))
        if (auto* Interaction = InteractionModule.Get())
            Interaction->UpdateCompanionCandidates({}, {});
}

void ULxPlayerInteractionProbeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearDetectedProviders();
    ShutdownSeat();
	InteractionModule->ShutdownModule();
	Super::EndPlay(Reason);
}

void ULxPlayerInteractionProbeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (ActiveSeat && GetOwner()->HasAuthority()) CheckSeat();
    ACharacter* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !Cast<APlayerController>(Character->GetController())
        || (!Character->HasAuthority() && !Character->IsLocallyControlled()))
    { ClearDetectedProviders(); return; }
    UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
    if (!Capsule || !Capsule->IsQueryCollisionEnabled()) { ClearDetectedProviders(); return; }
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits, Capsule->GetComponentLocation(), Capsule->GetComponentQuat(),
        FCollisionObjectQueryParams(ECC_WorldDynamic), Capsule->GetCollisionShape(),
        FCollisionQueryParams(SCENE_QUERY_STAT(PlayerInteractionProbe), false, Character));
    TSet<TWeakObjectPtr<ULxInteractableComponent>> Current;
    TArray<TWeakObjectPtr<ULxDriverSeatComponent>> Seats;
    TArray<TWeakObjectPtr<ALxAICharacter>> PartyCandidates;
    const auto* Player = Cast<ALxPlayerCharacter>(Character);
    const auto* Companion = Player ? Player->GetCompanionComponent() : nullptr;
    for (const FOverlapResult& Hit : Hits)
    {
        AActor* Target = Hit.GetActor();
        if (!IsValid(Target)) continue;
        // 单次查询兼顾普通交互、伙伴及驾驶范围。
        if (auto* Sphere = Cast<USphereComponent>(Hit.GetComponent()))
        {
            if (auto* Seat = Cast<ULxDriverSeatComponent>(Sphere->GetAttachParent()); IsValid(Seat) && Seat->CanDrive(Character))
                Seats.AddUnique(Seat);
            if (auto* AI = Cast<ALxAICharacter>(Target); Companion && AI && AI->GetPartyRange() == Sphere
                && Companion->CanInteractWith(AI)) PartyCandidates.AddUnique(AI);
        }
        TInlineComponentArray<ULxInteractableComponent*> Providers(Target);
        for (ULxInteractableComponent* Provider : Providers)
            if (Provider->IsPassiveInteractionCollider(Hit.GetComponent())) Current.Add(Provider);
    }
    const auto Previous = MoveTemp(PreviousProviders);
    PreviousProviders = Current;
    for (const auto& Provider : Previous)
        if (Provider.IsValid() && !Current.Contains(Provider)) Provider->UpdatePassivePlayerOverlap(Character, false);
    // 目标内部去重，并重新确认范围；同时兼容换树后重新登记同一个对象。
    for (const auto& Provider : Current)
        if (Provider.IsValid()) Provider->UpdatePassivePlayerOverlap(Character, true);
    if (auto* Interaction = Player ? InteractionModule.Get() : nullptr)
        Interaction->UpdateCompanionCandidates(Seats, PartyCandidates);
}
