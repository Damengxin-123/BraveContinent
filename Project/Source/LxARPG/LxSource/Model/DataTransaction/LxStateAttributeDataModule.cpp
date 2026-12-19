#include "LxCharacterDataModules.h"
#include "LxCharacterDataManagementComponent.h"

#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Net/UnrealNetwork.h"

void ULxStateAttributeDataModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxStateAttributeDataModule, ElementAbnormalStateTags);
	DOREPLIFETIME(ULxStateAttributeDataModule, LifecycleStateTags);
	DOREPLIFETIME(ULxStateAttributeDataModule, MovementStateTags);
	DOREPLIFETIME(ULxStateAttributeDataModule, CombatStateTags);
}

bool ULxStateAttributeDataModule::GetStateTagsByCategory(const FGameplayTag InStateCategoryTag, FGameplayTagContainer& OutStateTags) const
{
	OutStateTags.Reset();
	if (InStateCategoryTag == LxTag_CharacterState)
	{
		GetAllStateTags(OutStateTags);
		return true;
	}

	const FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	if (StateContainer == nullptr) return false;
	OutStateTags = *StateContainer;
	return true;
}

bool ULxStateAttributeDataModule::SetStateTagsByCategory(const FGameplayTag InStateCategoryTag, const FGameplayTagContainer& InStateTags)
{
	FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	if (StateContainer == nullptr) return false;
	for (const FGameplayTag& StateTag : InStateTags)
	{
		if (!StateTag.IsValid() || !StateTag.MatchesTag(InStateCategoryTag)) return false;
	}
	if (FGameplayTagContainer* DirectTags = DirectStateTags.Find(InStateCategoryTag))
	{
		*DirectTags = InStateTags;
		RefreshMaintainedStateTags(InStateCategoryTag);
		return true;
	}
	*StateContainer = InStateTags;
	NotifyStateTagsChanged(InStateCategoryTag);
	return true;
}

bool ULxStateAttributeDataModule::AddStateTag(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag)
{
	FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	if (StateContainer == nullptr || !InStateTag.IsValid() || !InStateTag.MatchesTag(InStateCategoryTag)) return false;
	if (FGameplayTagContainer* DirectTags = DirectStateTags.Find(InStateCategoryTag))
	{
		const bool bAdded = !DirectTags->HasTagExact(InStateTag);
		DirectTags->AddTag(InStateTag);
		RefreshMaintainedStateTags(InStateCategoryTag);
		return bAdded;
	}
	if (StateContainer->HasTagExact(InStateTag)) return false;
	StateContainer->AddTag(InStateTag);
	NotifyStateTagsChanged(InStateCategoryTag);
	return true;
}

bool ULxStateAttributeDataModule::RemoveStateTag(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag)
{
	FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	if (StateContainer == nullptr) return false;
	if (FGameplayTagContainer* DirectTags = DirectStateTags.Find(InStateCategoryTag))
	{
		const bool bRemoved = DirectTags->RemoveTag(InStateTag);
		RefreshMaintainedStateTags(InStateCategoryTag);
		return bRemoved;
	}
	if (!StateContainer->RemoveTag(InStateTag)) return false;
	NotifyStateTagsChanged(InStateCategoryTag);
	return true;
}

bool ULxStateAttributeDataModule::HasStateTag(const FGameplayTag InStateTag) const
{
	return InStateTag.IsValid() && (ElementAbnormalStateTags.HasTag(InStateTag) || LifecycleStateTags.HasTag(InStateTag)
		|| MovementStateTags.HasTag(InStateTag) || CombatStateTags.HasTag(InStateTag));
}

bool ULxStateAttributeDataModule::HasStateTagInCategory(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag) const
{
	const FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	return StateContainer != nullptr && InStateTag.IsValid() && StateContainer->HasTag(InStateTag);
}

void ULxStateAttributeDataModule::GetAllStateTags(FGameplayTagContainer& OutStateTags) const
{
	OutStateTags.Reset();
	OutStateTags.AppendTags(ElementAbnormalStateTags);
	OutStateTags.AppendTags(LifecycleStateTags);
	OutStateTags.AppendTags(MovementStateTags);
	OutStateTags.AppendTags(CombatStateTags);
}

bool ULxStateAttributeDataModule::ClearStateTagsByCategory(const FGameplayTag InStateCategoryTag)
{
	FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
	if (StateContainer == nullptr || StateContainer->IsEmpty()) return false;
	if (FGameplayTagContainer* DirectTags = DirectStateTags.Find(InStateCategoryTag))
	{
		DirectTags->Reset();
		RefreshMaintainedStateTags(InStateCategoryTag);
		return true;
	}
	StateContainer->Reset();
	NotifyStateTagsChanged(InStateCategoryTag);
	return true;
}

bool ULxStateAttributeDataModule::AddStateTagFromSource(FGameplayTag InStateCategoryTag, FGameplayTag InStateTag, FName SourceKey)
{
	FGameplayTagContainer* Container = FindStateContainer(InStateCategoryTag);
	if (!Container || SourceKey.IsNone() || !InStateTag.IsValid() || !InStateTag.MatchesTag(InStateCategoryTag)) return false;
	if (!DirectStateTags.Contains(InStateCategoryTag)) DirectStateTags.Add(InStateCategoryTag, *Container);
	MaintainedStateTags.FindOrAdd(SourceKey).AddTag(InStateTag);
	RefreshMaintainedStateTags(InStateCategoryTag);
	return true;
}

void ULxStateAttributeDataModule::RemoveStateTagsFromSource(FName SourceKey)
{
	if (MaintainedStateTags.Remove(SourceKey) == 0) return;
	TArray<FGameplayTag> Categories;
	DirectStateTags.GetKeys(Categories);
	for (const FGameplayTag Category : Categories) RefreshMaintainedStateTags(Category);
}

void ULxStateAttributeDataModule::RefreshMaintainedStateTags(FGameplayTag InStateCategoryTag)
{
	FGameplayTagContainer* Container = FindStateContainer(InStateCategoryTag);
	if (!Container) return;
	FGameplayTagContainer Combined = DirectStateTags.FindRef(InStateCategoryTag);
	bool bHasMaintainedTags = false;
	for (const auto& Source : MaintainedStateTags)
		for (const FGameplayTag Tag : Source.Value)
			if (Tag.MatchesTag(InStateCategoryTag)) { Combined.AddTag(Tag); bHasMaintainedTags = true; }
	// 最后一个来源撤回后回归普通状态接口，避免保留失效的基础快照。
	if (!bHasMaintainedTags) DirectStateTags.Remove(InStateCategoryTag);
	if (*Container != Combined)
	{
		*Container = Combined;
		NotifyStateTagsChanged(InStateCategoryTag);
	}
}

FGameplayTagContainer* ULxStateAttributeDataModule::FindStateContainer(const FGameplayTag InStateCategoryTag)
{
	if (InStateCategoryTag == LxTag_CharacterState_ElementAbnormal) return &ElementAbnormalStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Lifecycle) return &LifecycleStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Movement) return &MovementStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Combat) return &CombatStateTags;
	return nullptr;
}

const FGameplayTagContainer* ULxStateAttributeDataModule::FindStateContainer(const FGameplayTag InStateCategoryTag) const
{
	if (InStateCategoryTag == LxTag_CharacterState_ElementAbnormal) return &ElementAbnormalStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Lifecycle) return &LifecycleStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Movement) return &MovementStateTags;
	if (InStateCategoryTag == LxTag_CharacterState_Combat) return &CombatStateTags;
	return nullptr;
}

void ULxStateAttributeDataModule::NotifyStateTagsChanged(const FGameplayTag InStateCategoryTag) const
{
	if (GetManager() != nullptr)
	{
		const FGameplayTagContainer* StateContainer = FindStateContainer(InStateCategoryTag);
		if (StateContainer != nullptr) GetManager()->HandleStateAttributeChanged(InStateCategoryTag, *StateContainer);
	}
}

void ULxStateAttributeDataModule::OnRep_ElementAbnormalStateTags() { NotifyStateTagsChanged(LxTag_CharacterState_ElementAbnormal); }
void ULxStateAttributeDataModule::OnRep_LifecycleStateTags() { NotifyStateTagsChanged(LxTag_CharacterState_Lifecycle); }
void ULxStateAttributeDataModule::OnRep_MovementStateTags() { NotifyStateTagsChanged(LxTag_CharacterState_Movement); }
void ULxStateAttributeDataModule::OnRep_CombatStateTags() { NotifyStateTagsChanged(LxTag_CharacterState_Combat); }
