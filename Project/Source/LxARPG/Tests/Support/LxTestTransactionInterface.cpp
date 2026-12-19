#if WITH_EDITOR
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

bool ULxCharacterDataTransactionComponent::AddTestItemToBackpack(FGameplayTag InItemIDTag, int32 InItemCount)
{
	if (!InItemIDTag.IsValid() || InItemCount <= 0)
	{
		return false;
	}

	TArray<FLxItemQuote> ItemList;
	ItemList.Add(FLxItemQuote(InItemIDTag, InItemCount));
	return AddTestItemListToBackpack(ItemList);
}

bool ULxCharacterDataTransactionComponent::AddTestItemListToBackpack(const TArray<FLxItemQuote>& InItemList)
{
	return AddItemList(InItemList);
}

bool ULxCharacterDataTransactionComponent::AddTestItemList(const TArray<FLxItemQuote>& InItemList)
{
	if (InItemList.IsEmpty())
	{
		return false;
	}


	TArray<FLxItemQuote> BackpackItemList;
	TArray<FGameplayTag> SkillItemIDTags;
	for (const FLxItemQuote& ItemQuote : InItemList)
	{
		if (!ItemQuote.ItemIDTag.IsValid() || ItemQuote.ItemCount <= 0)
		{
			return false;
		}

		const FLxItemInformationBase* ItemConfig = LxItemConfig::GetItemData(ItemQuote.ItemIDTag);
		if (ItemConfig == nullptr)
		{
			return false;
		}

		if (ItemConfig->ItemType == ELxItemType::Skill)
		{
			SkillItemIDTags.AddUnique(ItemQuote.ItemIDTag);
			continue;
		}

		BackpackItemList.Add(ItemQuote);
	}

	if (!BackpackItemList.IsEmpty() && !CanAddItemList(BackpackItemList))
	{
		return false;
	}

	if (!SkillItemIDTags.IsEmpty() && !AddSkillItemsByTagID(SkillItemIDTags))
	{
		return false;
	}

	return BackpackItemList.IsEmpty() || AddItemList(BackpackItemList);
}

bool ULxCharacterDataTransactionComponent::CanLearnTestProfession(FGameplayTag InProfessionIDTag, FLxProfessionLearnCheckResult& OutCheckResult)
{
	OutCheckResult = FLxProfessionLearnCheckResult();
	return CanLearnProfession(InProfessionIDTag, OutCheckResult);
}

bool ULxCharacterDataTransactionComponent::LearnTestProfession(FGameplayTag InProfessionIDTag)
{
	if (!InProfessionIDTag.IsValid())
	{
		return false;
	}

	return LearnProfession(InProfessionIDTag);
}

void ULxCharacterDataTransactionComponent::AddTestProfessionExperienceByType(ELxProfessionType InProfessionType, float InExperience)
{
	if (InExperience <= 0.f)
	{
		return;
	}

	AddProfessionExperienceByType(InProfessionType, InExperience);
}

bool ULxCharacterDataTransactionComponent::ApplyTestDamageFromAttacker(AActor* InAttackerActor, float& OutFinalDamageValue, AActor*& OutAttackerActor, bool bApplyResult)
{
	OutFinalDamageValue = 0.f;
	OutAttackerActor = nullptr;

	const ALxBaseCharacter* AttackerCharacter = Cast<ALxBaseCharacter>(InAttackerActor);
	if (AttackerCharacter == nullptr)
	{
		return false;
	}

	ULxCharacterDataTransactionComponent* AttackerEffectProcessComponent = AttackerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (AttackerEffectProcessComponent == nullptr)
	{
		return false;
	}

	FLxDamageValue DamageValue;
	DamageValue.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
	DamageValue.SourceAttributeIDTag = LxTag_Attribute_Combat_AttackPower;
	DamageValue.SourceAttributeRatio = 1.f;

	FLxDamageEffect DamageEffect;
	DamageEffect.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
	DamageEffect.DamageValues.Add(DamageValue);

	FLxEffectPackage SourceEffectPackage;
	SourceEffectPackage.SourceContext.SourceType = ELxEffectPackageSource::Other;
	SourceEffectPackage.SourceContext.SourceActor = InAttackerActor;
	SourceEffectPackage.SourceContext.SourceObject = this;
	SourceEffectPackage.TargetActor = GetOwner();
	SourceEffectPackage.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	SourceEffectPackage.DamageEffects.Add(DamageEffect);

	FLxEffectPackage OutgoingDamagePackage;
	if (!AttackerEffectProcessComponent->BuildOutgoingEffectPackage(SourceEffectPackage, GetOwner(), OutgoingDamagePackage))
	{
		return false;
	}

	FLxDamageReceiveResult DamageReceiveResult;
	if (!ReceiveIncomingEffectPackage(OutgoingDamagePackage, DamageReceiveResult, bApplyResult))
	{
		return false;
	}

	OutFinalDamageValue = DamageReceiveResult.GetTotalDamageValue();
	OutAttackerActor = InAttackerActor;
	return true;
}
#endif
