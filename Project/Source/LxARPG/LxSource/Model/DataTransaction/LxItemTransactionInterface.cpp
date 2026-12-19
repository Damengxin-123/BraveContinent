#include "LxCharacterDataTransactionComponent.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxEntryEffectDataModule.h"

#include "LxCharacterItemManagementComponent.h"
#include "LxManagedBackpackModule.h"
#include "LxManagedEquipmentModule.h"
#include "LxManagedSkillBackpackModule.h"
#include "LxManagedBuffModule.h"
#include "LxManagedProfessionModule.h"
#include "LxManagedQuestModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"

ULxCharacterItemManagementComponent* ULxCharacterDataTransactionComponent::ResolveItems() const
{
	const auto* Entry = Features.Find(ELxCharacterFeature::ItemManagement);
	return Entry ? Cast<ULxCharacterItemManagementComponent>(Entry->Get()) : nullptr;
}

bool ULxCharacterDataTransactionComponent::QueryCharacterAttributeValue(const FGameplayTag InAttributeIDTag, float& OutAttributeValue) const
{
	OutAttributeValue = 0.f;
	FLxScalarAttributeData Scalar; if (GetScalarAttribute(InAttributeIDTag, Scalar)) { OutAttributeValue = Scalar.Value; return true; }
	FLxResourceAttributeData Resource; if (GetResourceAttribute(InAttributeIDTag, Resource)) { OutAttributeValue = Resource.Value; return true; }
	FLxRangeAttributeData Range; if (GetRangeAttribute(InAttributeIDTag, Range)) { OutAttributeValue = Range.Value; return true; }
	return false;
}

void ULxCharacterDataTransactionComponent::GetAllBackpackItems(TArray<ULxItemSlotData*>& OutSlots) const
{
	OutSlots.Reset();
	if (auto* Items = ResolveItems())
		for (ULxItemSlotData* Slot : Items->BackpackModule->GetAllItems()) OutSlots.Add(Slot);
}

void ULxCharacterDataTransactionComponent::GetAllEquipment(TArray<ULxItemSlotData*>& OutSlots) const
{
	OutSlots.Reset();
	if (auto* Items = ResolveItems())
		for (ULxItemSlotData* Slot : Items->EquipmentModule->GetEquipmentSlots()) OutSlots.Add(Slot);
}

bool ULxCharacterDataTransactionComponent::HasEquippedItem(FName ItemTag) const
{
	const auto* Items = ResolveItems();
	return Items && Items->HasEquippedItem(ItemTag);
}

int32 ULxCharacterDataTransactionComponent::CountEquippedGems(FName Gem) const
{
	const auto* Items = ResolveItems();
	return Items ? Items->CountEquippedGems(Gem) : 0;
}

bool ULxCharacterDataTransactionComponent::FindRuneRecipe(FGuid Id, FLxRuneSkillRecipe& OutRecipe) const
{
	const auto* Items = ResolveItems();
	const auto* Recipe = Items ? Items->SkillBackpackModule->FindRuneRecipe(Id) : nullptr;
	OutRecipe = Recipe ? *Recipe : FLxRuneSkillRecipe{};
	return Recipe != nullptr;
}

void ULxCharacterDataTransactionComponent::HandleEquipmentSkillFeedback(const FLxSkillFeedback& Feedback)
{
	if (Feedback.Event == ELxEquipmentTrigger::Hit) RecordCombatActivity();
	if (auto* Entries = ResolveEntryEffects()) Entries->HandleEquipmentSkillFeedback(Feedback);
}

bool ULxCharacterDataTransactionComponent::RequestLearnProfession(FGameplayTag ProfessionID)
{
	return GetOwner() && GetOwner()->HasAuthority() && LearnProfession(ProfessionID, 1, true, true);
}

bool ULxCharacterDataTransactionComponent::CanAddItemList(const TArray<FLxItemQuote>& InItemList) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->CanAddItemList(InItemList);
}

bool ULxCharacterDataTransactionComponent::AddItemList(const TArray<FLxItemQuote>& InItemList)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->AddItemList(InItemList);
}

bool ULxCharacterDataTransactionComponent::CheckHaveItemList(const TArray<FLxItemQuote>& InItemList) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->CheckHaveItemList(InItemList);
}

bool ULxCharacterDataTransactionComponent::RemoveItemList(const TArray<FLxItemQuote>& InItemList)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->RemoveItemList(InItemList);
}

void ULxCharacterDataTransactionComponent::SortingOfItems()
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->BackpackModule->SortingOfItems();
}

ULxItemSlotData* ULxCharacterDataTransactionComponent::GetBackpackSlotAt(int32 SlotIndex) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->BackpackModule->GetBackpackSlotAt(SlotIndex);
}

int64 ULxCharacterDataTransactionComponent::GetGoldCount() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BackpackModule->GetGoldCount();
}

int32 ULxCharacterDataTransactionComponent::GetUsedSlotCount() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BackpackModule->GetUsedSlotCount();
}

int32 ULxCharacterDataTransactionComponent::GetTotalSlotCount() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BackpackModule->GetTotalSlotCount();
}

bool ULxCharacterDataTransactionComponent::InstallDimensionalSatchel()
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->InstallDimensionalSatchel();
}

bool ULxCharacterDataTransactionComponent::HasDimensionalSatchel() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->HasDimensionalSatchel();
}

void ULxCharacterDataTransactionComponent::RestoreDimensionalSatchel(bool bInstalled)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->BackpackModule->RestoreDimensionalSatchel(bInstalled);
}

bool ULxCharacterDataTransactionComponent::MoveBackpackSlot(int32 SourceSlotIndex, int32 TargetSlotIndex)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->MoveBackpackSlot(SourceSlotIndex, TargetSlotIndex);
}

ULxItemTransferTicket* ULxCharacterDataTransactionComponent::BeginSafeExtractItem(int32 SlotIndex, FText& OutReason)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutReason = {};
		return nullptr;
	}
	return Items->BackpackModule->BeginSafeExtractItem(SlotIndex, OutReason);
}

bool ULxCharacterDataTransactionComponent::CanAcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutReason = {};
		return false;
	}
	return Items->BackpackModule->CanAcceptSafeItem(Ticket, OutReason);
}

bool ULxCharacterDataTransactionComponent::AcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutReason = {};
		return false;
	}
	return Items->BackpackModule->AcceptSafeItem(Ticket, OutReason);
}

bool ULxCharacterDataTransactionComponent::SplitItemStack(int32 SlotIndex, int32 Count, FText& OutReason)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutReason = {};
		return false;
	}
	return Items->BackpackModule->SplitItemStack(SlotIndex, Count, OutReason);
}

bool ULxCharacterDataTransactionComponent::RestoreBackpackSaveData(int32 InSlotCount, const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BackpackModule->RestoreBackpackSaveData(InSlotCount, InSlots, bApply);
}

bool ULxCharacterDataTransactionComponent::OwnsEquipmentSlot(const ULxItemSlotData* Slot) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->EquipmentModule->OwnsEquipmentSlot(Slot);
}

ELxItemSlotDropResult ULxCharacterDataTransactionComponent::MoveEquipmentItem(ULxItemSlotData* Target, ULxItemSlotData* Source)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return ELxItemSlotDropResult::FailedInvalidSource;
	}
	return Items->EquipmentModule->MoveEquipmentItem(Target, Source);
}

bool ULxCharacterDataTransactionComponent::SetEquipmentItem(ULxItemSlotData* Target, ULxItemBase* Item)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->EquipmentModule->SetEquipmentItem(Target, Item);
}

bool ULxCharacterDataTransactionComponent::RestoreEquipmentSaveData(const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->EquipmentModule->RestoreEquipmentSaveData(InSlots, bApply);
}

bool ULxCharacterDataTransactionComponent::AddSkillItemsByTagID(const TArray<FGameplayTag>& InSkillItemIDTags)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->SkillBackpackModule->AddSkillItemsByTagID(InSkillItemIDTags);
}

void ULxCharacterDataTransactionComponent::SyncEquipmentGrantedSkillItems(const TArray<FGameplayTag>& InSkillItemIDTags)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->SkillBackpackModule->SyncEquipmentGrantedSkillItems(InSkillItemIDTags);
}

void ULxCharacterDataTransactionComponent::GetAllSkillItemSlots(TArray<ULxItemSlotData*>& OutSkillItemSlots) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutSkillItemSlots = {};
		return;
	}
	Items->SkillBackpackModule->GetAllSkillItemSlots(OutSkillItemSlots);
}

void ULxCharacterDataTransactionComponent::QuerySkillItemSlotsByTag(FGameplayTag InSkillTag, TArray<ULxItemSlotData*>& OutSkillItemSlots) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutSkillItemSlots = {};
		return;
	}
	Items->SkillBackpackModule->QuerySkillItemSlotsByTag(InSkillTag, OutSkillItemSlots);
}

ULxSkillItem* ULxCharacterDataTransactionComponent::FindSkillItemByTagID(FGameplayTag InSkillItemIDTag) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->SkillBackpackModule->FindSkillItemByTagID(InSkillItemIDTag);
}

ULxSkillItem* ULxCharacterDataTransactionComponent::FindRuneSkill(FGuid Id) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->SkillBackpackModule->FindRuneSkill(Id);
}

TArray<FLxRuneDisplayData> ULxCharacterDataTransactionComponent::GetLearnedRunes() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->GetLearnedRunes();
}

bool ULxCharacterDataTransactionComponent::LearnRune(FName RuneId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->SkillBackpackModule->LearnRune(RuneId);
}

void ULxCharacterDataTransactionComponent::RecordPaidRunePurchase(FName RuneId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->SkillBackpackModule->RecordPaidRunePurchase(RuneId);
}

int32 ULxCharacterDataTransactionComponent::GetRuneModifierLimit() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->GetRuneModifierLimit();
}

int32 ULxCharacterDataTransactionComponent::GetBaseRuneModifierLimit() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->GetBaseRuneModifierLimit();
}

bool ULxCharacterDataTransactionComponent::CanCastRuneRecipe(FGuid Id) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->SkillBackpackModule->CanCastRuneRecipe(Id);
}

FLxRuneSkillBook ULxCharacterDataTransactionComponent::GetRuneBook() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->GetRuneBook();
}

bool ULxCharacterDataTransactionComponent::RestoreRuneBook(const FLxRuneSkillBook& Book, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->SkillBackpackModule->RestoreRuneBook(Book, bApply);
}

int32 ULxCharacterDataTransactionComponent::CrystalCost(const FLxRuneSkillRecipe& Draft) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->CrystalCost(Draft);
}

int64 ULxCharacterDataTransactionComponent::CrystalBalance() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->SkillBackpackModule->CrystalBalance();
}

void ULxCharacterDataTransactionComponent::GrantProfessionRunes(FGameplayTag Profession)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->SkillBackpackModule->GrantProfessionRunes(Profession);
}

FText ULxCharacterDataTransactionComponent::CommitRuneSkill(FLxRuneSkillRecipe Recipe)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return FText::FromString(TEXT("技能背包不可用"));
	}
	return Items->SkillBackpackModule->CommitRuneSkill(Recipe);
}

bool ULxCharacterDataTransactionComponent::RequestRuneSkill(const FLxRuneSkillRecipe& Recipe, FGuid RequestId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->SkillBackpackModule->RequestRuneSkill(Recipe, RequestId);
}

ULxBuff* ULxCharacterDataTransactionComponent::AddBuff(FGameplayTag InBuffIDTag, float InEffectProportion, float InDurationOverride, ELxCharacterEntrySource InEntrySource)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->BuffModule->AddBuff(InBuffIDTag, InEffectProportion, InDurationOverride, InEntrySource);
}

ULxBuff* ULxCharacterDataTransactionComponent::AddBuffFromSourceContext(FGameplayTag InBuffIDTag, float InEffectProportion, float InDurationOverride, const FLxEffectSourceContext& InSourceContext, bool bMaintainBySource)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->BuffModule->AddBuffFromSourceContext(InBuffIDTag, InEffectProportion, InDurationOverride, InSourceContext, bMaintainBySource);
}

bool ULxCharacterDataTransactionComponent::RemoveBuff(ULxBuff* InBuffLogic)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->BuffModule->RemoveBuff(InBuffLogic);
}

int32 ULxCharacterDataTransactionComponent::RemoveBuffSourceReferenceByTagID(FGameplayTag InBuffIDTag, ELxCharacterEntrySource InEntrySource, int32 InReferenceCount)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BuffModule->RemoveBuffSourceReferenceByTagID(InBuffIDTag, InEntrySource, InReferenceCount);
}

int32 ULxCharacterDataTransactionComponent::RemoveBuffSourceReferencesBySourceContext(const FLxEffectSourceContext& InSourceContext)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BuffModule->RemoveBuffSourceReferencesBySourceContext(InSourceContext);
}

void ULxCharacterDataTransactionComponent::ClearBuffs()
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->BuffModule->ClearBuffs();
}

void ULxCharacterDataTransactionComponent::GetActiveBuffs(TArray<ULxBuff*>& OutBuffList) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutBuffList = {};
		return;
	}
	Items->BuffModule->GetActiveBuffs(OutBuffList);
}

float ULxCharacterDataTransactionComponent::GetBuffEffectProportion(ULxBuff* InBuffLogic) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->BuffModule->GetBuffEffectProportion(InBuffLogic);
}

bool ULxCharacterDataTransactionComponent::CanLearnProfession(FGameplayTag InProfessionIDTag, FLxProfessionLearnCheckResult& OutCheckResult, bool bCheckRequirements)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutCheckResult = {};
		return false;
	}
	return Items->ProfessionModule->CanLearnProfession(InProfessionIDTag, OutCheckResult, bCheckRequirements);
}

bool ULxCharacterDataTransactionComponent::LearnProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel, bool bInCanUpgrade, bool bCheckRequirements)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->ProfessionModule->LearnProfession(InProfessionIDTag, InInitialLevel, bInCanUpgrade, bCheckRequirements);
}

bool ULxCharacterDataTransactionComponent::GrantProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel, bool bInCanUpgrade)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->ProfessionModule->GrantProfession(InProfessionIDTag, InInitialLevel, bInCanUpgrade);
}

void ULxCharacterDataTransactionComponent::AddProfessionExperienceByType(ELxProfessionType InProfessionType, float InExperience)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->ProfessionModule->AddProfessionExperienceByType(InProfessionType, InExperience);
}

void ULxCharacterDataTransactionComponent::BuildAllProfessionEffectPackages(TArray<FLxEffectPackage>& OutEffectPackages)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutEffectPackages = {};
		return;
	}
	Items->ProfessionModule->BuildAllProfessionEffectPackages(OutEffectPackages);
}

void ULxCharacterDataTransactionComponent::GetLearnedProfessions(TArray<FLxProfessionRuntimeData>& OutProfessionList) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutProfessionList = {};
		return;
	}
	Items->ProfessionModule->GetLearnedProfessions(OutProfessionList);
}

void ULxCharacterDataTransactionComponent::CaptureProfessionSaveData(TArray<FLxProfessionSaveRecord>& OutRecords) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutRecords = {};
		return;
	}
	Items->ProfessionModule->CaptureProfessionSaveData(OutRecords);
}

bool ULxCharacterDataTransactionComponent::RestoreProfessionSaveData(const TArray<FLxProfessionSaveRecord>& InRecords, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->ProfessionModule->RestoreProfessionSaveData(InRecords, bApply);
}

void ULxCharacterDataTransactionComponent::GetAllProfessionDefinitions(TArray<ULxProfessionDefinition*>& OutProfessionDefinitions) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutProfessionDefinitions = {};
		return;
	}
	Items->ProfessionModule->GetAllProfessionDefinitions(OutProfessionDefinitions);
}

ULxProfessionDefinition* ULxCharacterDataTransactionComponent::GetProfessionDefinition(FGameplayTag InProfessionIDTag) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return nullptr;
	}
	return Items->ProfessionModule->GetProfessionDefinition(InProfessionIDTag);
}

bool ULxCharacterDataTransactionComponent::GetProfessionRuntimeData(FGameplayTag InProfessionIDTag, FLxProfessionRuntimeData& OutProfessionData) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		OutProfessionData = {};
		return false;
	}
	return Items->ProfessionModule->GetProfessionRuntimeData(InProfessionIDTag, OutProfessionData);
}

bool ULxCharacterDataTransactionComponent::HasProfession(FGameplayTag InProfessionIDTag) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->ProfessionModule->HasProfession(InProfessionIDTag);
}

ELxQuestRuntimeState ULxCharacterDataTransactionComponent::GetQuestState(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetQuestState(QuestSeriesId, QuestId);
}

bool ULxCharacterDataTransactionComponent::CanAcceptQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->CanAcceptQuest(QuestSeriesId, QuestId);
}

bool ULxCharacterDataTransactionComponent::AcceptDialogueQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->AcceptDialogueQuest(QuestSeriesId, QuestId);
}

void ULxCharacterDataTransactionComponent::RecordFieldKill(int32 Tier, bool bElite, FGameplayTag MonsterKind)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->QuestModule->RecordFieldKill(Tier, bElite, MonsterKind);
}

void ULxCharacterDataTransactionComponent::RefreshItemGoals()
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->QuestModule->RefreshItemGoals();
}

void ULxCharacterDataTransactionComponent::RecordItemUse(FGameplayTag Item, FGuid ActionInstanceId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->QuestModule->RecordItemUse(Item, ActionInstanceId);
}

void ULxCharacterDataTransactionComponent::RecordCraftedItem(FGameplayTag Item, int32 Quantity)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->QuestModule->RecordCraftedItem(Item, Quantity);
}

bool ULxCharacterDataTransactionComponent::CanSubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->CanSubmitQuest(QuestSeriesId, QuestId);
}

bool ULxCharacterDataTransactionComponent::SubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->SubmitQuest(QuestSeriesId, QuestId);
}

bool ULxCharacterDataTransactionComponent::IsQuestCompleted(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->IsQuestCompleted(QuestSeriesId, QuestId);
}

TArray<FLxQuestRuntimeRecord> ULxCharacterDataTransactionComponent::GetAllQuestRecords() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetAllQuestRecords();
}

bool ULxCharacterDataTransactionComponent::RestoreQuestSaveData(const TArray<FLxQuestRuntimeRecord>& InRecords, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->RestoreQuestSaveData(InRecords, bApply);
}

int32 ULxCharacterDataTransactionComponent::GetReputation(ELxReputationFaction Faction) const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetReputation(Faction);
}

FText ULxCharacterDataTransactionComponent::GetHonorTitle() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetHonorTitle();
}

FText ULxCharacterDataTransactionComponent::GetCivicRecordText() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetCivicRecordText();
}

bool ULxCharacterDataTransactionComponent::SpendReputation(ELxReputationFaction Faction, int32 Amount)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->SpendReputation(Faction, Amount);
}

void ULxCharacterDataTransactionComponent::RefundReputation(ELxReputationFaction Faction, int32 Amount)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return;
	}
	Items->QuestModule->RefundReputation(Faction, Amount);
}

TArray<int32> ULxCharacterDataTransactionComponent::GetReputationSpent() const
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return {};
	}
	return Items->QuestModule->GetReputationSpent();
}

bool ULxCharacterDataTransactionComponent::RestoreReputationSpent(const TArray<int32>& Values, bool bApply)
{
	auto* Items = ResolveItems();
	if (!Items)
	{
		return false;
	}
	return Items->QuestModule->RestoreReputationSpent(Values, bApply);
}

bool ULxCharacterDataTransactionComponent::UseBackpackItem(int32 SlotIndex)
{
	auto* Items = ResolveItems();
	return Items && Items->UseBackpackItem(SlotIndex);
}

void ULxCharacterDataTransactionComponent::RecordCombatActivity()
{
	if (auto* Entries = ResolveEntryEffects(); Entries && GetWorld()) Entries->LastCombatTime = GetWorld()->GetTimeSeconds();
}

void ULxCharacterDataTransactionComponent::QueryBackpackItemsByFilter(ELxItemType InItemType, ELxItemRarityType InRarityType, TArray<ULxItemSlotData*>& OutItemSlots) const
{
	OutItemSlots.Reset();

	const bool bFilterByItemType = InItemType != ELxItemType::None;
	const bool bFilterByRarity = InRarityType != ELxItemRarityType::None;

	TArray<ULxItemSlotData*> AllSlots;
	GetAllBackpackItems(AllSlots);

	for (ULxItemSlotData* SlotData : AllSlots)
	{
		if (SlotData == nullptr || !SlotData->IsValid())
		{
			continue;
		}

		ULxItemBase* ItemData = SlotData->GetItem();
		if (bFilterByItemType && ItemData->ItemType() != InItemType)
		{
			continue;
		}

		if (bFilterByRarity && ItemData->ItemRarity() != InRarityType)
		{
			continue;
		}

		OutItemSlots.Add(SlotData);
	}
}

ULxEntryEffectDataModule* ULxCharacterDataTransactionComponent::ResolveEntryEffects() const
{
	auto* Data = ResolveDataManagement();
	return Data && GetOwner() && GetOwner()->HasAuthority() ? Data->EntryEffects.Get() : nullptr;
}

void ULxCharacterDataTransactionComponent::RefreshItemEntries(ELxCharacterEntrySource Source, ULxItemBase* UsedItem)
{
	auto* Entries = ResolveEntryEffects();
	if (!Entries) return;
	switch (Source)
	{
	case ELxCharacterEntrySource::Equipment: Entries->RefreshEquipmentEntryPackage(); break;
	case ELxCharacterEntrySource::Profession: Entries->RefreshProfessionEffectPackages(); break;
	case ELxCharacterEntrySource::Buff: Entries->RefreshBuffEntryPackage(); break;
	case ELxCharacterEntrySource::Backpack: Entries->HandleBackpackItemUsed(UsedItem); break;
	default: break;
	}
}

void ULxCharacterDataTransactionComponent::SubmitItemEffects(const FLxEffectPackage& Package)
{
	if (auto* Entries = ResolveEntryEffects()) Entries->ApplyItemEffects(Package);
}

bool ULxCharacterDataTransactionComponent::ReadBuffTiming(ULxBuff* Buff, double& Start, double& End, bool& bMaintained) const
{
	auto* Items = ResolveItems();
	const auto* Info = Items ? Items->BuffModule->FindRuntimeInfo(Buff) : nullptr;
	if (!Info) return false;
	Start = Info->AddedWorldTime;
	End = Info->EndWorldTime;
	bMaintained = Info->bMaintainedBySource;
	return true;
}

void ULxCharacterDataTransactionComponent::UpdateBuffRemaining(ULxBuff* Buff, float Seconds)
{
	auto* Items = ResolveItems();
	if (!Items) return;
	for (auto& Info : Items->BuffModule->m_vBuffRuntimeInfos)
	{
		if (Info.BuffLogic != Buff) continue;
		Info.RemainingDuration = Seconds;
		Buff->SetRemainingDuration(Seconds);
		break;
	}
}

void ULxCharacterDataTransactionComponent::PublishBuffTiming()
{
	if (auto* Items = ResolveItems())
	{
		Items->BuffModule->SyncReplicatedBuffList();
		OnBuffsChanged.Broadcast();
	}
}

TArray<TObjectPtr<ULxItemSlotData>> ULxCharacterDataTransactionComponent::GetEquipmentSlots() const
{
	auto* Items = ResolveItems();
	return Items ? Items->EquipmentModule->GetEquipmentSlots() : TArray<TObjectPtr<ULxItemSlotData>>();
}

TArray<TObjectPtr<ULxItemSlotData>> ULxCharacterDataTransactionComponent::GetAllItems() const
{
	auto* Items = ResolveItems();
	return Items ? Items->BackpackModule->GetAllItems() : TArray<TObjectPtr<ULxItemSlotData>>();
}

void ULxCharacterDataTransactionComponent::BeginSafeItemBatch()
{
	if (auto* Items = ResolveItems()) Items->BeginEquipmentBatch();
}

void ULxCharacterDataTransactionComponent::EndSafeItemBatch()
{
	if (auto* Items = ResolveItems()) Items->EndEquipmentBatch();
}

bool ULxCharacterDataTransactionComponent::OwnsBackpackSlot(const ULxItemSlotData* Slot) const
{
	auto* Items = ResolveItems();
	return Items && Slot && Slot->GetOuter() == Items->BackpackModule.Get();
}

void ULxCharacterDataTransactionComponent::SyncReplicatedBackpackSlots()
{
	if (auto* Items = ResolveItems()) Items->BackpackModule->SyncReplicatedBackpackSlots();
}
