#include "LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/Migration/LxMigrationSampleCharacter.h"


#include "LxGameSaveData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"

FGameplayTag ULxCharacterSaveComponent::GetSaveID() const
{
	const FGameplayTag ExplicitID = Super::GetSaveID();
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	return ExplicitID.IsValid() || !Character ? ExplicitID : Character->GetCharacterIDTag();
}

bool ULxCharacterSaveComponent::InitializeSaveComponent()
{
	return bSaveLocalProfile ? Super::InitializeSaveComponent() : true;
}

bool ULxCharacterSaveComponent::CaptureSaveData(ULxGameSaveData* InSaveData) const
{
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterDataTransactionComponent* Content = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!InSaveData || !Character || !Character->HasAuthority() || !GetSaveID().IsValid() || !Content )
	{
		return false;
	}
	FLxCharacterSaveRecord Record;
	Record.SaveID = GetSaveID();
	Record.CharacterIndex = CharacterIndex;
	if (!Content->CaptureCharacterRecord(Record)) return false;
	InSaveData->Players.Add(Record.SaveID, MoveTemp(Record));
	return true;
}

bool ULxCharacterSaveComponent::RestoreSaveData(const ULxGameSaveData* InSaveData)
{
	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	ULxCharacterDataTransactionComponent* Content = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!InSaveData || !Character || !Character->HasAuthority() || !GetSaveID().IsValid() || !Content )
	{
		return false;
	}
	const FLxCharacterSaveRecord* Record = InSaveData->Players.Find(GetSaveID());
	if (!Record)
	{
		return true;
	}
	if (Record->SaveID != GetSaveID() || (CharacterIndex.IsValid() && Record->CharacterIndex.IsValid() && Record->CharacterIndex != CharacterIndex))
	{
		return false;
	}
	if (!Record->bHasGameplayData)
	{
		return true;
	}
	return Content->RestoreCharacterRecord(*Record);
}

ULxItemSlotData* ULxCharacterSaveComponent::GetShortcutSlot(int32 Index)
{
	auto* Data = GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data ? Data->GetShortcutSlot(Index) : nullptr;
}

void ULxCharacterSaveComponent::CaptureLANShortcuts(TArray<FLxShortcutSaveRecord>& Records) const
{
	auto* Data = GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	Records.Reset();
	if (Data) Data->CaptureLANShortcuts(Records);
}

bool ULxCharacterSaveComponent::RestoreLANShortcuts(const TArray<FLxShortcutSaveRecord>& Records)
{
	auto* Data = GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	return Data ? Data->RestoreLANShortcuts(Records) : false;
}
