#include "LxRestSeat.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Net/UnrealNetwork.h"

ALxRestSeat::ALxRestSeat()
{
	bReplicates = true;
	SeatMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SeatMesh"));
	SetRootComponent(SeatMesh);
	SeatMesh->SetMobility(EComponentMobility::Static);
	SeatMesh->SetCollisionProfileName(TEXT("BlockAll"));

	Interaction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("RestInteraction"));
	auto* Tree = CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("默认休息交互树"));
	auto* Node = CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("休息节点"));
	Node->NodeId = FGuid(0xDB265CC4, 0xBD964892, 0xAD325F41, 0x59677EA0);
	Node->Type = ELxInteractionActionType::Rest;
	Node->PromptText = NSLOCTEXT("LxRest", "Rest", "休息一下");
	Tree->Nodes.Add(Node);
	Tree->Roots.Add(Node->NodeId);
	Interaction->InteractionTreeAsset = Tree;
}

void ALxRestSeat::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Interaction->AssetInteractionRangeRadius = FMath::Max(0.10f, InteractionRadiusMeters) * 100.00f;
}

void ALxRestSeat::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && IsValid(Occupant))
		Occupant->FindComponentByClass<ULxCharacterDataTransactionComponent>()->StopRest();
	Super::EndPlay(Reason);
}

void ALxRestSeat::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALxRestSeat, Occupant);
}

bool ALxRestSeat::CanSeat(const ALxPlayerCharacter* Player) const
{
	if (!IsValid(Player) || IsValid(Occupant)) return false;
	const auto* Transaction = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	return Transaction && !Transaction->IsResting() && Transaction->IsCharacterAlive() && FindAnimation(Player);
}

const FLxRestAnimation* ALxRestSeat::FindAnimation(const ALxPlayerCharacter* Player) const
{
	const auto* Mesh = Player->GetMesh()->GetSkeletalMeshAsset();
	const auto* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton) return nullptr;
	const FLxRestAnimation* Compatible = nullptr;
	for (const FLxRestAnimation& Animation : SitAnimations)
	{
		USkeleton* AnimationSkeleton = Animation.Sequence ? Animation.Sequence->GetSkeleton() : nullptr;
		if (!AnimationSkeleton) continue;
		if (AnimationSkeleton == Skeleton) return &Animation;
		if (!Compatible && Skeleton->GetCompatibleSkeletons().Contains(TSoftObjectPtr<USkeleton>(AnimationSkeleton)))
			Compatible = &Animation;
	}
	return Compatible;
}

void ALxRestSeat::SetOccupant(ALxPlayerCharacter* Player)
{
	Occupant = Player;
	ForceNetUpdate();
	OnRep_Occupant();
}

void ALxRestSeat::OnRep_Occupant()
{
	Interaction->RefreshInteractionOptions();
}
