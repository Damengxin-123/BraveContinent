#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedItemSaveModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedBackpackModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedEquipmentModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedProfessionModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedQuestModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedSkillBackpackModule.h"

#include "LxRoleSaveParticipant.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterPresentation.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "UObject/UObjectHash.h"

bool ULxRoleProfileSaveModule::CapturePart(FLxCharacterSaveRecord& Record) const
{
	const auto* Actor = GetTypedOuter<ACharacter>();
	if (!Actor) return false;
	LxCharacterPresentation::Capture(Actor, Record);
	return true;
}

void ULxCharacterDataTransactionComponent::RegisterSaveParts(ULxCharacterComponentBase& Component)
{
	TArray<UObject*> Parts;
	GetObjectsWithOuter(&Component, Parts, EGetObjectsFlags::None);
	for (auto* Part : Parts)
		if (IsValid(Part) && Cast<ILxRoleSaveParticipant>(Part)) SaveParts.AddUnique(Part);
}

void ULxCharacterDataTransactionComponent::UnregisterSaveParts(ULxCharacterComponentBase& Component)
{
	SaveParts.RemoveAll([&Component](auto Part){return !Part.IsValid() || Part->GetOuter() == &Component;});
}

bool ULxCharacterDataTransactionComponent::CollectSaveParts(TArray<UObject*>& Parts) const
{
	// 对已存在的完整档案禁止因核心功能暂时卸载而写入残缺数据。
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	bool bProfile = false, bItems = false;
	for (auto Entry : SaveParts)
	{
		auto* Part = Entry.Get();
		const auto* Component = Part ? Cast<ULxCharacterComponentBase>(Part->GetOuter()) : nullptr;
		if (!Component || !Component->IsRegistered() || Component->GetOwner() != GetOwner()) return false;
		bProfile |= Component->GetCharacterFeature() == ELxCharacterFeature::DataManagement;
		bItems |= Component->GetCharacterFeature() == ELxCharacterFeature::ItemManagement;
		Parts.Add(Part);
	}
	Parts.Sort([](const UObject& A, const UObject& B)
	{
		const auto Left = CastChecked<ULxCharacterComponentBase>(A.GetOuter())->GetCharacterFeature();
		const auto Right = CastChecked<ULxCharacterComponentBase>(B.GetOuter())->GetCharacterFeature();
		return Left == Right ? A.GetFName().LexicalLess(B.GetFName()) : uint8(Left) < uint8(Right);
	});
	return bProfile && bItems;
}

bool ULxCharacterDataTransactionComponent::CaptureCharacterRecord(FLxCharacterSaveRecord& Record) const
{
	TArray<UObject*> Parts;
	if (!CollectSaveParts(Parts)) return false;
	FLxCharacterSaveRecord Staged = Record;
	for (auto* Part : Parts)
		if (!CastChecked<ILxRoleSaveParticipant>(Part)->CapturePart(Staged)) return false;
	Record = MoveTemp(Staged);
	return true;
}

bool ULxCharacterDataTransactionComponent::RestoreCharacterRecord(const FLxCharacterSaveRecord& Record)
{
	TArray<UObject*> Parts;
	if (bRestoringCharacter || !CollectSaveParts(Parts)) return false;
	TGuardValue<bool> Guard(bRestoringCharacter, true);
	for (auto* Part : Parts)
		if (!CastChecked<ILxRoleSaveParticipant>(Part)->ValidatePart(Record)) return false;
	for (auto* Part : Parts)
		if (!IsValid(Part) || !CastChecked<ILxRoleSaveParticipant>(Part)->ApplyPart(Record)) return false;
	return true;
}

ULxItemSlotData* ULxCharacterDataTransactionComponent::GetShortcutSlot(int32 Index)
{
	auto* Items = ResolveItems();
	return Items ? Items->ItemSave->GetShortcutSlot(Index) : nullptr;
}

void ULxCharacterDataTransactionComponent::CaptureLANShortcuts(TArray<FLxShortcutSaveRecord>& Records) const
{
	auto* Items = ResolveItems();
	Records.Reset();
	if (Items) Items->ItemSave->CaptureLANShortcuts(Records);
}

bool ULxCharacterDataTransactionComponent::RestoreLANShortcuts(const TArray<FLxShortcutSaveRecord>& Records)
{
	auto* Items = ResolveItems();
	return Items ? Items->ItemSave->RestoreLANShortcuts(Records) : false;
}
