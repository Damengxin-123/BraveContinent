#include "CharacterSystem/BCCharacterInteractionComponent.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "Character/BCCharacter.h"

UBCCharacterInteractionComponent::UBCCharacterInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.20f;
}

void UBCCharacterInteractionComponent::RegisterCandidate(AActor* Provider)
{
	if (IsValid(Provider) && Provider->GetClass()->ImplementsInterface(UBCInteractable::StaticClass())) Candidates.Add(Provider);
}

void UBCCharacterInteractionComponent::UnregisterCandidate(AActor* Provider)
{
	Candidates.Remove(Provider);
	if (CurrentProvider.Get() == Provider) CancelInteraction();
}

TArray<FBCInteractionOption> UBCCharacterInteractionComponent::GetOptions() const
{
	TArray<FBCInteractionOption> Options;
	ABCCharacter* Character = Cast<ABCCharacter>(GetOwner());
	if (!Character || !Character->GetContent()->IsAlive() || Character->GetContent()->HasState(TEXT("State.Stunned"))) return Options;
	for (const TWeakObjectPtr<AActor>& Candidate : Candidates)
	{
		if (!Candidate.IsValid()) continue;
		FBCInteractionOption Option = IBCInteractable::Execute_GetInteractionOption(Candidate.Get(), Character);
		if (Option.Target != Candidate.Get() || !Option.bAvailable || !FMath::IsFinite(Option.RangeMeters) || Option.RangeMeters < 0.00f) continue;
		if (FVector::DistSquared(Character->GetActorLocation(), Candidate->GetActorLocation()) <= FMath::Square(Option.RangeMeters * 100.00f)) Options.Add(Option);
	}
	Options.Sort([Character](const FBCInteractionOption& A, const FBCInteractionOption& B)
	{
		const double DistanceA = FVector::DistSquared(Character->GetActorLocation(), A.Target->GetActorLocation());
		const double DistanceB = FVector::DistSquared(Character->GetActorLocation(), B.Target->GetActorLocation());
		return DistanceA == DistanceB ? A.Target->GetName() < B.Target->GetName() : DistanceA < DistanceB;
	});
	return Options;
}

FBCOperationResult UBCCharacterInteractionComponent::TryInteract(AActor* Provider, int32 ExpectedRevision)
{
	FBCOperationResult Failure;
	Failure.Message = FText::FromString(TEXT("交互对象、距离或选项版本已经失效。"));
	if (bExecuting || !GetOwner()->HasAuthority() || !IsValid(Provider)) return Failure;
	const TArray<FBCInteractionOption> Options = GetOptions();
	if (!Options.ContainsByPredicate([&](const FBCInteractionOption& Option) { return Option.Target == Provider && Option.Revision == ExpectedRevision; })) return Failure;
	TGuardValue<bool> Guard(bExecuting, true);
	FBCOperationResult Result = IBCInteractable::Execute_ExecuteInteraction(Provider, Cast<ABCCharacter>(GetOwner()), ExpectedRevision);
	if (Result.bSuccess)
	{
		CurrentProvider = Provider;
		CurrentRevision = ExpectedRevision;
	}
	OnInteractionCompleted(Provider, Result);
	return Result;
}

FBCOperationResult UBCCharacterInteractionComponent::InteractNearest()
{
	const TArray<FBCInteractionOption> Options = GetOptions();
	if (!Options.IsEmpty()) return TryInteract(Options[0].Target, Options[0].Revision);
	FBCOperationResult Result;
	Result.Message = FText::FromString(TEXT("附近没有可交互对象。"));
	return Result;
}

void UBCCharacterInteractionComponent::CancelInteraction()
{
	const bool bHadSession = CurrentProvider.IsValid() || CurrentRevision != 0;
	CurrentProvider.Reset();
	CurrentRevision = 0;
	if (bHadSession) OnInteractionEnded();
}

void UBCCharacterInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	for (auto It = Candidates.CreateIterator(); It; ++It) if (!It->IsValid()) It.RemoveCurrent();
	if (CurrentRevision == 0) return;
	const TArray<FBCInteractionOption> Options = GetOptions();
	if (!Options.ContainsByPredicate([&](const FBCInteractionOption& Option) { return Option.Target == CurrentProvider.Get() && Option.Revision == CurrentRevision; })) CancelInteraction();
}

FText UBCCharacterInteractionComponent::GetPrompt() const
{
	const TArray<FBCInteractionOption> Options = GetOptions();
	return Options.IsEmpty() ? FText::GetEmpty() : FText::FromString(TEXT("E  ") + Options[0].Label.ToString());
}

void UBCCharacterInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelInteraction();
	Candidates.Reset();
	Super::EndPlay(EndPlayReason);
}
