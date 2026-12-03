#include "LxCharacterAttributeComponent.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxCharacterBaseAttributeConfig.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxCharacterFactionAttributeObject.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxCharacterLifecycleAttributeObject.h"
#include "LxCharacterSpecialAttributeObject.h"
#include "LxCharacterStateAttributeObject.h"
#include "LxCharacterResourceRecoveryModule.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 将属性架构使用的米换算为 Unreal 移动组件使用的厘米。 */
	constexpr float AttributeMetersToCentimeters = 100.f;

	/** 百分比属性换算为强度时，每1%对应的比例倍数。 */
	constexpr double PercentageUnitsPerRatio = 100.0;

	/** 将资源速率的显示属性标签解析为唯一资源字段，允许普通词条直接选择该显示属性。 */
	bool ResolveResourceRateAttribute(const FGameplayTag InAttributeTag, FGameplayTag& OutResourceTag,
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
	void ApplyOperation(float& InOutValue, const ELxAttributeModifierOperation InOperation, const float InModifierValue)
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

ULxCharacterAttributeComponent::ULxCharacterAttributeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
	StateAttributeObject = CreateDefaultSubobject<ULxCharacterStateAttributeObject>(TEXT("角色状态属性"));
	FactionAttributeObject = CreateDefaultSubobject<ULxCharacterFactionAttributeObject>(TEXT("角色阵营属性"));
	LifecycleAttributeObject = CreateDefaultSubobject<ULxCharacterLifecycleAttributeObject>(TEXT("角色生命周期属性"));
	ResourceRecoveryModule = CreateDefaultSubobject<ULxCharacterResourceRecoveryModule>(TEXT("资源恢复模块"));
}

void ULxCharacterAttributeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxCharacterAttributeComponent, ReplicatedTypedAttributeSnapshot);
	DOREPLIFETIME(ULxCharacterAttributeComponent, CharacterBaseEntries);
}

void ULxCharacterAttributeComponent::BaseComponentInitialize()
{
	if (bAttributeComponentInitialized)
	{
		return;
	}
	bAttributeComponentInitialized = true;

	InitializeRuntimeAttributeSet();
	InitializeAttributeTable();
	BroadcastAttributeTableChanged();
	InitializeSpecialAttributeObjects();
	RegisterReplicatedAttributeObjects();
	if (ResourceRecoveryModule)
	{
		ResourceRecoveryModule->InitializeModule(this);
		if (HasBegunPlay()) ResourceRecoveryModule->StartRecovery();
	}
}

void ULxCharacterAttributeComponent::BeginPlay()
{
	Super::BeginPlay();
	if (bAttributeComponentInitialized && ResourceRecoveryModule) ResourceRecoveryModule->StartRecovery();
}

void ULxCharacterAttributeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ResourceRecoveryModule) ResourceRecoveryModule->ShutdownModule();
	if (LifecycleAttributeObject) LifecycleAttributeObject->DeinitializeSpecialAttributeObject();
	if (FactionAttributeObject) FactionAttributeObject->DeinitializeSpecialAttributeObject();
	if (StateAttributeObject) StateAttributeObject->DeinitializeSpecialAttributeObject();
	Super::EndPlay(EndPlayReason);
}

void ULxCharacterAttributeComponent::InitializeSpecialAttributeObjects()
{
	if (StateAttributeObject) StateAttributeObject->InitializeSpecialAttributeObject(this);
	if (FactionAttributeObject) FactionAttributeObject->InitializeSpecialAttributeObject(this);
	if (LifecycleAttributeObject)
	{
		LifecycleAttributeObject->InitializeSpecialAttributeObject(this);
		HandleLifecycleAttributeChanged(LifecycleAttributeObject->IsCharacterAlive());
	}
}

void ULxCharacterAttributeComponent::RegisterReplicatedAttributeObjects()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority()) return;
	AddReplicatedSubObject(StateAttributeObject);
	AddReplicatedSubObject(FactionAttributeObject);
	AddReplicatedSubObject(LifecycleAttributeObject);
}

void ULxCharacterAttributeComponent::InitializeRuntimeAttributeSet()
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
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("角色属性初始化未找到配置，角色=%s，角色ID=%s，将使用原生默认属性。"),
			*GetNameSafe(OwnerCharacter),
			OwnerCharacter != nullptr ? *OwnerCharacter->GetCharacterIDTag().ToString() : TEXT("无效角色"));
	}

	ResetRuntimeAttributeSetFromConfiguration();
}

void ULxCharacterAttributeComponent::InitializeAttributeTable()
{
	AttributeModifierEffectCache.Reset();
	RuntimeResourceValues.Reset();
	ResetRuntimeAttributeSetFromConfiguration();
	NormalizeTypedAttributeValues();
	ApplyCharacterBaseEntryModifiers();
	FillRuntimeResourceValuesToLimit();
	CacheRuntimeResourceValues();
}

void ULxCharacterAttributeComponent::ResetRuntimeAttributeSetFromConfiguration()
{
	AttributesBeforeCharacterEntries.Reset();
	RuntimeAttributeSet = AttributeConfigurationTemplate != nullptr
		? DuplicateObject<ULxCharacterBaseAttributeSet>(AttributeConfigurationTemplate, this)
		: NewObject<ULxCharacterBaseAttributeSet>(this);
}

void ULxCharacterAttributeComponent::InitializeCharacterBaseEntries(const FLxCharacterBaseAttributeConfig& Config, ELxCharacterRaceType Race)
{
	CharacterBaseEntries = Config.BaseEntries;
	if (Race != ELxCharacterRaceType::None)
	{
		for (const FLxRaceBaseEntryConfig& RaceConfig : Config.RaceBaseEntries)
			if (RaceConfig.Race == Race) CharacterBaseEntries.Append(RaceConfig.Entries);
	}

	CharacterBaseEntryEffects = FLxEffectPackage();
	for (const FLxEntryQuote& Quote : CharacterBaseEntries)
	{
		const ULxEntryObjectBase* Entry = ULxEntryObjectBase::CreateEnterObject(this, Quote);
		const ELxEntryType Type = Entry ? Entry->GetEntryType() : ELxEntryType::NoneEntryType;
		if (Type == ELxEntryType::AttributeGain || Type == ELxEntryType::AttributeInfluence || Type == ELxEntryType::ChangeState)
		{
			Entry->AppendEffectsToPackage(CharacterBaseEntryEffects);
		}
		else if (Quote.EntryID.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("角色基础词条 %s 无法解析为常驻属性或状态，角色属性配置 %s。"),
				*Quote.EntryID.ToString(), *Config.CharacterTag.ToString());
		}
	}
}

void ULxCharacterAttributeComponent::ApplyCharacterBaseEntryStates()
{
	ALxBaseCharacter* Character = GetCharacterOwner();
	if (!Character || !Character->HasAuthority() || CharacterBaseEntryEffects.StateChangeEffects.IsEmpty()) return;
	ULxCharacterDataTransferComponent* DataTransfer = Character->GetCharacterDataTransferComponent();
	if (!DataTransfer) return;

	FLxEffectPackage Package;
	Package.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
	Package.SourceContext.SourceActor = Character;
	Package.SourceContext.SourceName = TEXT("角色基础词条");
	Package.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	Package.StateChangeEffects = CharacterBaseEntryEffects.StateChangeEffects;
	for (FLxStateChangeEffect& State : Package.StateChangeEffects)
		State.bMaintainBySource = State.Operation == ELxStateEffectOperation::Add;
	DataTransfer->ApplyEffectPackage(Package);
}

void ULxCharacterAttributeComponent::ApplyCharacterBaseEntryModifiers()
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

void ULxCharacterAttributeComponent::RestoreAttributesBeforeCharacterEntries()
{
	if (!AttributesBeforeCharacterEntries.IsSet() || !RuntimeAttributeSet) return;
	CacheRuntimeResourceValues();
	const FLxTypedAttributeSnapshot& Snapshot = AttributesBeforeCharacterEntries.GetValue();
	RuntimeAttributeSet->ApplyTypedSnapshots(Snapshot.ScalarAttributes, Snapshot.ResourceAttributes, Snapshot.RangeAttributes);
	RestoreRuntimeResourceValues();
	AttributesBeforeCharacterEntries.Reset();
}

void ULxCharacterAttributeComponent::ReceiveAttributeModifierEffects(const FLxEffectSourceContext& InSourceContext, const ELxEffectPackageApplyPolicy InApplyPolicy, const TArray<FLxAttributeModifierEffect>& InEffectList)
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
	if (InApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource) AttributeModifierEffectCache.Add(SourceKey, InEffectList);
	else AttributeModifierEffectCache.FindOrAdd(SourceKey).Append(InEffectList);
	RefreshCharacterAttributesByCachedEntries();
	BroadcastAttributeTableChanged();
}

void ULxCharacterAttributeComponent::ReceiveAttributeRecoveryEffects(const TArray<FLxAttributeRecoveryEffect>& InEffectList)
{
	if (ResourceRecoveryModule) ResourceRecoveryModule->SettleRecoveryToCurrentTime();
	if (RuntimeAttributeSet == nullptr) InitializeRuntimeAttributeSet();
	for (const FLxAttributeRecoveryEffect& Effect : InEffectList) ApplyRecoveryEffect(Effect);
	NormalizeTypedAttributeValues();
	CacheRuntimeResourceValues();
	BroadcastAttributeTableChanged();
}

void ULxCharacterAttributeComponent::ApplyResourceRecoveryDeltas(const TMap<FGameplayTag, float>& InResourceDeltas)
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

float ULxCharacterAttributeComponent::SupplyManaForSkill(const float RequestedMana, const float MaxOutputMana)
{
	return ApplySkillManaCost(RequestedMana, MaxOutputMana, false);
}

bool ULxCharacterAttributeComponent::TrySpendSkillMana(float Cost)
{
	return ApplySkillManaCost(Cost, Cost, true) > 0.00f;
}

float ULxCharacterAttributeComponent::ApplySkillManaCost(const float RequestedMana, const float MaxOutputMana,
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
	const TArray<FLxResourceAttributeData> ChangedResources = {*Mana};
	BroadcastResourceValuesChanged(ChangedResources);
	return SuppliedMana;
}

float ULxCharacterAttributeComponent::GetManaOutputPerSecond() const
{
	FLxResourceAttributeData Mana;
	return RuntimeAttributeSet && RuntimeAttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana)
		? Mana.OutputPerSecond : 0.f;
}

float ULxCharacterAttributeComponent::GetManaRecoveryPerSecond() const
{
	FLxResourceAttributeData Mana;
	return RuntimeAttributeSet && RuntimeAttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana)
		? Mana.RecoveryPerSecond : 0.f;
}

void ULxCharacterAttributeComponent::RefreshCharacterAttributesByCachedEntries()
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

bool ULxCharacterAttributeComponent::ResolveModifierValue(const FLxAttributeModifierEffect& Effect, float& OutValue) const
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

void ULxCharacterAttributeComponent::ApplyModifierEffect(const FLxAttributeModifierEffect& InEffect, bool bAllowCurrentResource)
{
	if (RuntimeAttributeSet == nullptr) return;
	FGameplayTag ResourceTag;
	ELxAttributeModifierTarget ResourceField = ELxAttributeModifierTarget::ToValue;
	if (ResolveResourceRateAttribute(InEffect.AttributeIDTag, ResourceTag, ResourceField))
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
		if (FLxScalarAttributeData* A = RuntimeAttributeSet->FindMutableScalarAttribute(AttributeIDTag)) { if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue) ApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue); continue; }
		if (FLxResourceAttributeData* A = RuntimeAttributeSet->FindMutableResourceAttribute(AttributeIDTag))
		{
			// 常驻末层修正资源上限和速率；当前余额由资源恢复或承伤流程维护。
			if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue && bAllowCurrentResource) ApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValueLimit) ApplyOperation(A->ValueLimit, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToRecoveryPerSecond) ApplyOperation(A->RecoveryPerSecond, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToOutputPerSecond) ApplyOperation(A->OutputPerSecond, InEffect.ModifierOperation, EffectiveModifierValue);
			continue;
		}
		if (FLxRangeAttributeData* A = RuntimeAttributeSet->FindMutableRangeAttribute(AttributeIDTag))
		{
			if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToValue) ApplyOperation(A->Value, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToUpwardFloatingRatio) ApplyOperation(A->UpwardFloatingRatio, InEffect.ModifierOperation, EffectiveModifierValue);
			else if (InEffect.ModifierTarget == ELxAttributeModifierTarget::ToDownwardFloatingRatio) ApplyOperation(A->DownwardFloatingRatio, InEffect.ModifierOperation, EffectiveModifierValue);
		}
	}
}

void ULxCharacterAttributeComponent::ApplyRecoveryEffect(const FLxAttributeRecoveryEffect& InEffect)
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
		else ApplyOperation(MutableResource->Value, InEffect.RecoveryOperation, InEffect.RecoveryValue);
	}
}

bool ULxCharacterAttributeComponent::TryGetAttributeFieldValue(const FGameplayTag InAttributeIDTag,
	const ELxAttributeModifierTarget InAttributeTarget, float& OutAttributeValue) const
{
	OutAttributeValue = 0.f;
	if (RuntimeAttributeSet == nullptr || !InAttributeIDTag.IsValid()) return false;
	FGameplayTag ResourceTag;
	ELxAttributeModifierTarget ResourceField = ELxAttributeModifierTarget::ToValue;
	if (ResolveResourceRateAttribute(InAttributeIDTag, ResourceTag, ResourceField))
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

void ULxCharacterAttributeComponent::CacheRuntimeResourceValues()
{
	RuntimeResourceValues.Reset();
	if (RuntimeAttributeSet == nullptr) return;
	TArray<FLxResourceAttributeData> Resources; RuntimeAttributeSet->GetAllResourceAttributes(Resources);
	for (const FLxResourceAttributeData& Resource : Resources) RuntimeResourceValues.Add(Resource.AttributeIDTag, Resource.Value);
}

void ULxCharacterAttributeComponent::RestoreRuntimeResourceValues()
{
	if (RuntimeAttributeSet == nullptr) return;
	for (const TPair<FGameplayTag, float>& ResourcePair : RuntimeResourceValues)
	{
		if (FLxResourceAttributeData* Resource = RuntimeAttributeSet->FindMutableResourceAttribute(ResourcePair.Key)) Resource->Value = ResourcePair.Value;
	}
}

void ULxCharacterAttributeComponent::FillRuntimeResourceValuesToLimit()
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

void ULxCharacterAttributeComponent::NormalizeTypedAttributeValues(bool bClampCurrentResources)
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

void ULxCharacterAttributeComponent::RefreshCharacterMovementSpeed() const
{
	const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	if (OwnerCharacter == nullptr || RuntimeAttributeSet == nullptr) return;

	FLxScalarAttributeData BaseMovementSpeed;
	FLxScalarAttributeData MovementSpeedBonus;
	if (!RuntimeAttributeSet->GetScalarAttribute(LxTag_Attribute_Action_BaseMovementSpeed, BaseMovementSpeed)
		|| !RuntimeAttributeSet->GetScalarAttribute(LxTag_Attribute_Action_MovementSpeedBonus, MovementSpeedBonus))
	{
		return;
	}

	if (UCharacterMovementComponent* MovementComponent = OwnerCharacter->GetCharacterMovement())
	{
		const float MovementSpeedMetersPerSecond = FMath::Max(0.f, BaseMovementSpeed.Value * (1.f + MovementSpeedBonus.Value));
		const ULxCharacterBehaviorControlComponent* Behavior = OwnerCharacter->GetCharacterBehaviorControlComponent();
		const float MotionMultiplier = Behavior ? Behavior->GetMovementSpeedMultiplier() : 1.0f;
		const auto* Restriction = OwnerCharacter->FindComponentByClass<ULxSkillMovementRestriction>();
		MovementComponent->MaxWalkSpeed = MovementSpeedMetersPerSecond * MotionMultiplier * AttributeMetersToCentimeters * (Restriction ? Restriction->GetFactor() : 1.0f);
	}
}

bool ULxCharacterAttributeComponent::AttributeMatchesEffect(const FLxCharacterAttributeCommonData& InAttributeData,
	const FGameplayTag InAttributeIDTag, const TArray<ELxCharacterAttributeBusinessCategory>& InTargetBusinessCategories)
{
	const bool bHasID = InAttributeIDTag.IsValid();
	const bool bHasBusinessCategories = !InTargetBusinessCategories.IsEmpty();
	if (!bHasID && !bHasBusinessCategories) return false;
	if (bHasID && InAttributeData.AttributeIDTag != InAttributeIDTag) return false;
	return !bHasBusinessCategories || InTargetBusinessCategories.Contains(InAttributeData.BusinessCategory);
}

void ULxCharacterAttributeComponent::GetTypedAttributeSnapshot(FLxTypedAttributeSnapshot& OutAttributeSnapshot) const
{
	OutAttributeSnapshot = FLxTypedAttributeSnapshot();
	if (RuntimeAttributeSet == nullptr) return;
	RuntimeAttributeSet->GetAllScalarAttributes(OutAttributeSnapshot.ScalarAttributes);
	RuntimeAttributeSet->GetAllResourceAttributes(OutAttributeSnapshot.ResourceAttributes);
	RuntimeAttributeSet->GetAllRangeAttributes(OutAttributeSnapshot.RangeAttributes);
}

int32 ULxCharacterAttributeComponent::CalculateTotalStrength() const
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
			? static_cast<double>(AttributeData.Value) * PercentageUnitsPerRatio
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

void ULxCharacterAttributeComponent::BroadcastAttributeTableChanged()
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
	OnDataChange.Broadcast();
}

void ULxCharacterAttributeComponent::BroadcastResourceValuesChanged(const TArray<FLxResourceAttributeData>& InChangedResources)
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
	OnDataChange.Broadcast();
}

void ULxCharacterAttributeComponent::OnRep_TypedAttributeSnapshot()
{
	if (RuntimeAttributeSet == nullptr) RuntimeAttributeSet = NewObject<ULxCharacterBaseAttributeSet>(this);
	RuntimeAttributeSet->ApplyTypedSnapshots(ReplicatedTypedAttributeSnapshot.ScalarAttributes,
		ReplicatedTypedAttributeSnapshot.ResourceAttributes,
		ReplicatedTypedAttributeSnapshot.RangeAttributes);
	RefreshCharacterMovementSpeed();
	OnTypedAttributeSnapshotChanged.Broadcast(ReplicatedTypedAttributeSnapshot);
	OnDataChange.Broadcast();
}

bool ULxCharacterAttributeComponent::GetStateTagsByCategory(const FGameplayTag InStateCategoryTag, FGameplayTagContainer& OutStateTags) const
{
	OutStateTags.Reset();
	return StateAttributeObject != nullptr && StateAttributeObject->GetStateTagsByCategory(InStateCategoryTag, OutStateTags);
}

bool ULxCharacterAttributeComponent::SetStateTagsByCategory(const FGameplayTag InStateCategoryTag, const FGameplayTagContainer& InStateTags)
{
	return StateAttributeObject != nullptr && StateAttributeObject->SetStateTagsByCategory(InStateCategoryTag, InStateTags);
}

bool ULxCharacterAttributeComponent::AddStateTag(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag)
{
	return StateAttributeObject != nullptr && StateAttributeObject->AddStateTag(InStateCategoryTag, InStateTag);
}

bool ULxCharacterAttributeComponent::RemoveStateTag(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag)
{
	return StateAttributeObject != nullptr && StateAttributeObject->RemoveStateTag(InStateCategoryTag, InStateTag);
}

bool ULxCharacterAttributeComponent::HasStateTag(const FGameplayTag InStateTag) const
{
	return StateAttributeObject != nullptr && StateAttributeObject->HasStateTag(InStateTag);
}

bool ULxCharacterAttributeComponent::HasStateTagInCategory(const FGameplayTag InStateCategoryTag, const FGameplayTag InStateTag) const
{
	return StateAttributeObject != nullptr && StateAttributeObject->HasStateTagInCategory(InStateCategoryTag, InStateTag);
}

void ULxCharacterAttributeComponent::GetAllStateTags(FGameplayTagContainer& OutStateTags) const
{
	OutStateTags.Reset();
	if (StateAttributeObject != nullptr) StateAttributeObject->GetAllStateTags(OutStateTags);
}

bool ULxCharacterAttributeComponent::ClearStateTagsByCategory(const FGameplayTag InStateCategoryTag)
{
	return StateAttributeObject != nullptr && StateAttributeObject->ClearStateTagsByCategory(InStateCategoryTag);
}

bool ULxCharacterAttributeComponent::IsCharacterAlive() const
{
	return LifecycleAttributeObject == nullptr || LifecycleAttributeObject->IsCharacterAlive();
}

void ULxCharacterAttributeComponent::SetCharacterAlive()
{
	SetCharacterAliveState(true);
}

void ULxCharacterAttributeComponent::SetCharacterDead()
{
	SetCharacterAliveState(false);
}

void ULxCharacterAttributeComponent::SetCharacterAliveState(const bool bInAlive)
{
	if (LifecycleAttributeObject != nullptr) LifecycleAttributeObject->SetCharacterAliveState(bInAlive);
}

FGameplayTag ULxCharacterAttributeComponent::GetCurrentLifecycleStateTag() const
{
	if (LifecycleAttributeObject == nullptr) return FGameplayTag();
	return LifecycleAttributeObject->IsCharacterAlive()
		? LifecycleAttributeObject->GetAliveStateTag()
		: LifecycleAttributeObject->GetDeadStateTag();
}

ELxCharacterFactionRelation ULxCharacterAttributeComponent::GetFactionRelation(const FGameplayTagContainer& InTargetFactionTags) const
{
	return FactionAttributeObject != nullptr
		? FactionAttributeObject->GetFactionRelation(InTargetFactionTags)
		: ELxCharacterFactionRelation::Neutral;
}

ELxCharacterFactionRelation ULxCharacterAttributeComponent::GetCharacterFactionRelation(const ALxBaseCharacter* InTargetCharacter) const
{
	if (!IsValid(InTargetCharacter) || InTargetCharacter == GetCharacterOwner()) return ELxCharacterFactionRelation::Friendly;
	// 队长尚未配置阵营标签时，同队角色仍互为友方。
	if (const auto* Leader = FLxCompanionCombat::GetPartyOwner(GetCharacterOwner());
		Leader && Leader == FLxCompanionCombat::GetPartyOwner(InTargetCharacter)) return ELxCharacterFactionRelation::Friendly;
	const ULxCharacterAttributeComponent* TargetAttributeComponent = InTargetCharacter->GetCharacterAttributeComponent();
	const ULxCharacterFactionAttributeObject* TargetFactionObject = TargetAttributeComponent != nullptr
		? TargetAttributeComponent->GetFactionAttributeObject()
		: nullptr;
	return TargetFactionObject != nullptr
		? GetFactionRelation(TargetFactionObject->GetFriendlyTags())
		: ELxCharacterFactionRelation::Neutral;
}

ULxCharacterSpecialAttributeObject* ULxCharacterAttributeComponent::FindSpecialAttributeObject(const TSubclassOf<ULxCharacterSpecialAttributeObject> InObjectClass) const
{
	if (!InObjectClass) return nullptr;
	if (StateAttributeObject != nullptr && StateAttributeObject->IsA(InObjectClass)) return StateAttributeObject;
	if (FactionAttributeObject != nullptr && FactionAttributeObject->IsA(InObjectClass)) return FactionAttributeObject;
	if (LifecycleAttributeObject != nullptr && LifecycleAttributeObject->IsA(InObjectClass)) return LifecycleAttributeObject;
	return nullptr;
}

void ULxCharacterAttributeComponent::HandleStateAttributeChanged(const FGameplayTag InStateCategoryTag, const FGameplayTagContainer& InStateTags)
{
	OnStateTagsChanged.Broadcast(InStateCategoryTag, InStateTags);
	OnDataChange.Broadcast();
}

void ULxCharacterAttributeComponent::HandleLifecycleAttributeChanged(const bool bInAlive)
{
	if (StateAttributeObject != nullptr && LifecycleAttributeObject != nullptr)
	{
		StateAttributeObject->RemoveStateTag(LxTag_CharacterState_Lifecycle, LifecycleAttributeObject->GetAliveStateTag());
		StateAttributeObject->RemoveStateTag(LxTag_CharacterState_Lifecycle, LifecycleAttributeObject->GetDeadStateTag());
		const FGameplayTag CurrentStateTag = GetCurrentLifecycleStateTag();
		if (CurrentStateTag.IsValid()) StateAttributeObject->AddStateTag(LxTag_CharacterState_Lifecycle, CurrentStateTag);
	}
	OnLifecycleStateChanged.Broadcast(bInAlive, GetCurrentLifecycleStateTag());
	OnDataChange.Broadcast();
}
