#include "LxLocalQuestSyncModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"


void FLxLocalQuestSyncModule::SetSource(ULxCharacterDataTransactionComponent* NewSource)
{
	if (ULxCharacterDataTransactionComponent* OldSource = Source.Get())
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
	if (const ULxCharacterDataTransactionComponent* Data = Source.Get())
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
	const ULxCharacterDataTransactionComponent* Data = Source.Get();
	if (!Data) return ELxQuestHint::None;

	const auto* Series = States.Find(SeriesId);
	const ELxQuestRuntimeState State = Series ? Series->FindRef(QuestId) : ELxQuestRuntimeState::NotAccepted;
	return LxQuestHint::FromState(State,
		State == ELxQuestRuntimeState::NotAccepted && Data->CanAcceptQuest(SeriesId, QuestId));
}
