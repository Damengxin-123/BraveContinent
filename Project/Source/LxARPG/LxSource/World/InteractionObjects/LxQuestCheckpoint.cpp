#include "LxQuestCheckpoint.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/ShapeComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/World/Travel/LxRegionTravelComponent.h"

ALxQuestCheckpoint::ALxQuestCheckpoint()
{
	GetCollisionComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCollisionComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ALxQuestCheckpoint::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) OnActorBeginOverlap.AddUniqueDynamic(this, &ThisClass::OnCheckpointEntered);
}

void ALxQuestCheckpoint::OnCheckpointEntered(AActor* Checkpoint, AActor* Visitor)
{
	auto* Player = Cast<ALxPlayerCharacter>(Visitor);
	auto* Controller = Player ? Cast<ALxPlayerController>(Player->GetController()) : nullptr;
	auto* Data = Controller ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!HasAuthority() || !Data) return;
	// 旧任务路标和受限入口休眠，既不提示已撤下的任务，也不自动放行。
	if (SeriesId.IsValid() && ULxQuestStaticDataModule::IsSeriesDetached(GetWorld(), SeriesId)) return;

	if (PassageDestination)
	{
		const bool bUnrestricted = !SeriesId.IsValid() && !QuestId.IsValid();
		if (!bUnrestricted && !Data->IsQuestCompleted(SeriesId, QuestId))
		{
			if (!PassageDeniedText.IsEmpty()) Controller->ClientMessage(PassageDeniedText.ToString());
			return;
		}
		Controller->GetRegionTravelComponent()->TravelToRegion(
			PassageDestination->GetActorLocation() / 100.0, PassageDestination->GetActorRotation());
		return;
	}

	// 路标直接走现有接取和提交事务，顺序由任务前置校验，重复经过不会发奖。
	Data->AcceptDialogueQuest(SeriesId, QuestId);
	if (Data->CanSubmitQuest(SeriesId, QuestId)) Data->SubmitQuest(SeriesId, QuestId);
}
