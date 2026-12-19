#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxCharacterDataModules.h"
#include "LxCharacterItemManagementComponent.h"
#include "LxEntryEffectDataModule.h"

bool ULxCharacterDataTransactionComponent::HasFeature(ELxCharacterFeature Feature) const
{
	// 独立服务按实际挂载查询，子模块按父组件的私有实例查询。
	const AActor* Actor = GetOwner();
	if (!Actor) return false;
	switch (Feature)
	{
	case ELxCharacterFeature::Companion: return IsValid(Actor->FindComponentByClass<ULxCompanionComponent>());
	case ELxCharacterFeature::Rest: return HasFeature(ELxCharacterFeature::Interaction) && HasFeature(ELxCharacterFeature::CombatManagement) && HasFeature(ELxCharacterFeature::MovementManagement) && HasFeature(ELxCharacterFeature::MovementControl);
	case ELxCharacterFeature::Save: return IsValid(Actor->FindComponentByClass<ULxCharacterSaveComponent>());
	case ELxCharacterFeature::Backpack: return ResolveItems() && ResolveItems()->BackpackModule != nullptr;
	case ELxCharacterFeature::Equipment: return ResolveItems() && ResolveItems()->EquipmentModule != nullptr;
	case ELxCharacterFeature::Buff: return ResolveItems() && ResolveItems()->BuffModule != nullptr;
	case ELxCharacterFeature::SkillInventory: return ResolveItems() && ResolveItems()->SkillBackpackModule != nullptr;
	case ELxCharacterFeature::Profession: return ResolveItems() && ResolveItems()->ProfessionModule != nullptr;
	case ELxCharacterFeature::Quest: return ResolveItems() && ResolveItems()->QuestModule != nullptr;
	case ELxCharacterFeature::Manufacturing: return ResolveItems() && ResolveItems()->Manufacturing != nullptr;
	case ELxCharacterFeature::Appearance: return ResolveCombat() && ResolveCombat()->Appearance != nullptr;
	case ELxCharacterFeature::Casting: return ResolveCombat() && ResolveCombat()->Casting != nullptr;
	case ELxCharacterFeature::Aiming: return Actor->IsA<ALxPlayerCharacter>() && ResolveCombat() && ResolveCombat()->AimModule != nullptr;
	default: break;
	}
	const auto* Entry = Features.Find(Feature);
	return Entry && Entry->IsValid();
}

void ULxCharacterDataTransactionComponent::RegisterFeature(ULxCharacterComponentBase& Component)
{
	const ELxCharacterFeature Feature = Component.GetCharacterFeature();
	if (Feature == ELxCharacterFeature::None || Component.GetOwner() != GetOwner())
	{
		return;
	}

	if (Feature == ELxCharacterFeature::MovementManagement && !Component.IsA<ULxCharacterMovementManagementComponent>())
	{
		return;
	}
	auto& Entry = Features.FindOrAdd(Feature);
	if (ensureMsgf(!Entry.IsValid() || Entry.Get() == &Component, TEXT("角色功能重复注册：%s"), *Component.GetName()))
	{
		if (Entry.Get() == &Component) return;
		Entry = &Component;
		RegisterSaveParts(Component);
		if (auto* Manager = Cast<ULxCharacterDataManagementComponent>(&Component))
		{
			Manager->BindAttributes(*this);
		}
		// 仅数据和物品功能重挂时需要重建常驻来源。新增战斗或运动能力不能清空已有的装备技能。
		if (Feature != ELxCharacterFeature::DataManagement && Feature != ELxCharacterFeature::ItemManagement) return;
		auto* Items = ResolveItems();
		auto* Data = ResolveDataManagement();
		if (Items && Items->bModulesReady && Data && Data->bDataInitialized)
		{
			RefreshItemEntries(ELxCharacterEntrySource::Equipment);
			RefreshItemEntries(ELxCharacterEntrySource::Profession);
			RefreshItemEntries(ELxCharacterEntrySource::Buff);
		}
	}
}

void ULxCharacterDataTransactionComponent::UnregisterFeature(ULxCharacterComponentBase& Component)
{
	const ELxCharacterFeature Feature = Component.GetCharacterFeature();
	const auto* Entry = Features.Find(Feature);
	if (Entry && Entry->Get() == &Component)
	{
		if (auto* Manager = Cast<ULxCharacterDataManagementComponent>(&Component))
		{
			Manager->UnbindAttributes(*this);
		}
		// 移除运动能力前先结束由它驱动的动作，防止失去动画通知后永久占用。
		if (Feature == ELxCharacterFeature::MovementControl || Feature == ELxCharacterFeature::MovementManagement || Feature == ELxCharacterFeature::ItemManagement || Feature == ELxCharacterFeature::DataManagement)
			if (GetOwner() && GetOwner()->HasAuthority()) CancelCombatAction();
		UnregisterSaveParts(Component);
		Features.Remove(Feature);
		if (Feature == ELxCharacterFeature::ItemManagement)
		{
			if (auto* Entries = ResolveEntryEffects())
			{
				// 空快照撤回装备、职业和增益的常驻结果，停止失去来源的计时。
				Entries->RefreshEquipmentEntryPackage();
				Entries->RefreshProfessionEffectPackages();
				Entries->RefreshBuffEntryPackage();
			}
		}
	}
}

ULxCharacterDataManagementComponent* ULxCharacterDataTransactionComponent::ResolveDataManagement() const
{
	const auto* Entry = Features.Find(ELxCharacterFeature::DataManagement);
	return Entry ? Cast<ULxCharacterDataManagementComponent>(Entry->Get()) : nullptr;
}

void ULxCharacterDataTransactionComponent::ForwardTypedAttributeSnapshotChanged(const FLxTypedAttributeSnapshot& Snapshot)
{
	OnTypedAttributeSnapshotChanged.Broadcast(Snapshot);
	OnAttributesUpdated.Broadcast(Snapshot);
	OnDataChange.Broadcast();
}

void ULxCharacterDataTransactionComponent::ForwardStateTagsChanged(FGameplayTag CategoryTag, const FGameplayTagContainer& StateTags)
{
	OnStateTagsChanged.Broadcast(CategoryTag, StateTags);
	OnCharacterStateTagsChanged.Broadcast(CategoryTag, StateTags);
	OnDataChange.Broadcast();
}

void ULxCharacterDataTransactionComponent::ForwardLifecycleStateChanged(bool bAlive, FGameplayTag StateTag)
{
	OnLifecycleStateChanged.Broadcast(bAlive, StateTag);
	OnLifeEvent.Broadcast(bAlive, StateTag);
	OnDataChange.Broadcast();
}

void ULxCharacterDataTransactionComponent::GetTypedAttributeSnapshot(FLxTypedAttributeSnapshot& OutAttributeSnapshot) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->GetTypedAttributeSnapshot(OutAttributeSnapshot);
	else OutAttributeSnapshot = {};
}

int32 ULxCharacterDataTransactionComponent::CalculateTotalStrength() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->CalculateTotalStrength() : 0;
}

float ULxCharacterDataTransactionComponent::GetManaOutputPerSecond() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->GetManaOutputPerSecond() : 0.0f;
}

float ULxCharacterDataTransactionComponent::GetManaRecoveryPerSecond() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->GetManaRecoveryPerSecond() : 0.0f;
}

float ULxCharacterDataTransactionComponent::SupplyManaForSkill(float RequestedMana, float MaxOutputMana)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->SupplyManaForSkill(RequestedMana, MaxOutputMana) : 0.0f;
}

bool ULxCharacterDataTransactionComponent::TrySpendSkillMana(float Cost)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->TrySpendSkillMana(Cost) : false;
}

void ULxCharacterDataTransactionComponent::ReceiveAttributeModifierEffects(const FLxEffectSourceContext& SourceContext, ELxEffectPackageApplyPolicy ApplyPolicy, const TArray<FLxAttributeModifierEffect>& Effects)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->ReceiveAttributeModifierEffects(SourceContext, ApplyPolicy, Effects);
}

void ULxCharacterDataTransactionComponent::ReceiveAttributeRecoveryEffects(const TArray<FLxAttributeRecoveryEffect>& Effects)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->ReceiveAttributeRecoveryEffects(Effects);
}

void ULxCharacterDataTransactionComponent::ApplyResourceRecoveryDeltas(const TMap<FGameplayTag, float>& ResourceDeltas)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->ApplyResourceRecoveryDeltas(ResourceDeltas);
}

void ULxCharacterDataTransactionComponent::ApplyCharacterBaseEntryStates()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->ApplyCharacterBaseEntryStates();
}

void ULxCharacterDataTransactionComponent::RefreshCharacterMovementSpeed()
{
	RefreshPhysicalSpeed();
}

void ULxCharacterDataTransactionComponent::StartRecovery()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->StartRecovery();
}

void ULxCharacterDataTransactionComponent::StopRecovery()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->StopRecovery();
}

bool ULxCharacterDataTransactionComponent::IsRecoveryRunning() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->IsRecoveryRunning() : false;
}

void ULxCharacterDataTransactionComponent::SettleRecoveryToCurrentTime()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->SettleRecoveryToCurrentTime();
}

void ULxCharacterDataTransactionComponent::RefreshRecoveryRates()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->RefreshRecoveryRates();
}

bool ULxCharacterDataTransactionComponent::GetScalarAttribute(FGameplayTag AttributeIDTag, FLxScalarAttributeData& OutAttribute) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) return Manager->BaseAttributes->GetScalarAttribute(AttributeIDTag, OutAttribute);
	OutAttribute = {};
	return false;
}

void ULxCharacterDataTransactionComponent::GetAllScalarAttributes(TArray<FLxScalarAttributeData>& OutAttributes) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->GetAllScalarAttributes(OutAttributes);
	else OutAttributes = {};
}

bool ULxCharacterDataTransactionComponent::ModifyScalarAttribute(const FLxScalarAttributeModifier& Modifier)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->ModifyScalarAttribute(Modifier) : false;
}

bool ULxCharacterDataTransactionComponent::GetResourceAttribute(FGameplayTag AttributeIDTag, FLxResourceAttributeData& OutAttribute) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) return Manager->BaseAttributes->GetResourceAttribute(AttributeIDTag, OutAttribute);
	OutAttribute = {};
	return false;
}

void ULxCharacterDataTransactionComponent::GetAllResourceAttributes(TArray<FLxResourceAttributeData>& OutAttributes) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->GetAllResourceAttributes(OutAttributes);
	else OutAttributes = {};
}

bool ULxCharacterDataTransactionComponent::ModifyResourceAttribute(const FLxResourceAttributeModifier& Modifier)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->ModifyResourceAttribute(Modifier) : false;
}

bool ULxCharacterDataTransactionComponent::GetRangeAttribute(FGameplayTag AttributeIDTag, FLxRangeAttributeData& OutAttribute) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) return Manager->BaseAttributes->GetRangeAttribute(AttributeIDTag, OutAttribute);
	OutAttribute = {};
	return false;
}

void ULxCharacterDataTransactionComponent::GetAllRangeAttributes(TArray<FLxRangeAttributeData>& OutAttributes) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->BaseAttributes->GetAllRangeAttributes(OutAttributes);
	else OutAttributes = {};
}

bool ULxCharacterDataTransactionComponent::ModifyRangeAttribute(const FLxRangeAttributeModifier& Modifier)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->BaseAttributes->ModifyRangeAttribute(Modifier) : false;
}

bool ULxCharacterDataTransactionComponent::GetStateTagsByCategory(FGameplayTag StateCategoryTag, FGameplayTagContainer& OutStateTags) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) return Manager->StateAttributes->GetStateTagsByCategory(StateCategoryTag, OutStateTags);
	OutStateTags = {};
	return false;
}

bool ULxCharacterDataTransactionComponent::SetStateTagsByCategory(FGameplayTag StateCategoryTag, const FGameplayTagContainer& StateTags)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->SetStateTagsByCategory(StateCategoryTag, StateTags) : false;
}

bool ULxCharacterDataTransactionComponent::AddStateTag(FGameplayTag StateCategoryTag, FGameplayTag StateTag)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->AddStateTag(StateCategoryTag, StateTag) : false;
}

bool ULxCharacterDataTransactionComponent::RemoveStateTag(FGameplayTag StateCategoryTag, FGameplayTag StateTag)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->RemoveStateTag(StateCategoryTag, StateTag) : false;
}

bool ULxCharacterDataTransactionComponent::HasStateTag(FGameplayTag StateTag) const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->HasStateTag(StateTag) : false;
}

bool ULxCharacterDataTransactionComponent::HasStateTagInCategory(FGameplayTag StateCategoryTag, FGameplayTag StateTag) const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->HasStateTagInCategory(StateCategoryTag, StateTag) : false;
}

void ULxCharacterDataTransactionComponent::GetAllStateTags(FGameplayTagContainer& OutStateTags) const
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->StateAttributes->GetAllStateTags(OutStateTags);
	else OutStateTags = {};
}

bool ULxCharacterDataTransactionComponent::ClearStateTagsByCategory(FGameplayTag StateCategoryTag)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->ClearStateTagsByCategory(StateCategoryTag) : false;
}

bool ULxCharacterDataTransactionComponent::AddStateTagFromSource(FGameplayTag StateCategoryTag, FGameplayTag StateTag, FName SourceKey)
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->StateAttributes->AddStateTagFromSource(StateCategoryTag, StateTag, SourceKey) : false;
}

void ULxCharacterDataTransactionComponent::RemoveStateTagsFromSource(FName SourceKey)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->StateAttributes->RemoveStateTagsFromSource(SourceKey);
}

ELxCharacterFactionRelation ULxCharacterDataTransactionComponent::GetFactionRelation(const FGameplayTagContainer& TargetFactionTags) const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->FactionAttributes->GetFactionRelation(TargetFactionTags) : ELxCharacterFactionRelation::Neutral;
}

ELxCharacterFactionRelation ULxCharacterDataTransactionComponent::GetCharacterFactionRelation(const ALxBaseCharacter* TargetCharacter) const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->FactionAttributes->GetCharacterFactionRelation(TargetCharacter) : ELxCharacterFactionRelation::Neutral;
}

FGameplayTagContainer ULxCharacterDataTransactionComponent::GetFriendlyTags() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->FactionAttributes->GetFriendlyTags() : FGameplayTagContainer();
}

bool ULxCharacterDataTransactionComponent::IsFactionConfigurationEmpty() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->FactionAttributes->IsFactionConfigurationEmpty() : false;
}

void ULxCharacterDataTransactionComponent::SetCharacterFactionData(const FLxCharacterFactionData& CharacterFaction)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->FactionAttributes->SetCharacterFactionData(CharacterFaction);
}

bool ULxCharacterDataTransactionComponent::IsCharacterAlive() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->LifecycleAttributes->IsCharacterAlive() : false;
}

void ULxCharacterDataTransactionComponent::SetCharacterAlive()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->SetCharacterAlive();
}

void ULxCharacterDataTransactionComponent::SetCharacterDead()
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->SetCharacterDead();
}

void ULxCharacterDataTransactionComponent::SetCharacterAliveState(bool bAlive)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->SetCharacterAliveState(bAlive);
}

FGameplayTag ULxCharacterDataTransactionComponent::GetCurrentLifecycleStateTag() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->LifecycleAttributes->GetCurrentLifecycleStateTag() : FGameplayTag();
}

FGameplayTag ULxCharacterDataTransactionComponent::GetAliveStateTag() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->LifecycleAttributes->GetAliveStateTag() : FGameplayTag();
}

FGameplayTag ULxCharacterDataTransactionComponent::GetDeadStateTag() const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->LifecycleAttributes->GetDeadStateTag() : FGameplayTag();
}

void ULxCharacterDataTransactionComponent::SetDeferDeathForAI(bool bDefer)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->SetDeferDeathForAI(bDefer);
}

void ULxCharacterDataTransactionComponent::RecordFatalImpact(const FLxDeathImpact& Impact)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->RecordFatalImpact(Impact);
}

FTransform ULxCharacterDataTransactionComponent::GetPresentationTransform(const FTransform& Current) const
{
	auto* Manager = ResolveDataManagement();
	return Manager ? Manager->LifecycleAttributes->GetPresentationTransform(Current) : Current;
}

void ULxCharacterDataTransactionComponent::ApplyLifecycleState(bool bAlive)
{
	auto* Manager = ResolveDataManagement();
	if (Manager) Manager->LifecycleAttributes->ApplyLifecycleState(bAlive);
}

FLxCharacterFactionData ULxCharacterDataTransactionComponent::GetNativeFaction() const
{
	auto* M = ResolveDataManagement();
	return M ? M->FactionAttributes->CharacterFaction : FLxCharacterFactionData();
}
