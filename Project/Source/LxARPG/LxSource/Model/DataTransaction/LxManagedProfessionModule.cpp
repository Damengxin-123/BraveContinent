#include "LxManagedProfessionModule.h"
#include "LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "Net/UnrealNetwork.h"

#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTableConfig.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxProfessionDefinition.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTags.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTreeAsset.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

ULxManagedProfessionModule::ULxManagedProfessionModule()
{
}

void ULxManagedProfessionModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedProfessionModule, LearnedProfessions);
}

void ULxManagedProfessionModule::OnRep_LearnedProfessions()
{
	ResolveLearnedProfessionClasses();
	OnProfessionChanged.Broadcast();
	OnDataChange.Broadcast();
}

void ULxManagedProfessionModule::CaptureProfessionSaveData(TArray<FLxProfessionSaveRecord>& OutRecords) const
{
	OutRecords.Reset(LearnedProfessions.Num());
	for (const FLxProfessionRuntimeData& Runtime : LearnedProfessions)
	{
		FLxProfessionSaveRecord& Record = OutRecords.AddDefaulted_GetRef();
		Record.ProfessionIDTag = Runtime.ProfessionIDTag;
		Record.Level = Runtime.Level;
		Record.Experience = Runtime.Experience;
		Record.bCanUpgrade = Runtime.bCanUpgrade;
	}
}

bool ULxManagedProfessionModule::RestoreProfessionSaveData(const TArray<FLxProfessionSaveRecord>& InRecords, bool bApply)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return false;
	}
	TArray<FLxProfessionRuntimeData> RestoredProfessions;
	TSet<FGameplayTag> ProfessionIds;
	for (const FLxProfessionSaveRecord& Record : InRecords)
	{
		ULxProfessionDefinition* Definition = FindProfessionDefinition(Record.ProfessionIDTag);
		if (!Record.ProfessionIDTag.IsValid() || !Record.ProfessionIDTag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("职业")))
			|| Record.ProfessionIDTag == FGameplayTag::RequestGameplayTag(TEXT("职业")) || ProfessionIds.Contains(Record.ProfessionIDTag)
			|| Record.Level < 0 || !FMath::IsFinite(Record.Experience) || Record.Experience < 0.f)
		{
			return false;
		}
		ProfessionIds.Add(Record.ProfessionIDTag);
		FLxProfessionRuntimeData& Runtime = RestoredProfessions.AddDefaulted_GetRef();
		Runtime.ProfessionIDTag = Record.ProfessionIDTag;
		// 已从体系移除的职业进度继续随存档保存，但没有定义就不会提供效果或显示。
		Runtime.ProfessionClass = Definition ? Definition->GetClass() : nullptr;
		Runtime.Level = Definition ? (Definition->GetMaxLevel() > 0 ? FMath::Clamp(Record.Level, 1, Definition->GetMaxLevel()) : 0) : Record.Level;
		Runtime.Experience = Definition && Runtime.Level >= Definition->GetMaxLevel() ? 0.f : Record.Experience;
		Runtime.bCanUpgrade = Record.bCanUpgrade;
	}
	if (!bApply)
	{
		return true;
	}
	LearnedProfessions = MoveTemp(RestoredProfessions);
	OnProfessionChanged.Broadcast();
	OnDataChange.Broadcast();
	return true;
}

void ULxManagedProfessionModule::OnModuleInitialize()
{
	CacheProfessionDefinitions();
	ResolveLearnedProfessionClasses();
	if (GetOwner() && GetOwner()->HasAuthority())
		if (auto* Skills = GetItemManager()->GetTransaction())
			for (const auto& Profession : LearnedProfessions) Skills->GrantProfessionRunes(Profession.ProfessionIDTag);
	OnProfessionChanged.Broadcast();
}

bool ULxManagedProfessionModule::HasProfession(FGameplayTag InProfessionIDTag) const
{
	return FindProfessionRuntimeData(InProfessionIDTag) != nullptr;
}

bool ULxManagedProfessionModule::CanLearnProfession(FGameplayTag InProfessionIDTag,
	FLxProfessionLearnCheckResult& OutCheckResult, bool bCheckRequirements)
{
	OutCheckResult = FLxProfessionLearnCheckResult();

	if (!InProfessionIDTag.IsValid())
	{
		OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::InvalidProfession;
		return false;
	}

	if (HasProfession(InProfessionIDTag))
	{
		OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::AlreadyLearned;
		OutCheckResult.FailedProfessionIDTag = InProfessionIDTag;
		return false;
	}

	ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(InProfessionIDTag);
	if (ProfessionDefinition == nullptr)
	{
		OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::InvalidProfession;
		OutCheckResult.FailedProfessionIDTag = InProfessionIDTag;
		return false;
	}

	if (!CheckProfessionAccess(InProfessionIDTag, OutCheckResult, bCheckRequirements)) return false;

	if (bCheckRequirements
		&& (!CheckDependencyRules(ProfessionDefinition, OutCheckResult)
			|| !CheckAttributeRequirements(ProfessionDefinition, OutCheckResult)
			|| !CheckStateRequirements(ProfessionDefinition, OutCheckResult)))
	{
		return false;
	}

	OutCheckResult.bCanLearn = true;
	OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::None;
	return true;
}

bool ULxManagedProfessionModule::LearnProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel,
	bool bInCanUpgrade, bool bCheckRequirements)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return false;
	FLxProfessionLearnCheckResult CheckResult;
	if (!CanLearnProfession(InProfessionIDTag, CheckResult, bCheckRequirements))
	{
		return false;
	}

	ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(InProfessionIDTag);
	if (ProfessionDefinition == nullptr)
	{
		return false;
	}

	FLxProfessionRuntimeData NewProfessionData;
	NewProfessionData.ProfessionIDTag = InProfessionIDTag;
	NewProfessionData.ProfessionClass = ProfessionDefinition->GetClass();
	const int32 MaxLevel = ProfessionDefinition->GetMaxLevel();
	NewProfessionData.Level = MaxLevel > 0 ? FMath::Clamp(InInitialLevel, 1, MaxLevel) : 0;
	NewProfessionData.Experience = 0.f;
	NewProfessionData.bCanUpgrade = bInCanUpgrade;
	LearnedProfessions.Add(NewProfessionData);
	if (GetItemManager())
		if (auto* Skills = GetItemManager()->GetTransaction()) Skills->GrantProfessionRunes(InProfessionIDTag);

	OnProfessionChanged.Broadcast();
	OnDataChange.Broadcast();
	return true;
}

bool ULxManagedProfessionModule::GrantProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel,
	bool bInCanUpgrade)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return false;
	ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(InProfessionIDTag);
	if (!InProfessionIDTag.IsValid() || ProfessionDefinition == nullptr)
	{
		return false;
	}

	FLxProfessionLearnCheckResult CheckResult;
	if (!CheckProfessionAccess(InProfessionIDTag, CheckResult, false)) return false;
	const int32 MaxLevel = ProfessionDefinition->GetMaxLevel();
	const int32 GrantedLevel = MaxLevel > 0 ? FMath::Clamp(InInitialLevel, 1, MaxLevel) : 0;
	if (FLxProfessionRuntimeData* ExistingProfessionData = FindProfessionRuntimeData(InProfessionIDTag))
	{
		bool bChanged = false;
		if (GrantedLevel > ExistingProfessionData->Level)
		{
			ExistingProfessionData->Level = GrantedLevel;
			ExistingProfessionData->Experience = 0.f;
			bChanged = true;
		}
		if (bInCanUpgrade && !ExistingProfessionData->bCanUpgrade)
		{
			ExistingProfessionData->bCanUpgrade = true;
			bChanged = true;
		}

		if (bChanged)
		{
			OnProfessionChanged.Broadcast();
			OnDataChange.Broadcast();
		}
		return true;
	}

	return LearnProfession(InProfessionIDTag, GrantedLevel, bInCanUpgrade, false);
}

void ULxManagedProfessionModule::AddProfessionExperienceByType(ELxProfessionType InProfessionType, float InExperience)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	if (InProfessionType == ELxProfessionType::None || !FMath::IsFinite(InExperience) || InExperience <= 0.f)
	{
		return;
	}

	TArray<FLxProfessionRuntimeData*> TargetProfessionList;
	int32 SharedCount = 0;
	for (FLxProfessionRuntimeData& ProfessionData : LearnedProfessions)
	{
		ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(ProfessionData.ProfessionIDTag);
		if (ProfessionData.bCanUpgrade && ProfessionDefinition != nullptr
			&& ProfessionDefinition->GetProfessionType() == InProfessionType
			&& ProfessionData.Level < ProfessionDefinition->GetMaxLevel())
		{
			TargetProfessionList.Add(&ProfessionData);
			if (ProfessionData.ProfessionIDTag != LxTag_Profession_Combat_CoastRanger) ++SharedCount;
		}
	}

	if (TargetProfessionList.IsEmpty())
	{
		return;
	}

	// 人类的适应之魂在分配前提高本次经验，沿用兼修职业的原有分流规则。
	const auto* Player = Cast<ALxPlayerCharacter>(GetOwner());
	if (Player && Player->GetCharacterRace() == ELxCharacterRaceType::Human) InExperience *= 1.10f;
	// 海岸游侠随冒险进度成长。兼修其他职业时，它们仍平分原本的经验，不相互分流。
	const float SplitExperience = InExperience / FMath::Max(1, SharedCount);
	bool bChanged = false;
	for (FLxProfessionRuntimeData* ProfessionData : TargetProfessionList)
	{
		if (ProfessionData == nullptr)
		{
			continue;
		}

		ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(ProfessionData->ProfessionIDTag);
		const float Award = ProfessionData->ProfessionIDTag == LxTag_Profession_Combat_CoastRanger ? InExperience : SplitExperience;
		bChanged |= AddExperienceToProfession(*ProfessionData, ProfessionDefinition, Award);
	}

	if (bChanged)
	{
		OnProfessionChanged.Broadcast();
		OnDataChange.Broadcast();
	}
}

void ULxManagedProfessionModule::BuildAllProfessionEffectPackages(TArray<FLxEffectPackage>& OutEffectPackages)
{
	OutEffectPackages.Reset();

	for (const FLxProfessionRuntimeData& ProfessionData : LearnedProfessions)
	{
		ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(ProfessionData.ProfessionIDTag);
		if (ProfessionDefinition == nullptr || ProfessionData.Level <= 0)
		{
			continue;
		}

		FLxProfessionEffectBuildContext BuildContext;
		BuildContext.ProfessionIDTag = ProfessionData.ProfessionIDTag;
		BuildContext.Level = ProfessionData.Level;
		BuildContext.Experience = ProfessionData.Experience;
		BuildInfluenceResults(ProfessionDefinition, BuildContext.InfluenceResults);
		BuildContext.TotalEffectScale = CalculateTotalEffectScale(BuildContext.InfluenceResults);

		FLxEffectPackage EffectPackage;
		ProfessionDefinition->BuildProfessionEffectPackage(BuildContext, EffectPackage);
		EffectPackage.TargetActor = GetOwner();

		if (!EffectPackage.IsEmpty())
		{
			OutEffectPackages.Add(EffectPackage);
		}
	}
}

void ULxManagedProfessionModule::GetLearnedProfessions(TArray<FLxProfessionRuntimeData>& OutProfessionList) const
{
	OutProfessionList = LearnedProfessions;
}

void ULxManagedProfessionModule::GetAllProfessionDefinitions(TArray<ULxProfessionDefinition*>& OutProfessionDefinitions) const
{
	OutProfessionDefinitions.Reset();
	OutProfessionDefinitions.Reserve(ProfessionDefinitionMap.Num());
	const ULxProfessionTreeAsset* Tree = LxProfessionConfig::GetProfessionTree();
	if (!Tree) return;
	for (const ULxProfessionTreeDefinition* Definition : Tree->Professions)
	{
		if (Definition) if (auto* View = FindProfessionDefinition(Definition->ProfessionID)) OutProfessionDefinitions.Add(View);
	}
}

ULxProfessionDefinition* ULxManagedProfessionModule::GetProfessionDefinition(FGameplayTag InProfessionIDTag) const
{
	return FindProfessionDefinition(InProfessionIDTag);
}

bool ULxManagedProfessionModule::GetProfessionRuntimeData(FGameplayTag InProfessionIDTag, FLxProfessionRuntimeData& OutProfessionData) const
{
	const FLxProfessionRuntimeData* ProfessionData = FindProfessionRuntimeData(InProfessionIDTag);
	if (ProfessionData == nullptr)
	{
		OutProfessionData = FLxProfessionRuntimeData();
		return false;
	}

	OutProfessionData = *ProfessionData;
	return true;
}

void ULxManagedProfessionModule::CacheProfessionDefinitions()
{
	ProfessionDefinitionMap.Reset();

	// 仅从职业体系生成接口视图，不再实例化旧职业蓝图或混入角色上的旧配置。
	const ULxProfessionTreeAsset* Tree = LxProfessionConfig::GetProfessionTree();
	if (!Tree) return;
	for (ULxProfessionTreeDefinition* Definition : Tree->Professions)
	{
		if (!Definition || !Definition->ProfessionID.IsValid()) continue;
		if (Definition->ProfessionID.ToString().StartsWith(TEXT("职业.怪物.")) && !Cast<ALxAICharacter>(GetOwner())) continue;
		auto* View = NewObject<ULxProfessionDefinition>(this);
		View->InitializeFromTree(Definition);
		ProfessionDefinitionMap.Add(Definition->ProfessionID, View);
	}
}

ULxProfessionDefinition* ULxManagedProfessionModule::FindProfessionDefinition(FGameplayTag InProfessionIDTag) const
{
	if (!InProfessionIDTag.IsValid())
	{
		return nullptr;
	}

	if (const TObjectPtr<ULxProfessionDefinition>* ProfessionDefinition = ProfessionDefinitionMap.Find(InProfessionIDTag))
	{
		return ProfessionDefinition->Get();
	}

	return nullptr;
}

FLxProfessionRuntimeData* ULxManagedProfessionModule::FindProfessionRuntimeData(FGameplayTag InProfessionIDTag)
{
	if (!InProfessionIDTag.IsValid())
	{
		return nullptr;
	}

	for (FLxProfessionRuntimeData& ProfessionData : LearnedProfessions)
	{
		if (ProfessionData.ProfessionIDTag == InProfessionIDTag)
		{
			return &ProfessionData;
		}
	}

	return nullptr;
}

const FLxProfessionRuntimeData* ULxManagedProfessionModule::FindProfessionRuntimeData(FGameplayTag InProfessionIDTag) const
{
	if (!InProfessionIDTag.IsValid())
	{
		return nullptr;
	}

	for (const FLxProfessionRuntimeData& ProfessionData : LearnedProfessions)
	{
		if (ProfessionData.ProfessionIDTag == InProfessionIDTag)
		{
			return &ProfessionData;
		}
	}

	return nullptr;
}

void ULxManagedProfessionModule::ResolveLearnedProfessionClasses()
{
	for (FLxProfessionRuntimeData& ProfessionData : LearnedProfessions)
	{
		ULxProfessionDefinition* ProfessionDefinition = FindProfessionDefinition(ProfessionData.ProfessionIDTag);
		if (ProfessionDefinition == nullptr)
		{
			continue;
		}

		ProfessionData.ProfessionClass = ProfessionDefinition->GetClass();

		if (ProfessionData.Level <= 0 && ProfessionDefinition->GetMaxLevel() > 0)
		{
			ProfessionData.Level = 1;
		}
	}
}

bool ULxManagedProfessionModule::AddExperienceToProfession(FLxProfessionRuntimeData& InOutProfessionData, ULxProfessionDefinition* ProfessionDefinition, float InExperience)
{
	if (!InOutProfessionData.bCanUpgrade || ProfessionDefinition == nullptr || InExperience <= 0.f)
	{
		return false;
	}

	bool bChanged = false;
	const int32 MaxLevel = ProfessionDefinition->GetMaxLevel();
	if (MaxLevel <= 0)
	{
		return false;
	}

	if (InOutProfessionData.Level <= 0)
	{
		InOutProfessionData.Level = 1;
		bChanged = true;
	}

	if (InOutProfessionData.Level >= MaxLevel)
	{
		return bChanged;
	}

	InOutProfessionData.Experience = static_cast<float>(FMath::Min(static_cast<double>(MAX_flt),
		static_cast<double>(InOutProfessionData.Experience) + InExperience));
	bChanged = true;

	while (InOutProfessionData.Level < MaxLevel)
	{
		const float RequiredExperience = ProfessionDefinition->GetRequiredExperienceForNextLevel(InOutProfessionData.Level);
		if (RequiredExperience <= 0.f || InOutProfessionData.Experience < RequiredExperience)
		{
			break;
		}

		InOutProfessionData.Experience -= RequiredExperience;
		++InOutProfessionData.Level;
	}

	if (InOutProfessionData.Level >= MaxLevel)
	{
		InOutProfessionData.Experience = 0.f;
	}

	return bChanged;
}

bool ULxManagedProfessionModule::CheckProfessionAccess(FGameplayTag Id, FLxProfessionLearnCheckResult& Result, bool bCheckPrerequisites) const
{
	const auto* Tree = LxProfessionConfig::GetProfessionTree();
	if (!Tree) return true;
	const ULxProfessionTreeDefinition* Requested = nullptr;
	for (const ULxProfessionTreeDefinition* Definition : Tree->Professions)
	{
		if (!Definition) continue;
		if (Definition->ProfessionID == Id) Requested = Definition;
		else if (Definition->ConflictingProfessions.Contains(Id) && HasProfession(Definition->ProfessionID))
		{
			Result.FailedProfessionIDTag = Definition->ProfessionID;
			Result.FailureReason = ELxProfessionLearnFailureReason::ConflictingProfession;
			return false;
		}
	}
	if (!Requested) return true;
	const auto* Character = GetCharacterOwner();
	if (!Requested->AllowedRaces.IsEmpty() && (!Character || !Requested->AllowedRaces.Contains(Character->GetCharacterRace())))
	{
		Result.FailureReason = ELxProfessionLearnFailureReason::RaceNotSatisfied;
		return false;
	}
	for (FGameplayTag Blocked : Requested->ConflictingProfessions)
	{
		if (!HasProfession(Blocked)) continue;
		Result.FailedProfessionIDTag = Blocked;
		Result.FailureReason = ELxProfessionLearnFailureReason::ConflictingProfession;
		return false;
	}
	if (bCheckPrerequisites && !Requested->AnyPrerequisiteProfessions.IsEmpty()
		&& !Requested->AnyPrerequisiteProfessions.ContainsByPredicate([this](FGameplayTag Other) { return HasProfession(Other); }))
	{
		Result.FailedProfessionIDTag = Requested->AnyPrerequisiteProfessions[0];
		Result.FailureReason = ELxProfessionLearnFailureReason::DependencyNotSatisfied;
		return false;
	}
	return true;
}

bool ULxManagedProfessionModule::CheckDependencyRules(ULxProfessionDefinition* ProfessionDefinition, FLxProfessionLearnCheckResult& OutCheckResult) const
{
	if (ProfessionDefinition == nullptr)
	{
		return false;
	}

	for (const FLxProfessionDependencyRule& DependencyRule : ProfessionDefinition->GetDependencyRules())
	{
		const FLxProfessionRuntimeData* DependencyProfessionData = FindProfessionRuntimeData(DependencyRule.ProfessionIDTag);
		ULxProfessionDefinition* DependencyProfessionDefinition = FindProfessionDefinition(DependencyRule.ProfessionIDTag);
		if (DependencyProfessionData == nullptr || DependencyProfessionDefinition == nullptr)
		{
			OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::DependencyNotSatisfied;
			OutCheckResult.FailedProfessionIDTag = DependencyRule.ProfessionIDTag;
			return false;
		}

		const int32 RequiredLevel = DependencyRule.bRequireMaxLevel
			? DependencyProfessionDefinition->GetMaxLevel()
			: DependencyRule.RequiredLevel;
		if (DependencyProfessionData->Level < RequiredLevel)
		{
			OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::DependencyNotSatisfied;
			OutCheckResult.FailedProfessionIDTag = DependencyRule.ProfessionIDTag;
			return false;
		}
	}

	return true;
}

bool ULxManagedProfessionModule::CheckAttributeRequirements(ULxProfessionDefinition* ProfessionDefinition, FLxProfessionLearnCheckResult& OutCheckResult) const
{
	if (ProfessionDefinition == nullptr)
	{
		return false;
	}

	auto* Transaction = GetItemManager()->GetTransaction();
	if (Transaction == nullptr)
	{
		return ProfessionDefinition->GetAttributeRequirements().IsEmpty();
	}

	for (const FLxProfessionAttributeRequirement& AttributeRequirement : ProfessionDefinition->GetAttributeRequirements())
	{
		float AttributeValue = 0.f;
		if (!Transaction->QueryCharacterAttributeValue(AttributeRequirement.AttributeIDTag, AttributeValue)
			|| AttributeValue < AttributeRequirement.MinValue)
		{
			OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::AttributeNotSatisfied;
			OutCheckResult.FailedRequirementTag = AttributeRequirement.AttributeIDTag;
			return false;
		}
	}

	return true;
}

bool ULxManagedProfessionModule::CheckStateRequirements(ULxProfessionDefinition* ProfessionDefinition, FLxProfessionLearnCheckResult& OutCheckResult) const
{
	if (ProfessionDefinition == nullptr)
	{
		return false;
	}

	auto* Transaction = GetItemManager()->GetTransaction();
	if (Transaction == nullptr)
	{
		return ProfessionDefinition->GetStateRequirements().IsEmpty();
	}

	for (const FLxProfessionStateRequirement& StateRequirement : ProfessionDefinition->GetStateRequirements())
	{
		FGameplayTagContainer StateTags;
		if (!Transaction->GetStateTagsByCategory(StateRequirement.StateCategoryTag, StateTags)
			|| !StateTags.HasTagExact(StateRequirement.StateTag))
		{
			OutCheckResult.FailureReason = ELxProfessionLearnFailureReason::StateNotSatisfied;
			OutCheckResult.FailedRequirementTag = StateRequirement.StateTag;
			return false;
		}
	}

	return true;
}

void ULxManagedProfessionModule::BuildInfluenceResults(ULxProfessionDefinition* ProfessionDefinition, TArray<FLxProfessionInfluenceResult>& OutInfluenceResults) const
{
	OutInfluenceResults.Reset();
	if (ProfessionDefinition == nullptr)
	{
		return;
	}

	for (const FLxProfessionInfluenceRule& InfluenceRule : ProfessionDefinition->GetInfluenceRules())
	{
		const FLxProfessionRuntimeData* SourceProfessionData = FindProfessionRuntimeData(InfluenceRule.SourceProfessionIDTag);
		if (SourceProfessionData == nullptr || SourceProfessionData->Level < InfluenceRule.RequiredSourceLevel)
		{
			continue;
		}

		FLxProfessionInfluenceResult InfluenceResult;
		InfluenceResult.Rule = InfluenceRule;
		InfluenceResult.SourceProfessionLevel = SourceProfessionData->Level;
		OutInfluenceResults.Add(InfluenceResult);
	}
}

float ULxManagedProfessionModule::CalculateTotalEffectScale(const TArray<FLxProfessionInfluenceResult>& InfluenceResults)
{
	float TotalEffectScale = 1.f;
	for (const FLxProfessionInfluenceResult& InfluenceResult : InfluenceResults)
	{
		if (FMath::IsFinite(InfluenceResult.Rule.EffectScale) && InfluenceResult.Rule.EffectScale >= 0.f)
		{
			TotalEffectScale = static_cast<float>(FMath::Min(static_cast<double>(MAX_flt),
				static_cast<double>(TotalEffectScale) * InfluenceResult.Rule.EffectScale));
		}
	}

	return TotalEffectScale;
}
