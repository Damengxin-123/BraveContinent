#include "LxCharacterDataModules.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxCharacterDataManagementComponent.h"

#include "LxARPG/LxSource/Model/Attribute/DataType/LxCharacterBaseAttributeConfig.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxEntryEffectDataModule.h"
#include "LxDataResourceRecoveryModule.h"
#include "Net/UnrealNetwork.h"

UWorld* ULxCharacterDataModule::GetWorld() const
{
	const auto* Manager = GetManager();
	return Manager ? Manager->GetWorld() : nullptr;
}

ULxCharacterDataManagementComponent* ULxCharacterDataModule::GetManager() const
{
	return Cast<ULxCharacterDataManagementComponent>(GetOuter());
}

AActor* ULxCharacterDataModule::GetOwner() const
{
	const auto* Manager = GetManager();
	return Manager ? Manager->GetOwner() : nullptr;
}

ALxBaseCharacter* ULxCharacterDataModule::GetCharacterOwner() const
{
	return Cast<ALxBaseCharacter>(GetOwner());
}

namespace
{

	/** 百分比属性换算为强度时，每1%对应的比例倍数。 */
	constexpr double DataModulePercentageUnitsPerRatio = 100.0;

	/** 将资源速率的显示属性标签解析为唯一资源字段，允许普通词条直接选择该显示属性。 */
	bool DataModuleResolveResourceRateAttribute(const FGameplayTag InAttributeTag, FGameplayTag& OutResourceTag,
		ELxAttributeModifierTarget& OutResourceField)
	{
		FString ResourceTagName = InAttributeTag.ToString();
		if (ResourceTagName.RemoveFromEnd(TEXT(".每秒恢复")))
		{
			OutResourceField = ELxAttributeModifierTarget::ToRecoveryPerSecond;
		}
		else if (ResourceTagName.RemoveFromEnd(TEXT(".每秒输出")))
		{
			OutResourceField = ELxAttributeModifierTarget::ToOutputPerSecond;
		}
		else
		{
			return false;
		}
		OutResourceTag = FGameplayTag::RequestGameplayTag(FName(*ResourceTagName), false);
		return OutResourceTag.IsValid();
	}

	/** 将属性值四舍五入到最小细分单位后，再乘以换算指数得到整数强度。 */
	int64 ConvertAttributeUnitsToStrength(const double InAttributeUnits, const int32 InConversionIndex)
	{
		return FMath::RoundToInt64(InAttributeUnits) * static_cast<int64>(InConversionIndex);
	}

	/** 按词条修改方式更新指定数值。 */
	void DataModuleApplyOperation(float& InOutValue, const ELxAttributeModifierOperation InOperation, const float InModifierValue)
	{
		switch (InOperation)
		{
		case ELxAttributeModifierOperation::AddValue: InOutValue += InModifierValue; break;
		case ELxAttributeModifierOperation::AddBasePercent:
		case ELxAttributeModifierOperation::AddTotalPercent: InOutValue += InOutValue * InModifierValue * 0.01f; break;
		case ELxAttributeModifierOperation::UseMaximumValue: InOutValue = FMath::Max(InOutValue, InModifierValue); break;
		case ELxAttributeModifierOperation::UseMinimumValue: InOutValue = FMath::Min(InOutValue, InModifierValue); break;
		}
	}

}

ULxBaseAttributeDataModule::ULxBaseAttributeDataModule()
{
	ResourceRecoveryModule = CreateDefaultSubobject<ULxDataResourceRecoveryModule>(TEXT("资源恢复模块"));
}

void ULxBaseAttributeDataModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxBaseAttributeDataModule, ReplicatedTypedAttributeSnapshot);
	DOREPLIFETIME(ULxBaseAttributeDataModule, CharacterBaseEntries);
}

bool ULxBaseAttributeDataModule::IsCharacterAlive() const
{
	return GetManager() && GetManager()->IsAlive();
}

void ULxBaseAttributeDataModule::InitializeAttributes()
{
	// 客户端可能在开始游戏前已收到首帧快照，不能再用默认值覆盖它。
	if (!RuntimeAttributeSet)
	{
		InitializeRuntimeAttributeSet();
		InitializeAttributeTable();
	}
	ResourceRecoveryModule->InitializeModule(this);
	BroadcastAttributeTableChanged();
}

void ULxBaseAttributeDataModule::InitializeRuntimeAttributeSet()
{
	AttributeConfigurationTemplate = nullptr;
	RuntimeAttributeSet = nullptr;
	const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	AttributeConfigurationTemplate = NewObject<ULxCharacterBaseAttributeSet>(this);

	FLxCharacterBaseAttributeConfig AttributeConfig;
	if (OwnerCharacter != nullptr
		&& ULxCharacterBaseAttributeConfigFunctionLibrary::GetCharacterBaseAttributeConfig(
			OwnerCharacter->GetCharacterIDTag(), AttributeConfig))
	{
		if (const auto* Monster = Cast<ALxAICharacter>(OwnerCharacter))
			Monster->GetFieldEncounter().ApplyAttributes(AttributeConfig);
		AttributeConfigurationTemplate->ApplyBaseAttributeConfig(AttributeConfig);
		if (OwnerCharacter->HasAuthority())
			InitializeCharacterBaseEntries(AttributeConfig, OwnerCharacter->GetCharacterRace());
	}
	else if (OwnerCharacter)
	{
		UE_LOG(LogTemp, Warning, TEXT("角色属性初始化未找到配置，角色=%s，角色ID=%s，将使用原生默认属性。"),
			*GetNameSafe(OwnerCharacter),
			OwnerCharacter != nullptr ? *OwnerCharacter->GetCharacterIDTag().ToString() : TEXT("无效角色"));
	}

	ResetRuntimeAttributeSetFromConfiguration();
}

void ULxBaseAttributeDataModule::InitializeAttributeTable()
{
	AttributeModifierEffectCache.Reset();
	RuntimeResourceValues.Reset();
	ResetRuntimeAttributeSetFromConfiguration();
	NormalizeTypedAttributeValues();
	ApplyCharacterBaseEntryModifiers();
	FillRuntimeResourceValuesToLimit();
	CacheRuntimeResourceValues();
}

void ULxBaseAttributeDataModule::ResetRuntimeAttributeSetFromConfiguration()
{
	AttributesBeforeCharacterEntries.Reset();
	RuntimeAttributeSet = AttributeConfigurationTemplate != nullptr
		? DuplicateObject<ULxCharacterBaseAttributeSet>(AttributeConfigurationTemplate, this)
		: NewObject<ULxCharacterBaseAttributeSet>(this);
}

void ULxBaseAttributeDataModule::InitializeCharacterBaseEntries(const FLxCharacterBaseAttributeConfig& Config, ELxCharacterRaceType Race)
{
	CharacterBaseEntries = Config.BaseEntries;
	if (Race != ELxCharacterRaceType::None)
	{
		for (const FLxRaceBaseEntryConfig& RaceConfig : Config.RaceBaseEntries)
			if (RaceConfig.Race == Race) CharacterBaseEntries.Append(RaceConfig.Entries);
	}

	GetManager()->EntryEffects->BuildBaseEntries(CharacterBaseEntries, Config.CharacterTag, CharacterBaseEntryEffects);
}

void ULxBaseAttributeDataModule::ApplyCharacterBaseEntryStates()
{
	ALxBaseCharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || CharacterBaseEntryEffects.StateChangeEffects.IsEmpty()) return;
	GetManager()->ApplyBaseStates(CharacterBaseEntryEffects.StateChangeEffects);
}

void ULxBaseAttributeDataModule::ApplyCharacterBaseEntryModifiers()
{
	if (CharacterBaseEntryEffects.AttributeModifierEffects.IsEmpty()) return;
	GetTypedAttributeSnapshot(AttributesBeforeCharacterEntries.Emplace());

	TArray<FLxAttributeModifierEffect> ResolvedEffects;
	for (const FLxAttributeModifierEffect& Effect : CharacterBaseEntryEffects.AttributeModifierEffects)
	{
		float Value;
		if (!ResolveModifierValue(Effect, Value)) continue;
		FLxAttributeModifierEffect& Resolved = ResolvedEffects.Add_GetRef(Effect);
		Resolved.SourceAttributeIDTag = FGameplayTag();
		Resolved.ModifierValue = Value;
	}
	for (const FLxAttributeModifierEffect& Effect : ResolvedEffects)
		ApplyModifierEffect(Effect, false);
	NormalizeTypedAttributeValues();
}

void ULxBaseAttributeDataModule::RestoreAttributesBeforeCharacterEntries()
{
	if (!AttributesBeforeCharacterEntries.IsSet() || !RuntimeAttributeSet) return;
	CacheRuntimeResourceValues();
	const FLxTypedAttributeSnapshot& Snapshot = AttributesBeforeCharacterEntries.GetValue();
	RuntimeAttributeSet->ApplyTypedSnapshots(Snapshot.ScalarAttributes, Snapshot.ResourceAttributes, Snapshot.RangeAttributes);
	RestoreRuntimeResourceValues();
	AttributesBeforeCharacterEntries.Reset();
}

void ULxBaseAttributeDataModule::ReceiveAttributeModifierEffects(const FLxEffectSourceContext& InSourceContext, const ELxEffectPackageApplyPolicy InApplyPolicy, const TArray<FLxAttributeModifierEffect>& InEffectList)
{
	if (ResourceRecoveryModule) ResourceRecoveryModule->SettleRecoveryToCurrentTime();
	if (RuntimeAttributeSet == nullptr) InitializeRuntimeAttributeSet();
	if (InApplyPolicy == ELxEffectPackageApplyPolicy::Instant)
	{
		RestoreAttributesBeforeCharacterEntries();
		for (const FLxAttributeModifierEffect& Effect : InEffectList)
		{
			if (!Effect.SourceAttributeIDTag.IsValid()) ApplyModifierEffect(Effect);
		}
		for (const FLxAttributeModifierEffect& Effect : InEffectList)
		{
			if (Effect.SourceAttributeIDTag.IsValid()) ApplyModifierEffect(Effect);
		}
		NormalizeTypedAttributeValues(CharacterBaseEntryEffects.AttributeModifierEffects.IsEmpty());
		ApplyCharacterBaseEntryModifiers();
		CacheRuntimeResourceValues();
		BroadcastAttributeTableChanged();
		return;
	}

	FName SourceKey = InSourceContext.MakeSourceKey();
	if (SourceKey.IsNone()) SourceKey = TEXT("DefaultAttributeModifierEffectSource");
	// 纯周期来源不占用属性缓存。只有之前确实贡献过常驻修正时，清空才触发重算。
	if (InEffectList.IsEmpty())
	{
		if (InApplyPolicy != ELxEffectPackageApplyPolicy::ReplaceSameSource || !AttributeModifierEffectCache.Remove(SourceKey)) return;
	}
	else if (InApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource)
	{
		AttributeModifierEffectCache.Add(SourceKey, InEffectList);
	}
	else
	{
		AttributeModifierEffectCache.FindOrAdd(SourceKey).Append(InEffectList);
	}
	RefreshCharacterAttributesByCachedEntries();
	BroadcastAttributeTableChanged();
}

void ULxBaseAttributeDataModule::ReceiveAttributeRecoveryEffects(const TArray<FLxAttributeRecoveryEffect>& InEffectList)
{
	if (ResourceRecoveryModule) ResourceRecoveryModule->SettleRecoveryToCurrentTime();
	if (RuntimeAttributeSet == nullptr) InitializeRuntimeAttributeSet();
	for (const FLxAttributeRecoveryEffect& Effect : InEffectList) ApplyRecoveryEffect(Effect);
	NormalizeTypedAttributeValues();
	CacheRuntimeResourceValues();
	BroadcastAttributeTableChanged();
}

void ULxBaseAttributeDataModule::ApplyResourceRecoveryDeltas(const TMap<FGameplayTag, float>& InResourceDeltas)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !RuntimeAttributeSet || !IsCharacterAlive()) return;
	TArray<FLxResourceAttributeData> ChangedResources;
	for (const TPair<FGameplayTag, float>& ResourceDelta : InResourceDeltas)
	{
		if (!FMath::IsFinite(ResourceDelta.Value) || ResourceDelta.Value <= 0.f) continue;
		FLxResourceAttributeData* Resource = RuntimeAttributeSet->FindMutableResourceAttribute(ResourceDelta.Key);
		if (!Resource || Resource->Value >= Resource->ValueLimit) continue;
		const float PreviousValue = Resource->Value;
		Resource->Value += ResourceDelta.Value;
		Resource->NormalizeValues();
		if (Resource->Value != PreviousValue)
		{
			RuntimeResourceValues.Add(ResourceDelta.Key, Resource->Value);
			ChangedResources.Add(*Resource);
		}
	}
	if (!ChangedResources.IsEmpty()) BroadcastResourceValuesChanged(ChangedResources);
}

float ULxBaseAttributeDataModule::SupplyManaForSkill(const float RequestedMana, const float MaxOutputMana)
{
	return ApplySkillManaCost(RequestedMana, MaxOutputMana, false);
}

bool ULxBaseAttributeDataModule::TrySpendSkillMana(float Cost)
{
	return ApplySkillManaCost(Cost, Cost, true) > 0.00f;
}

float ULxBaseAttributeDataModule::ApplySkillManaCost(const float RequestedMana, const float MaxOutputMana,
	const bool bRequireFullCost)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsCharacterAlive()
		|| !FMath::IsFinite(RequestedMana) || !FMath::IsFinite(MaxOutputMana)
		|| RequestedMana <= 0.f || MaxOutputMana <= 0.f)
	{
		return 0.f;
	}
	if (ResourceRecoveryModule) ResourceRecoveryModule->SettleRecoveryToCurrentTime();
	// 结算可能广播状态变化，取得最新运行时资源并重新确认角色存活。
	if (!RuntimeAttributeSet || !IsCharacterAlive()) return 0.f;
	FLxResourceAttributeData* Mana = RuntimeAttributeSet->FindMutableResourceAttribute(LxTag_Attribute_Resource_Mana);
	if (!Mana) return 0.f;
	const double AvailableMana = FMath::Min3(static_cast<double>(Mana->Value),
		static_cast<double>(RequestedMana), static_cast<double>(MaxOutputMana));
	// 只能供给已经实际拥有的百分位，禁止四舍五入造成超出请求或本片输出预算。
	const float SuppliedMana = bRequireFullCost
		? (FMath::RoundToDouble(AvailableMana * 100.0) == FMath::RoundToDouble(RequestedMana * 100.0) ? RequestedMana : 0.00f)
		: static_cast<float>(FMath::FloorToDouble(AvailableMana * 100.0 + 0.0001) / 100.0);
	if (SuppliedMana <= 0.00f) return 0.00f;
	Mana->Value -= SuppliedMana;
	Mana->NormalizeValues();
	RuntimeResourceValues.Add(Mana->AttributeIDTag, Mana->Value);
	// 扣魔只广播增量快照，不会经过整表刷新，须主动唤醒原先满值的恢复对象。
	if (ResourceRecoveryModule) ResourceRecoveryModule->NotifySpent(Mana->AttributeIDTag);
	const TArray<FLxResourceAttributeData> ChangedResources = {*Mana};
	BroadcastResourceValuesChanged(ChangedResources);
	return SuppliedMana;
}

float ULxBaseAttributeDataModule::GetManaOutputPerSecond() const
{
	FLxResourceAttributeData Mana;
	if (!RuntimeAttributeSet || !RuntimeAttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana)) return 0.f;
	const float GemBonus = GetManager() ? GetManager()->GetManaGemBonus() : 0.0f;
	return Mana.OutputPerSecond * (1.f + GemBonus);
}

float ULxBaseAttributeDataModule::GetManaRecoveryPerSecond() const
{
	FLxResourceAttributeData Mana;
	return RuntimeAttributeSet && RuntimeAttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana)
		? Mana.RecoveryPerSecond : 0.f;
}

void ULxBaseAttributeDataModule::RefreshCharacterAttributesByCachedEntries()
{
	CacheRuntimeResourceValues();
	ResetRuntimeAttributeSetFromConfiguration();
	for (const TPair<FName, TArray<FLxAttributeModifierEffect>>& EffectCachePair : AttributeModifierEffectCache)
	{
		for (const FLxAttributeModifierEffect& Effect : EffectCachePair.Value)
		{
			if (!Effect.SourceAttributeIDTag.IsValid()) ApplyModifierEffect(Effect);
		}
	}
	for (const TPair<FName, TArray<FLxAttributeModifierEffect>>& EffectCachePair : AttributeModifierEffectCache)
	{
		for (const FLxAttributeModifierEffect& Effect : EffectCachePair.Value)
		{
			if (Effect.SourceAttributeIDTag.IsValid()) ApplyModifierEffect(Effect);
		}
	}
	RestoreRuntimeResourceValues();
	NormalizeTypedAttributeValues(CharacterBaseEntryEffects.AttributeModifierEffects.IsEmpty());
	ApplyCharacterBaseEntryModifiers();
	CacheRuntimeResourceValues();
}

bool ULxBaseAttributeDataModule::ResolveModifierValue(const FLxAttributeModifierEffect& Effect, float& OutValue) const
{
	OutValue = Effect.ModifierValue;
	if (Effect.SourceAttributeIDTag.IsValid())
	{
		float SourceValue = 0.00f;
		if (Effect.SourceAttributeIDTag == Effect.AttributeIDTag
			|| !TryGetAttributeFieldValue(Effect.SourceAttributeIDTag, Effect.SourceAttributeTarget, SourceValue)) return false;
		if (Effect.SourceAttributeStep > 0.00f)
			SourceValue = FMath::TruncToFloat(SourceValue / Effect.SourceAttributeStep);
		OutValue += SourceValue * Effect.SourceAttributeRatio;
	}
	return FMath::IsFinite(OutValue);
}

void ULxBaseAttributeDataModule::ApplyModifierEffect(const FLxAttributeModifierEffect& InEffect, bool bAllowCurrentResource)
{
	if (RuntimeAttributeSet == nullptr) return;
	FGameplayTag ResourceTag;
	ELxAttributeModifierTarget ResourceField = ELxAttributeModifierTarget::ToValue;
	if (DataModuleResolveResourceRateAttribute(InEffect.AttributeIDTag, ResourceTag, ResourceField))
	{
		FLxAttributeModifierEffect ResourceEffect = InEffect;
		ResourceEffect.AttributeIDTag = ResourceTag;
		ResourceEffect.ModifierTarget = ResourceField;
		ApplyModifierEffect(ResourceEffect, bAllowCurrentResource);
		return;
	}
	float EffectiveModifierValue;
	if (!ResolveModifierValue(InEffect, EffectiveModifierValue)) return;

	TArray<FGameplayTag> TargetAttributeIDs;
	auto CollectTarget = [&InEffect, &TargetAttributeIDs](const auto& Attribute)
	{
		if (AttributeMatchesEffect(Attribute, InEffect.AttributeIDTag, InEffect.TargetBusinessCategories))
		{
			TargetAttributeIDs.AddUnique(Attribute.AttributeIDTag);
		}
	};
	TArray<FLxScalarAttributeData> Scalar; RuntimeAttributeSet->GetAllScalarAttributes(Scalar); for (const auto& A : Scalar) CollectTarget(A);
	TArray<FLxResourceAttributeData> Resource; RuntimeAttributeSet->GetAllResourceAttributes(Resource); for (const auto& A : Resource) CollectTarget(A);
	TArray<FLxRangeAttributeData> Range; RuntimeAttributeSet->GetAllRangeAttributes(Range); for (const auto& A : Range) CollectTarget(A);

	for (const FGameplayTag AttributeIDTag : TargetAttributeIDs)
	{
		if (FLxScalarAttributeData* A = RuntimeAttributeSet->FindMutableScalarAttribute(AttributeIDTag)) { if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue) DataModuleApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue); continue; }
		if (FLxResourceAttributeData* A = RuntimeAttributeSet->FindMutableResourceAttribute(AttributeIDTag))
		{
			// 常驻末层修正资源上限和速率；当前余额由资源恢复或承伤流程维护。
			if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue && bAllowCurrentResource) DataModuleApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValueLimit) DataModuleApplyOperation(A->ValueLimit, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToRecoveryPerSecond) DataModuleApplyOperation(A->RecoveryPerSecond, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToOutputPerSecond) DataModuleApplyOperation(A->OutputPerSecond, InEffect.ModifierOperation, EffectiveModifierValue);
			continue;
		}
		if (FLxRangeAttributeData* A = RuntimeAttributeSet->FindMutableRangeAttribute(AttributeIDTag))
		{
			if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue) DataModuleApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToUpwardFloatingRatio) DataModuleApplyOperation(A->UpwardFloatingRatio, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToDownwardFloatingRatio) DataModuleApplyOperation(A->DownwardFloatingRatio, InEffect.ModifierOperation, EffectiveModifierValue);
		}
	}
}

void ULxBaseAttributeDataModule::ApplyRecoveryEffect(const FLxAttributeRecoveryEffect& InEffect)
{
	if (RuntimeAttributeSet == nullptr) return;
	TArray<FLxResourceAttributeData> Resources;
	RuntimeAttributeSet->GetAllResourceAttributes(Resources);
	for (const FLxResourceAttributeData& Resource : Resources)
	{
		if (!AttributeMatchesEffect(Resource, InEffect.AttributeIDTag, InEffect.TargetBusinessCategories)) continue;
		FLxResourceAttributeData* MutableResource = RuntimeAttributeSet->FindMutableResourceAttribute(Resource.AttributeIDTag);
		if (MutableResource == nullptr) continue;
		if (InEffect.RecoveryOperation == ELxAttributeModifierOperation::AddBasePercent || InEffect.RecoveryOperation == ELxAttributeModifierOperation::AddTotalPercent)
			MutableResource->Value += MutableResource->ValueLimit * InEffect.RecoveryValue * 0.01f;
		else DataModuleApplyOperation(MutableResource->Value, InEffect.RecoveryOperation, InEffect.RecoveryValue);
	}
}

bool ULxBaseAttributeDataModule::TryGetAttributeFieldValue(const FGameplayTag InAttributeIDTag,
	const ELxAttributeModifierTarget InAttributeTarget, float& OutAttributeValue) const
{
	OutAttributeValue = 0.f;
	if (RuntimeAttributeSet == nullptr || !InAttributeIDTag.IsValid()) return false;
	FGameplayTag ResourceTag;
	ELxAttributeModifierTarget ResourceField = ELxAttributeModifierTarget::ToValue;
	if (DataModuleResolveResourceRateAttribute(InAttributeIDTag, ResourceTag, ResourceField))
	{
		return TryGetAttributeFieldValue(ResourceTag, ResourceField, OutAttributeValue);
	}

	FLxScalarAttributeData ScalarAttribute;
	if (RuntimeAttributeSet->GetScalarAttribute(InAttributeIDTag, ScalarAttribute))
	{
		if (InAttributeTarget != ELxAttributeModifierTarget::ToValue) return false;
		OutAttributeValue = ScalarAttribute.Value;
		return true;
	}

	FLxResourceAttributeData ResourceAttribute;
	if (RuntimeAttributeSet->GetResourceAttribute(InAttributeIDTag, ResourceAttribute))
	{
		if (InAttributeTarget == ELxAttributeModifierTarget::ToValue) OutAttributeValue = ResourceAttribute.Value;
		else if (InAttributeTarget == ELxAttributeModifierTarget::ToValueLimit) OutAttributeValue = ResourceAttribute.ValueLimit;
		else if (InAttributeTarget == ELxAttributeModifierTarget::ToRecoveryPerSecond) OutAttributeValue = ResourceAttribute.RecoveryPerSecond;
		else if (InAttributeTarget == ELxAttributeModifierTarget::ToOutputPerSecond) OutAttributeValue = ResourceAttribute.OutputPerSecond;
		else return false;
		return true;
	}

	FLxRangeAttributeData RangeAttribute;
	if (RuntimeAttributeSet->GetRangeAttribute(InAttributeIDTag, RangeAttribute))
	{
		if (InAttributeTarget == ELxAttributeModifierTarget::ToValue) OutAttributeValue = RangeAttribute.Value;
		else if (InAttributeTarget == ELxAttributeModifierTarget::ToUpwardFloatingRatio) OutAttributeValue = RangeAttribute.UpwardFloatingRatio;
		else if (InAttributeTarget == ELxAttributeModifierTarget::ToDownwardFloatingRatio) OutAttributeValue = RangeAttribute.DownwardFloatingRatio;
		else return false;
		return true;
	}

	return false;
}

void ULxBaseAttributeDataModule::CacheRuntimeResourceValues()
{
	RuntimeResourceValues.Reset();
	if (RuntimeAttributeSet == nullptr) return;
	TArray<FLxResourceAttributeData> Resources; RuntimeAttributeSet->GetAllResourceAttributes(Resources);
	for (const FLxResourceAttributeData& Resource : Resources) RuntimeResourceValues.Add(Resource.AttributeIDTag, Resource.Value);
}

void ULxBaseAttributeDataModule::RestoreRuntimeResourceValues()
{
	if (RuntimeAttributeSet == nullptr) return;
	for (const TPair<FGameplayTag, float>& ResourcePair : RuntimeResourceValues)
	{
		if (FLxResourceAttributeData* Resource = RuntimeAttributeSet->FindMutableResourceAttribute(ResourcePair.Key)) Resource->Value = ResourcePair.Value;
	}
}

void ULxBaseAttributeDataModule::FillRuntimeResourceValuesToLimit()
{
	if (RuntimeAttributeSet == nullptr) return;

	TArray<FLxResourceAttributeData> Resources;
	RuntimeAttributeSet->GetAllResourceAttributes(Resources);
	for (const FLxResourceAttributeData& ResourceData : Resources)
	{
		if (FLxResourceAttributeData* Resource = RuntimeAttributeSet->FindMutableResourceAttribute(ResourceData.AttributeIDTag))
		{
			Resource->Value = Resource->ValueLimit;
		}
	}
}

void ULxBaseAttributeDataModule::NormalizeTypedAttributeValues(bool bClampCurrentResources)
{
	if (RuntimeAttributeSet == nullptr) return;
	TArray<FLxResourceAttributeData> Resources;
	RuntimeAttributeSet->GetAllResourceAttributes(Resources);
	for (const FLxResourceAttributeData& Data : Resources)
	{
		if (FLxResourceAttributeData* Resource = RuntimeAttributeSet->FindMutableResourceAttribute(Data.AttributeIDTag))
		{
			const float CurrentValue = Resource->Value;
			Resource->NormalizeValues();
			// 有末层词条时，当前资源应由最终上限裁剪，避免装备重算截掉仍可保留的生命或魔力。
			if (!bClampCurrentResources) Resource->Value = CurrentValue;
		}
	}
	TArray<FLxScalarAttributeData> Scalar; RuntimeAttributeSet->GetAllScalarAttributes(Scalar); for (const auto& Data : Scalar) if (auto* A = RuntimeAttributeSet->FindMutableScalarAttribute(Data.AttributeIDTag)) A->Value = A->ScalarRule.NormalizeValue(A->Value);
}

void ULxBaseAttributeDataModule::RefreshCharacterMovementSpeed() const
{
	if (auto* T = GetTransaction()) T->RefreshCharacterMovementSpeed();
}

bool ULxBaseAttributeDataModule::AttributeMatchesEffect(const FLxCharacterAttributeCommonData& InAttributeData,
	const FGameplayTag InAttributeIDTag, const TArray<ELxCharacterAttributeBusinessCategory>& InTargetBusinessCategories)
{
	const bool bHasID = InAttributeIDTag.IsValid();
	const bool bHasBusinessCategories = !InTargetBusinessCategories.IsEmpty();
	if (!bHasID && !bHasBusinessCategories) return false;
	if (bHasID && InAttributeData.AttributeIDTag != InAttributeIDTag) return false;
	return !bHasBusinessCategories || InTargetBusinessCategories.Contains(InAttributeData.BusinessCategory);
}

void ULxBaseAttributeDataModule::GetTypedAttributeSnapshot(FLxTypedAttributeSnapshot& OutAttributeSnapshot) const
{
	OutAttributeSnapshot = FLxTypedAttributeSnapshot();
	if (RuntimeAttributeSet == nullptr) return;
	RuntimeAttributeSet->GetAllScalarAttributes(OutAttributeSnapshot.ScalarAttributes);
	RuntimeAttributeSet->GetAllResourceAttributes(OutAttributeSnapshot.ResourceAttributes);
	RuntimeAttributeSet->GetAllRangeAttributes(OutAttributeSnapshot.RangeAttributes);
}

int32 ULxBaseAttributeDataModule::CalculateTotalStrength() const
{
	if (RuntimeAttributeSet == nullptr)
	{
		return 0;
	}

	FLxTypedAttributeSnapshot AttributeSnapshot;
	GetTypedAttributeSnapshot(AttributeSnapshot);

	int64 TotalStrength = 0;
	for (const FLxScalarAttributeData& AttributeData : AttributeSnapshot.ScalarAttributes)
	{
		const double AttributeUnits = AttributeData.ScalarRule.DisplayFormat == ELxScalarAttributeDisplayFormat::Percentage
			? static_cast<double>(AttributeData.Value) * DataModulePercentageUnitsPerRatio
			: static_cast<double>(AttributeData.Value);
		TotalStrength += ConvertAttributeUnitsToStrength(AttributeUnits, AttributeData.StrengthConversionIndex);
	}
	for (const FLxResourceAttributeData& AttributeData : AttributeSnapshot.ResourceAttributes)
	{
		TotalStrength += ConvertAttributeUnitsToStrength(AttributeData.ValueLimit, AttributeData.StrengthConversionIndex);
	}
	for (const FLxRangeAttributeData& AttributeData : AttributeSnapshot.RangeAttributes)
	{
		const double BaseValue = static_cast<double>(AttributeData.Value);
		const double LowerValue = BaseValue - BaseValue * static_cast<double>(AttributeData.DownwardFloatingRatio);
		const double UpperValue = BaseValue + BaseValue * static_cast<double>(AttributeData.UpwardFloatingRatio);
		const double AverageValue = (LowerValue + UpperValue) * 0.5;
		TotalStrength += ConvertAttributeUnitsToStrength(AverageValue, AttributeData.StrengthConversionIndex);
	}

	return static_cast<int32>(FMath::Clamp<int64>(TotalStrength, MIN_int32, MAX_int32));
}

void ULxBaseAttributeDataModule::BroadcastAttributeTableChanged()
{
	if (ResourceRecoveryModule) ResourceRecoveryModule->RefreshRecoveryRates();
	RefreshCharacterMovementSpeed();
	FLxTypedAttributeSnapshot CurrentSnapshot;
	GetTypedAttributeSnapshot(CurrentSnapshot);
	if (const AActor* OwnerActor = GetOwner(); OwnerActor != nullptr && OwnerActor->HasAuthority() && RuntimeAttributeSet != nullptr)
	{
		ReplicatedTypedAttributeSnapshot = CurrentSnapshot;
	}
	OnTypedAttributeSnapshotChanged.Broadcast(CurrentSnapshot);

}

void ULxBaseAttributeDataModule::BroadcastResourceValuesChanged(const TArray<FLxResourceAttributeData>& InChangedResources)
{
	FLxTypedAttributeSnapshot CurrentSnapshot = ReplicatedTypedAttributeSnapshot;
	for (const FLxResourceAttributeData& Resource : InChangedResources)
	{
		FLxResourceAttributeData* SnapshotResource = CurrentSnapshot.ResourceAttributes.FindByPredicate(
			[&Resource](const FLxResourceAttributeData& Candidate) { return Candidate.AttributeIDTag == Resource.AttributeIDTag; });
		if (SnapshotResource) *SnapshotResource = Resource;
		else CurrentSnapshot.ResourceAttributes.Add(Resource);
	}
	ReplicatedTypedAttributeSnapshot = CurrentSnapshot;
	OnTypedAttributeSnapshotChanged.Broadcast(CurrentSnapshot);

}

void ULxBaseAttributeDataModule::OnRep_TypedAttributeSnapshot()
{
	if (RuntimeAttributeSet == nullptr) RuntimeAttributeSet = NewObject<ULxCharacterBaseAttributeSet>(this);
	RuntimeAttributeSet->ApplyTypedSnapshots(ReplicatedTypedAttributeSnapshot.ScalarAttributes,
		ReplicatedTypedAttributeSnapshot.ResourceAttributes,
		ReplicatedTypedAttributeSnapshot.RangeAttributes);
	RefreshCharacterMovementSpeed();
	OnTypedAttributeSnapshotChanged.Broadcast(ReplicatedTypedAttributeSnapshot);

}

namespace
{
	/** 将同一次修改的各个字段合并提交，统一进行词条结算、资源缓存和快照广播。 */
	void AppendFieldEffect(TArray<FLxAttributeModifierEffect>& Effects, FGameplayTag Tag,
		ELxAttributeModifierOperation Operation, ELxAttributeModifierTarget Field, float Value)
	{
		auto& Effect = Effects.AddDefaulted_GetRef();
		Effect.AttributeIDTag = Tag;
		Effect.ModifierTarget = Field;
		Effect.ModifierOperation = Operation;
		Effect.ModifierValue = Value;
	}
}

void ULxBaseAttributeDataModule::StartRecovery()
{
	auto* Data = ResourceRecoveryModule.Get();
	if (Data) Data->StartRecovery();
}

void ULxBaseAttributeDataModule::StopRecovery()
{
	auto* Data = ResourceRecoveryModule.Get();
	if (Data) Data->StopRecovery();
}

bool ULxBaseAttributeDataModule::IsRecoveryRunning() const
{
	auto* Data = ResourceRecoveryModule.Get();
	return Data ? Data->IsRecoveryRunning() : false;
}

void ULxBaseAttributeDataModule::SettleRecoveryToCurrentTime()
{
	auto* Data = ResourceRecoveryModule.Get();
	if (Data) Data->SettleRecoveryToCurrentTime();
}

void ULxBaseAttributeDataModule::RefreshRecoveryRates()
{
	auto* Data = ResourceRecoveryModule.Get();
	if (Data) Data->RefreshRecoveryRates();
}

bool ULxBaseAttributeDataModule::GetScalarAttribute(FGameplayTag AttributeIDTag, FLxScalarAttributeData& OutAttribute) const
{
	OutAttribute = {};
	auto* Data = RuntimeAttributeSet.Get();
	return Data ? Data->GetScalarAttribute(AttributeIDTag, OutAttribute) : false;
}

void ULxBaseAttributeDataModule::GetAllScalarAttributes(TArray<FLxScalarAttributeData>& OutAttributes) const
{
	OutAttributes = {};
	auto* Data = RuntimeAttributeSet.Get();
	if (Data) Data->GetAllScalarAttributes(OutAttributes);
}

bool ULxBaseAttributeDataModule::ModifyScalarAttribute(const FLxScalarAttributeModifier& Modifier)
{
	auto* Data = RuntimeAttributeSet.Get();
	if (!Data || !Data->FindMutableScalarAttribute(Modifier.AttributeIDTag)) return false;

	TArray<FLxAttributeModifierEffect> Effects;
	Effects.Reserve(1);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToValue, Modifier.Value);
	ReceiveAttributeModifierEffects({}, ELxEffectPackageApplyPolicy::Instant, Effects);
	return true;
}

bool ULxBaseAttributeDataModule::GetResourceAttribute(FGameplayTag AttributeIDTag, FLxResourceAttributeData& OutAttribute) const
{
	OutAttribute = {};
	auto* Data = RuntimeAttributeSet.Get();
	return Data ? Data->GetResourceAttribute(AttributeIDTag, OutAttribute) : false;
}

void ULxBaseAttributeDataModule::GetAllResourceAttributes(TArray<FLxResourceAttributeData>& OutAttributes) const
{
	OutAttributes = {};
	auto* Data = RuntimeAttributeSet.Get();
	if (Data) Data->GetAllResourceAttributes(OutAttributes);
}

bool ULxBaseAttributeDataModule::ModifyResourceAttribute(const FLxResourceAttributeModifier& Modifier)
{
	auto* Data = RuntimeAttributeSet.Get();
	if (!Data || !Data->FindMutableResourceAttribute(Modifier.AttributeIDTag)) return false;

	TArray<FLxAttributeModifierEffect> Effects;
	Effects.Reserve(2);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToValueLimit, Modifier.ValueLimit);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToValue, Modifier.Value);
	ReceiveAttributeModifierEffects({}, ELxEffectPackageApplyPolicy::Instant, Effects);
	return true;
}

bool ULxBaseAttributeDataModule::GetRangeAttribute(FGameplayTag AttributeIDTag, FLxRangeAttributeData& OutAttribute) const
{
	OutAttribute = {};
	auto* Data = RuntimeAttributeSet.Get();
	return Data ? Data->GetRangeAttribute(AttributeIDTag, OutAttribute) : false;
}

void ULxBaseAttributeDataModule::GetAllRangeAttributes(TArray<FLxRangeAttributeData>& OutAttributes) const
{
	OutAttributes = {};
	auto* Data = RuntimeAttributeSet.Get();
	if (Data) Data->GetAllRangeAttributes(OutAttributes);
}

bool ULxBaseAttributeDataModule::ModifyRangeAttribute(const FLxRangeAttributeModifier& Modifier)
{
	auto* Data = RuntimeAttributeSet.Get();
	if (!Data || !Data->FindMutableRangeAttribute(Modifier.AttributeIDTag)) return false;

	TArray<FLxAttributeModifierEffect> Effects;
	Effects.Reserve(3);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToValue, Modifier.Value);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToUpwardFloatingRatio, Modifier.UpwardFloatingRatio);
	AppendFieldEffect(Effects, Modifier.AttributeIDTag, Modifier.Operation, ELxAttributeModifierTarget::ToDownwardFloatingRatio, Modifier.DownwardFloatingRatio);
	ReceiveAttributeModifierEffects({}, ELxEffectPackageApplyPolicy::Instant, Effects);
	return true;
}

ULxCharacterDataTransactionComponent* ULxCharacterDataModule::GetTransaction() const
{
	const auto* Manager = GetManager();
	return Manager ? Manager->EventTarget.Get() : nullptr;
}
