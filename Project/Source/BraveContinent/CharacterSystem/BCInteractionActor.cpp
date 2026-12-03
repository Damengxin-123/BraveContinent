#include "CharacterSystem/BCInteractionActor.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterInteractionComponent.h"
#include "Character/BCCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"

ABCInteractionActor::ABCInteractionActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Appearance = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Appearance"));
	SetRootComponent(Appearance);
	Appearance->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Range = CreateDefaultSubobject<USphereComponent>(TEXT("Range"));
	Range->SetupAttachment(Appearance);
	Range->SetAbsolute(false, false, true);
	Range->SetSphereRadius(3.00f * 100.00f);
	Range->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Range->SetCollisionResponseToAllChannels(ECR_Ignore);
	Range->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Range->SetGenerateOverlapEvents(true);
}

void ABCInteractionActor::BeginPlay()
{
	Super::BeginPlay();
	Source = UBCCharacterEffectComponent::MakeSource(EBCSourceKind::Interaction, GetFName(), this);
	Range->SetSphereRadius(FMath::Max(0.10f, RangeMeters) * 100.00f);
	Range->OnComponentBeginOverlap.AddDynamic(this, &ABCInteractionActor::OnRangeBegin);
	Range->OnComponentEndOverlap.AddDynamic(this, &ABCInteractionActor::OnRangeEnd);
	TArray<AActor*> Overlaps;
	Range->GetOverlappingActors(Overlaps, ABCCharacter::StaticClass());
	for (AActor* Actor : Overlaps) if (ABCCharacter* Character = Cast<ABCCharacter>(Actor)) Character->GetInteraction()->RegisterCandidate(this);
}

void ABCInteractionActor::OnRangeBegin(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComponent, int32 BodyIndex, bool bFromSweep, const FHitResult& Hit)
{
	if (ABCCharacter* Character = Cast<ABCCharacter>(Other)) Character->GetInteraction()->RegisterCandidate(this);
}

void ABCInteractionActor::OnRangeEnd(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComponent, int32 BodyIndex)
{
	if (ABCCharacter* Character = Cast<ABCCharacter>(Other)) if (!Range->IsOverlappingActor(Character)) Character->GetInteraction()->UnregisterCandidate(this);
}

FBCInteractionOption ABCInteractionActor::GetInteractionOption_Implementation(ABCCharacter* Character) const
{
	FBCInteractionOption Option;
	Option.Target = const_cast<ABCInteractionActor*>(this);
	Option.Label = Prompt;
	Option.Revision = Revision;
	Option.RangeMeters = RangeMeters;
	Option.bAvailable = !bCompleted && !bCommitting && IsValid(Character) && Character->GetContent()->IsAlive();
	return Option;
}

FBCOperationResult ABCInteractionActor::ExecuteInteraction_Implementation(ABCCharacter* Character, int32 ExpectedRevision)
{
	FBCOperationResult Failure;
	Failure.Message = FText::FromString(TEXT("交互已经完成或当前条件不允许执行。"));
	if (!HasAuthority() || bCompleted || bCommitting || ExpectedRevision != Revision || !IsValid(Character)
		|| !Character->GetContent()->IsAlive() || !FMath::IsFinite(RangeMeters) || RangeMeters < 0.00f
		|| FVector::DistSquared(GetActorLocation(), Character->GetActorLocation()) > FMath::Square(RangeMeters * 100.00f)) return Failure;
	TGuardValue<bool> Guard(bCommitting, true);
	FBCEffectPackage Package;
	Package.Policy = EBCApplyPolicy::Instant;
	Package.Entries = RewardEntries;
	FBCOperationResult Result = Character->GetEffects()->ApplyPackage(Package, Source);
	if (Result.bSuccess)
	{
		bCompleted = bOneShot;
		++Revision;
		OnInteractionCommitted(Character);
	}
	return Result;
}

void ABCInteractionActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TArray<AActor*> Overlaps;
	Range->GetOverlappingActors(Overlaps, ABCCharacter::StaticClass());
	for (AActor* Actor : Overlaps) if (ABCCharacter* Character = Cast<ABCCharacter>(Actor)) Character->GetInteraction()->UnregisterCandidate(this);
	Range->OnComponentBeginOverlap.RemoveAll(this);
	Range->OnComponentEndOverlap.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}
