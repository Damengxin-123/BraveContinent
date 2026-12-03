#include "LxLocalQuestSyncModule.h"

#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"

void FLxLocalQuestSyncModule::SetSource(ULxCharacterDataTransferComponent* NewSource)
{
	if (ULxCharacterDataTransferComponent* OldSource = Source.Get())
	{
		OldSource->OnQuestProgressChanged.RemoveAll(this);
	}

	Source = NewSource;
	if (NewSource)
	{
		NewSource->OnQuestProgressChanged.AddRaw(this, &FLxLocalQuestSyncModule::Refresh);
	}
	Refresh();
}

void FLxLocalQuestSyncModule::Refresh()
{
	States.Reset();
	if (const ULxCharacterDataTransferComponent* Data = Source.Get())
	{
		for (const FLxQuestRuntimeRecord& Record : Data->GetAllQuestRecords())
		{
			States.FindOrAdd(Record.QuestSeriesId).Add(Record.QuestId, Record.State);
		}
	}
	OnUpdated.Broadcast();
}

ELxQuestHint FLxLocalQuestSyncModule::GetHint(FGameplayTag SeriesId, FGameplayTag QuestId) const
{
	const ULxCharacterDataTransferComponent* Data = Source.Get();
	if (!Data) return ELxQuestHint::None;

	const auto* Series = States.Find(SeriesId);
	const ELxQuestRuntimeState State = Series ? Series->FindRef(QuestId) : ELxQuestRuntimeState::NotAccepted;
	return LxQuestHint::FromState(State,
		State == ELxQuestRuntimeState::NotAccepted && Data->CanAcceptQuest(SeriesId, QuestId));
}
