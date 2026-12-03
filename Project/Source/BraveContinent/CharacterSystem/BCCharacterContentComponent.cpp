#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCAttributeSet.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "Character/BCCharacterDefinition.h"

UBCCharacterContentComponent::UBCCharacterContentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Attributes = CreateDefaultSubobject<UBCAttributeSet>(TEXT("Attributes"));
}

void UBCCharacterContentComponent::Initialize(UBCCharacterDefinition* InDefinition)
{
	if (Definition || !InDefinition) return;
	Definition = InDefinition;
	State.BackpackCapacity = FMath::Clamp(Definition->BackpackCapacity, 1, 200);
	Attributes->Initialize(this);
	RebuildDerived({});
	State.Health = GetAttribute(EBCAttribute::MaxHealth);
	State.Mana = GetAttribute(EBCAttribute::MaxMana);
	State.Stamina = GetAttribute(EBCAttribute::MaxStamina);
}

void UBCCharacterContentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OnChanged.Clear();
	Super::EndPlay(EndPlayReason);
}

void UBCCharacterContentComponent::RebuildDerived(const TArray<FBCActiveEffect>& Effects)
{
	if (!Definition) return;
	EffectiveAttributes = {
		{EBCAttribute::MaxHealth, Definition->MaxHealth}, {EBCAttribute::MaxMana, Definition->MaxMana},
		{EBCAttribute::MaxStamina, Definition->MaxStamina}, {EBCAttribute::MaxShield, Definition->MaxShield},
		{EBCAttribute::AttackPower, Definition->AttackPower}, {EBCAttribute::Armor, Definition->Armor},
		{EBCAttribute::MoveSpeedMultiplier, 1.00f}, {EBCAttribute::CriticalChance, 0.00f},
		{EBCAttribute::CriticalMultiplier, 1.50f}, {EBCAttribute::HealthRecovery, 0.00f},
		{EBCAttribute::ManaRecovery, Definition->ManaRecovery}, {EBCAttribute::StaminaRecovery, Definition->StaminaRecovery}};
	EffectiveSkills = State.LearnedSkills;
	EffectiveStates.Reset();
	for (FName StateId : State.PermanentStates) EffectiveStates.Add(StateId);
	Contributions.Reset();
	ProfessionLevels.Reset();
	TMap<const UBCProfessionDefinition*, FBCEffectSource> ProfessionSources;
	for (const FBCProfessionRecord& Record : State.Professions)
	{
		if (!Record.bLearned || !Record.Definition) continue;
		const int32 Level = FMath::Clamp(1 + FMath::FloorToInt(Record.Experience / FMath::Max(1.00f, Record.Definition->ExperiencePerLevel)), 1, Record.Definition->MaxLevel);
		ProfessionLevels.Add(Record.Definition, Level);
		ProfessionSources.Add(Record.Definition, Record.Source);
	}
	// 每个来源独立记录；最终聚合时不对旧结果执行反向减法。
	const auto AddEntries = [this, &ProfessionSources](const TArray<FBCGameplayEntry>& Entries, const FBCEffectSource& Source, float Scale)
	{
		for (FBCGameplayEntry Entry : Entries)
		{
			if (Entry.Type == EBCEntryType::Profession && Entry.Profession)
			{
				const int32 Level = FMath::Clamp(Entry.Count, 1, Entry.Profession->MaxLevel);
				if (Level > ProfessionLevels.FindRef(Entry.Profession))
				{
					ProfessionLevels.Add(Entry.Profession, Level);
					ProfessionSources.Add(Entry.Profession, Source);
				}
				continue;
			}
			if (Entry.Type == EBCEntryType::Attribute) Entry.Magnitude *= Scale;
			FBCAttributeContribution Contribution;
			Contribution.Source = Source;
			Contribution.Entry = Entry;
			Contributions.Add(Contribution);
			if (Entry.Type == EBCEntryType::Skill && Entry.Skill) EffectiveSkills.AddUnique(Entry.Skill);
			if (Entry.Type == EBCEntryType::State && !Entry.StateId.IsNone()) EffectiveStates.Add(Entry.StateId);
		}
	};
	for (const FBCActiveEffect& Effect : Effects) AddEntries(Effect.Package.Entries, Effect.Source, 1.00f);
	for (const FBCItemStack& Item : State.Items)
	{
		if (!Item.Definition || Item.EquippedSlot == EBCEquipmentSlot::None) continue;
		FBCEffectSource Source;
		Source.SourceId = Item.InstanceId;
		Source.Kind = EBCSourceKind::Equipment;
		Source.Name = Item.Definition->Id;
		Source.Instigator = GetOwner();
		AddEntries(Item.Definition->EquippedEntries, Source, 1.00f);
	}
	for (const auto& Pair : ProfessionLevels) AddEntries(Pair.Key->LevelEntries, ProfessionSources.FindRef(Pair.Key), static_cast<float>(Pair.Value));
	for (auto& Pair : EffectiveAttributes)
	{
		float Add = 0.00f, BasePercent = 0.00f, TotalPercent = 0.00f;
		for (const FBCAttributeContribution& Contribution : Contributions)
		{
			const FBCGameplayEntry& Entry = Contribution.Entry;
			if (Entry.Type != EBCEntryType::Attribute || Entry.Attribute != Pair.Key) continue;
			switch (Entry.Modifier)
			{
			case EBCModifier::Add: Add += Entry.Magnitude; break;
			case EBCModifier::BasePercent: BasePercent += Entry.Magnitude; break;
			case EBCModifier::TotalPercent: TotalPercent += Entry.Magnitude; break;
			}
		}
		const float Value = (Pair.Value * (1.00f + BasePercent) + Add) * FMath::Max(0.00f, 1.00f + TotalPercent);
		Pair.Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.00f, 1000000000.00f) : 0.00f;
	}
	EffectiveAttributes[EBCAttribute::MaxHealth] = FMath::Max(1.00f, GetAttribute(EBCAttribute::MaxHealth));
	EffectiveAttributes[EBCAttribute::CriticalChance] = FMath::Clamp(GetAttribute(EBCAttribute::CriticalChance), 0.00f, 1.00f);
	EffectiveAttributes[EBCAttribute::CriticalMultiplier] = FMath::Max(1.00f, GetAttribute(EBCAttribute::CriticalMultiplier));
	State.Health = FMath::Clamp(State.Health, 0.00f, GetAttribute(EBCAttribute::MaxHealth));
	State.Mana = FMath::Clamp(State.Mana, 0.00f, GetAttribute(EBCAttribute::MaxMana));
	State.Stamina = FMath::Clamp(State.Stamina, 0.00f, GetAttribute(EBCAttribute::MaxStamina));
	State.Shield = FMath::Clamp(State.Shield, 0.00f, GetAttribute(EBCAttribute::MaxShield));
}

void UBCCharacterContentComponent::NotifyChanged()
{
	OnChanged.Broadcast();
	OnContentChanged();
}

float UBCCharacterContentComponent::GetAttribute(EBCAttribute Attribute) const { return EffectiveAttributes.FindRef(Attribute); }

float UBCCharacterContentComponent::GetResource(EBCResource Resource) const
{
	switch (Resource)
	{
	case EBCResource::Health: return State.Health;
	case EBCResource::Mana: return State.Mana;
	case EBCResource::Stamina: return State.Stamina;
	case EBCResource::Shield: return State.Shield;
	}
	return 0.00f;
}

TArray<UBCSkillDefinition*> UBCCharacterContentComponent::GetSkills() const
{
	TArray<UBCSkillDefinition*> Result;
	for (UBCSkillDefinition* Skill : EffectiveSkills) if (Skill) Result.Add(Skill);
	return Result;
}

bool UBCCharacterContentComponent::HasSkill(const UBCSkillDefinition* Skill) const
{
	return Skill && EffectiveSkills.Contains(Skill);
}

int32 UBCCharacterContentComponent::GetProfessionLevel(const UBCProfessionDefinition* Profession) const
{
	return ProfessionLevels.FindRef(Profession);
}

int32 UBCCharacterContentComponent::GetItemCount(const UBCItemDefinition* Item, bool bIncludeEquipped) const
{
	int32 Count = 0;
	for (const FBCItemStack& Stack : State.Items)
		if (Stack.Definition == Item && (bIncludeEquipped || Stack.EquippedSlot == EBCEquipmentSlot::None)) Count += Stack.Count;
	return Count;
}

FGuid UBCCharacterContentComponent::GetEquippedInstance(EBCEquipmentSlot Slot) const
{
	if (Slot == EBCEquipmentSlot::None) return FGuid();
	for (const FBCItemStack& Item : State.Items) if (Item.EquippedSlot == Slot) return Item.InstanceId;
	return FGuid();
}

FBCOperationResult UBCCharacterContentComponent::EquipItem(FGuid InstanceId)
{
	FBCGameplayEntry Entry;
	Entry.Type = EBCEntryType::Equip;
	Entry.ItemInstance = InstanceId;
	UBCCharacterEffectComponent* Effects = GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>();
	return Effects ? Effects->ApplyEntry(Entry, Effects->MakeSource(EBCSourceKind::Equipment, TEXT("穿戴"), GetOwner()), EBCApplyPolicy::Instant) : FBCOperationResult();
}

FBCOperationResult UBCCharacterContentComponent::Unequip(EBCEquipmentSlot Slot)
{
	FBCGameplayEntry Entry;
	Entry.Type = EBCEntryType::Unequip;
	Entry.Slot = Slot;
	UBCCharacterEffectComponent* Effects = GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>();
	return Effects ? Effects->ApplyEntry(Entry, Effects->MakeSource(EBCSourceKind::Equipment, TEXT("卸装"), GetOwner()), EBCApplyPolicy::Instant) : FBCOperationResult();
}

FBCOperationResult UBCCharacterContentComponent::UseItem(FGuid InstanceId)
{
	const FBCItemStack* Stack = State.Items.FindByPredicate([InstanceId](const FBCItemStack& Item) { return Item.InstanceId == InstanceId; });
	FBCOperationResult Failure;
	Failure.Message = FText::FromString(TEXT("物品不存在、已穿戴或没有使用效果。"));
	if (!Stack || !Stack->Definition || Stack->EquippedSlot != EBCEquipmentSlot::None || Stack->Definition->UseEntries.IsEmpty()) return Failure;
	FBCEffectPackage Package;
	Package.Policy = EBCApplyPolicy::Instant;
	FBCGameplayEntry Consume;
	Consume.Type = EBCEntryType::Item;
	Consume.Item = Stack->Definition;
	Consume.ItemInstance = InstanceId;
	Consume.Count = -1;
	Package.Entries.Add(Consume);
	Package.Entries.Append(Stack->Definition->UseEntries);
	UBCCharacterEffectComponent* Effects = GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>();
	return Effects ? Effects->ApplyPackage(Package, Effects->MakeSource(EBCSourceKind::Other, TEXT("使用物品"), GetOwner())) : Failure;
}

TArray<FBCAttributeContribution> UBCCharacterContentComponent::GetAttributeContributions(EBCAttribute Attribute) const
{
	return Contributions.FilterByPredicate([Attribute](const FBCAttributeContribution& Entry)
		{ return Entry.Entry.Type == EBCEntryType::Attribute && Entry.Entry.Attribute == Attribute; });
}

FText UBCCharacterContentComponent::Describe() const
{
	FString Text = FString::Printf(TEXT("攻击 %.2f  护甲 %.2f  护盾 %.2f\n背包 %d / %d 格"),
		GetAttribute(EBCAttribute::AttackPower), GetAttribute(EBCAttribute::Armor), State.Shield,
		State.Items.FilterByPredicate([](const FBCItemStack& Item) { return Item.EquippedSlot == EBCEquipmentSlot::None; }).Num(), State.BackpackCapacity);
	for (const FBCItemStack& Item : State.Items)
		if (Item.Definition) Text += FString::Printf(TEXT("\n%s%s × %d"), Item.EquippedSlot == EBCEquipmentSlot::None ? TEXT("") : TEXT("[装备] "), *Item.Definition->DisplayName.ToString(), Item.Count);
	Text += TEXT("\n技能：");
	for (const UBCSkillDefinition* Skill : EffectiveSkills) if (Skill) Text += Skill->DisplayName.ToString() + TEXT(" ");
	Text += TEXT("\n职业：");
	for (const auto& Pair : ProfessionLevels) Text += FString::Printf(TEXT("%s %d级 "), *Pair.Key->DisplayName.ToString(), Pair.Value);
	Text += TEXT("\n增益：");
	const UBCCharacterEffectComponent* Effects = GetOwner()->FindComponentByClass<UBCCharacterEffectComponent>();
	for (const FBCBuffRecord& Buff : State.Buffs)
		if (Buff.Definition && Effects)
		{
			const float Remaining = Effects->GetRemainingSeconds(Buff.EffectHandle);
			Text += Buff.Definition->DisplayName.ToString() + (Remaining < 0.00f ? TEXT(" 常驻 ") : FString::Printf(TEXT(" %.2f秒 "), Remaining));
		}
	return FText::FromString(Text);
}
