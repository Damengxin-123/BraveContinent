#include "LxManagedBuffModule.h"
#include "LxCharacterItemManagementComponent.h"

#include "LxARPG/LxSource/Model/Effect/DataType/LxEffectTypes.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 将效果包来源转换为 Buff 组件内部的粗粒度来源分类。 */
	ELxCharacterEntrySource ManagedConvertEffectSourceToEntrySource(ELxEffectPackageSource InEffectSource)
	{
		switch (InEffectSource)
		{
		case ELxEffectPackageSource::Backpack:
			return ELxCharacterEntrySource::Backpack;
		case ELxEffectPackageSource::Equipment:
			return ELxCharacterEntrySource::Equipment;
		case ELxEffectPackageSource::Buff:
			return ELxCharacterEntrySource::Buff;
		case ELxEffectPackageSource::Skill:
			return ELxCharacterEntrySource::Skill;
		case ELxEffectPackageSource::Profession:
			return ELxCharacterEntrySource::Profession;
		case ELxEffectPackageSource::CharacterDefault:
			return ELxCharacterEntrySource::CharacterDefault;
		default:
			return ELxCharacterEntrySource::Other;
		}
	}

	/** 将 Buff 组件内部来源分类转换为效果来源类型，供旧 AddBuff 入口生成完整来源上下文。 */
	ELxEffectPackageSource ManagedConvertEntrySourceToEffectSource(ELxCharacterEntrySource InEntrySource)
	{
		switch (InEntrySource)
		{
		case ELxCharacterEntrySource::Backpack:
			return ELxEffectPackageSource::Backpack;
		case ELxCharacterEntrySource::Equipment:
			return ELxEffectPackageSource::Equipment;
		case ELxCharacterEntrySource::Buff:
			return ELxEffectPackageSource::Buff;
		case ELxCharacterEntrySource::Skill:
			return ELxEffectPackageSource::Skill;
		case ELxCharacterEntrySource::Profession:
			return ELxEffectPackageSource::Profession;
		case ELxCharacterEntrySource::CharacterDefault:
			return ELxEffectPackageSource::CharacterDefault;
		default:
			return ELxEffectPackageSource::Other;
		}
	}

	/** 生成旧入口使用的稳定来源键，兼容按模块大类添加和移除 Buff 的现有流程。 */
	FName ManagedMakeEntrySourceKey(ELxCharacterEntrySource InEntrySource)
	{
		return FName(*StaticEnum<ELxCharacterEntrySource>()->GetNameStringByValue(static_cast<int64>(InEntrySource)));
	}

	/** 从效果来源上下文生成可撤回的具体来源键。 */
	FName ManagedMakeBuffSourceKey(const FLxEffectSourceContext& InSourceContext)
	{
		return InSourceContext.MakeSourceKey();
	}

	/** 减少指定键对应的引用次数，返回实际减少的数量。 */
	int32 ManagedRemoveSourceKeyReference(TMap<FName, int32>& SourceKeyReferenceCounts, FName SourceKey, int32 ReferenceCount)
	{
		if (SourceKey.IsNone() || ReferenceCount <= 0)
		{
			return 0;
		}

		int32* SourceKeyReferenceCount = SourceKeyReferenceCounts.Find(SourceKey);
		if (SourceKeyReferenceCount == nullptr || *SourceKeyReferenceCount <= 0)
		{
			return 0;
		}

		const int32 RemovedReferenceCount = FMath::Min(*SourceKeyReferenceCount, ReferenceCount);
		*SourceKeyReferenceCount -= RemovedReferenceCount;
		if (*SourceKeyReferenceCount <= 0)
		{
			SourceKeyReferenceCounts.Remove(SourceKey);
		}
		return RemovedReferenceCount;
	}
}

ULxManagedBuffModule::ULxManagedBuffModule()
{
}

void ULxManagedBuffModule::OnModuleInitialize()
{
	if (m_bBuffInitialized)
	{
		return;
	}

	if (!m_pOwnerCharacter)
	{
		m_pOwnerCharacter = GetCharacterOwner();
	}

	m_bBuffInitialized = true;
}

void ULxManagedBuffModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedBuffModule, ReplicatedBuffList);
}

void ULxManagedBuffModule::OnModuleShutdown()
{
	ClearBuffs();
}

ULxBuff* ULxManagedBuffModule::AddBuff(FGameplayTag InBuffIDTag, float InEffectProportion, float InDurationOverride, ELxCharacterEntrySource InEntrySource)
{
	FLxEffectSourceContext SourceContext;
	SourceContext.SourceType = ManagedConvertEntrySourceToEffectSource(InEntrySource);
	SourceContext.SourceName = ManagedMakeEntrySourceKey(InEntrySource);
	return AddBuffFromSourceContext(InBuffIDTag, InEffectProportion, InDurationOverride, SourceContext);
}

ULxBuff* ULxManagedBuffModule::AddBuffFromSourceContext(FGameplayTag InBuffIDTag, float InEffectProportion,
	float InDurationOverride, const FLxEffectSourceContext& InSourceContext, bool bMaintainBySource)
{
	if (!InBuffIDTag.IsValid() || !FMath::IsFinite(InDurationOverride))
	{
		return nullptr;
	}

	const ELxCharacterEntrySource EntrySource = ManagedConvertEffectSourceToEntrySource(InSourceContext.SourceType);
	const FName SourceKey = ManagedMakeBuffSourceKey(InSourceContext);

	if (!m_bBuffInitialized)
	{
		InitializeModule(GetItemManager());
	}

	if (FLxManagedBuffRuntimeInfo* ExistingRuntimeInfo = FindFirstRuntimeInfoByTagID(InBuffIDTag, bMaintainBySource ? SourceKey : NAME_None))
	{
		if (ExistingRuntimeInfo->BuffLogic != nullptr)
		{
			// 同一来源重复提交维持请求时不重复创建或增加引用。
			if (bMaintainBySource) return ExistingRuntimeInfo->BuffLogic;
			int32& SourceReferenceCount = ExistingRuntimeInfo->SourceReferenceCounts.FindOrAdd(EntrySource);
			++SourceReferenceCount;
			int32& SourceKeyReferenceCount = ExistingRuntimeInfo->SourceKeyReferenceCounts.FindOrAdd(SourceKey);
			++SourceKeyReferenceCount;

			ExistingRuntimeInfo->EffectProportion = InEffectProportion;
			if (InDurationOverride >= 0.f)
			{
				ExistingRuntimeInfo->RemainingDuration = InDurationOverride;
				ExistingRuntimeInfo->EndWorldTime = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.00) + InDurationOverride;
				ExistingRuntimeInfo->BuffLogic->SetRemainingDuration(ExistingRuntimeInfo->RemainingDuration);
			}
			auto* Refreshed = ExistingRuntimeInfo->BuffLogic.Get();
			SyncReplicatedBuffList();
			OnDataChange.Broadcast();
			return Refreshed;
		}
	}

	ULxItemBase* NewItem = ULxItemBase::CreateItemObject(this, FLxItemQuote(InBuffIDTag, 1));
	ULxBuff* NewBuffLogic = Cast<ULxBuff>(NewItem);
	if (NewBuffLogic == nullptr || !NewBuffLogic->ItemIsValid())
	{
		return nullptr;
	}

	FLxManagedBuffRuntimeInfo RuntimeInfo;
	RuntimeInfo.BuffLogic = NewBuffLogic;
	RuntimeInfo.BuffIDTag = InBuffIDTag;
	RuntimeInfo.AddedWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	RuntimeInfo.EffectProportion = InEffectProportion;
	RuntimeInfo.bMaintainedBySource = bMaintainBySource;
	RuntimeInfo.RemainingDuration = InDurationOverride;
	RuntimeInfo.EndWorldTime = InDurationOverride < 0.00f ? -1.00 : RuntimeInfo.AddedWorldTime + InDurationOverride;
	RuntimeInfo.SourceReferenceCounts.Add(EntrySource, 1);
	RuntimeInfo.SourceKeyReferenceCounts.Add(SourceKey, 1);
	NewBuffLogic->SetRemainingDuration(RuntimeInfo.RemainingDuration);
	m_vBuffRuntimeInfos.Add(RuntimeInfo);

	OnBuffAdded.Broadcast(NewBuffLogic);
	SyncReplicatedBuffList();
	OnDataChange.Broadcast();
	return NewBuffLogic;
}

bool ULxManagedBuffModule::RemoveBuff(ULxBuff* InBuffLogic)
{
	if (InBuffLogic == nullptr)
	{
		return false;
	}

	for (int32 Index = m_vBuffRuntimeInfos.Num() - 1; Index >= 0; --Index)
	{
		FLxManagedBuffRuntimeInfo& RuntimeInfo = m_vBuffRuntimeInfos[Index];
		if (RuntimeInfo.BuffLogic != InBuffLogic)
		{
			continue;
		}

		m_vBuffRuntimeInfos.RemoveAt(Index);
		OnBuffRemoved.Broadcast(InBuffLogic);
		SyncReplicatedBuffList();
		OnDataChange.Broadcast();
		return true;
	}

	return false;
}

int32 ULxManagedBuffModule::RemoveBuffSourceReferenceByTagID(FGameplayTag InBuffIDTag, ELxCharacterEntrySource InEntrySource, int32 InReferenceCount)
{
	if (!InBuffIDTag.IsValid() || InReferenceCount <= 0)
	{
		return 0;
	}

	int32 RemovedCount = 0;
	for (int32 Index = m_vBuffRuntimeInfos.Num() - 1; Index >= 0; --Index)
	{
		FLxManagedBuffRuntimeInfo& RuntimeInfo = m_vBuffRuntimeInfos[Index];
		if (RuntimeInfo.BuffIDTag != InBuffIDTag)
		{
			continue;
		}

		int32* SourceReferenceCount = RuntimeInfo.SourceReferenceCounts.Find(InEntrySource);
		if (SourceReferenceCount == nullptr || *SourceReferenceCount <= 0)
		{
			continue;
		}

		const int32 RemovedReferenceCount = FMath::Min(*SourceReferenceCount, InReferenceCount);
		*SourceReferenceCount -= RemovedReferenceCount;
		RemovedCount += RemovedReferenceCount;
		ManagedRemoveSourceKeyReference(RuntimeInfo.SourceKeyReferenceCounts, ManagedMakeEntrySourceKey(InEntrySource), RemovedReferenceCount);

		if (*SourceReferenceCount <= 0)
		{
			RuntimeInfo.SourceReferenceCounts.Remove(InEntrySource);
		}

		if (GetTotalSourceReferenceCount(RuntimeInfo) <= 0)
		{
			ULxBuff* BuffLogic = RuntimeInfo.BuffLogic;
			m_vBuffRuntimeInfos.RemoveAt(Index);
			OnBuffRemoved.Broadcast(BuffLogic);
		}
		break;
	}

	if (RemovedCount > 0)
	{
		SyncReplicatedBuffList();
		OnDataChange.Broadcast();
	}

	return RemovedCount;
}

int32 ULxManagedBuffModule::RemoveBuffSourceReferencesBySourceContext(const FLxEffectSourceContext& InSourceContext)
{
	const FName SourceKey = ManagedMakeBuffSourceKey(InSourceContext);
	if (SourceKey.IsNone())
	{
		return 0;
	}

	const ELxCharacterEntrySource EntrySource = ManagedConvertEffectSourceToEntrySource(InSourceContext.SourceType);
	int32 RemovedCount = 0;
	for (int32 Index = m_vBuffRuntimeInfos.Num() - 1; Index >= 0; --Index)
	{
		FLxManagedBuffRuntimeInfo& RuntimeInfo = m_vBuffRuntimeInfos[Index];
		const int32 SourceKeyReferenceCount = RuntimeInfo.SourceKeyReferenceCounts.FindRef(SourceKey);
		if (SourceKeyReferenceCount <= 0)
		{
			continue;
		}

		RemovedCount += ManagedRemoveSourceKeyReference(RuntimeInfo.SourceKeyReferenceCounts, SourceKey, SourceKeyReferenceCount);
		int32* SourceReferenceCount = RuntimeInfo.SourceReferenceCounts.Find(EntrySource);
		if (SourceReferenceCount != nullptr)
		{
			*SourceReferenceCount -= SourceKeyReferenceCount;
			if (*SourceReferenceCount <= 0)
			{
				RuntimeInfo.SourceReferenceCounts.Remove(EntrySource);
			}
		}

		if (GetTotalSourceReferenceCount(RuntimeInfo) <= 0)
		{
			ULxBuff* BuffLogic = RuntimeInfo.BuffLogic;
			m_vBuffRuntimeInfos.RemoveAt(Index);
			OnBuffRemoved.Broadcast(BuffLogic);
		}
	}

	if (RemovedCount > 0)
	{
		SyncReplicatedBuffList();
		OnDataChange.Broadcast();
	}

	return RemovedCount;
}

void ULxManagedBuffModule::ClearBuffs()
{
	if (m_vBuffRuntimeInfos.IsEmpty())
	{
		return;
	}

	TArray<TObjectPtr<ULxBuff>> RemovedBuffs;
	for (FLxManagedBuffRuntimeInfo& RuntimeInfo : m_vBuffRuntimeInfos)
	{
		RemovedBuffs.Add(RuntimeInfo.BuffLogic);
	}

	m_vBuffRuntimeInfos.Reset();

	for (ULxBuff* RemovedBuff : RemovedBuffs)
	{
		OnBuffRemoved.Broadcast(RemovedBuff);
	}
	SyncReplicatedBuffList();
	OnDataChange.Broadcast();
}

void ULxManagedBuffModule::GetActiveBuffs(TArray<ULxBuff*>& OutBuffList) const
{
	OutBuffList.Reset();
	for (const FLxManagedBuffRuntimeInfo& RuntimeInfo : m_vBuffRuntimeInfos)
	{
		if (RuntimeInfo.BuffLogic != nullptr && RuntimeInfo.BuffLogic->ItemIsValid())
		{
			OutBuffList.Add(RuntimeInfo.BuffLogic);
		}
	}
}

float ULxManagedBuffModule::GetBuffEffectProportion(ULxBuff* InBuffLogic) const
{
	const FLxManagedBuffRuntimeInfo* RuntimeInfo = FindRuntimeInfo(InBuffLogic);
	return RuntimeInfo != nullptr ? RuntimeInfo->EffectProportion : 1.f;
}

void ULxManagedBuffModule::SyncReplicatedBuffList()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	ReplicatedBuffList.Reset();
	for (const FLxManagedBuffRuntimeInfo& RuntimeInfo : m_vBuffRuntimeInfos)
	{
		if (RuntimeInfo.BuffLogic == nullptr || !RuntimeInfo.BuffLogic->ItemIsValid()
			|| !RuntimeInfo.BuffIDTag.IsValid())
		{
			continue;
		}

		FLxManagedReplicatedBuffRuntimeInfo ReplicatedBuffInfo;
		ReplicatedBuffInfo.BuffIDTag = RuntimeInfo.BuffIDTag;
		ReplicatedBuffInfo.RemainingDuration = RuntimeInfo.RemainingDuration;
		ReplicatedBuffList.Add(ReplicatedBuffInfo);
	}
}

void ULxManagedBuffModule::ApplyReplicatedBuffList()
{
	m_vBuffRuntimeInfos.Reset();

	for (const FLxManagedReplicatedBuffRuntimeInfo& ReplicatedBuffInfo : ReplicatedBuffList)
	{
		if (!ReplicatedBuffInfo.BuffIDTag.IsValid())
		{
			continue;
		}

		ULxBuff* BuffLogic = Cast<ULxBuff>(ULxItemBase::CreateItemObject(
			this, FLxItemQuote(ReplicatedBuffInfo.BuffIDTag, 1)));
		if (BuffLogic == nullptr || !BuffLogic->ItemIsValid())
		{
			continue;
		}

		FLxManagedBuffRuntimeInfo RuntimeInfo;
		RuntimeInfo.BuffLogic = BuffLogic;
		RuntimeInfo.BuffIDTag = ReplicatedBuffInfo.BuffIDTag;
		RuntimeInfo.RemainingDuration = ReplicatedBuffInfo.RemainingDuration;
		RuntimeInfo.SourceReferenceCounts.Add(ELxCharacterEntrySource::Other, 1);
		RuntimeInfo.SourceKeyReferenceCounts.Add(FName(*ReplicatedBuffInfo.BuffIDTag.ToString()), 1);
		BuffLogic->SetRemainingDuration(RuntimeInfo.RemainingDuration);
		m_vBuffRuntimeInfos.Add(RuntimeInfo);
	}

	OnDataChange.Broadcast();
}

void ULxManagedBuffModule::OnRep_ReplicatedBuffList()
{
	ApplyReplicatedBuffList();
}

const FLxManagedBuffRuntimeInfo* ULxManagedBuffModule::FindRuntimeInfo(ULxBuff* InBuffLogic) const
{
	for (const FLxManagedBuffRuntimeInfo& RuntimeInfo : m_vBuffRuntimeInfos)
	{
		if (RuntimeInfo.BuffLogic == InBuffLogic)
		{
			return &RuntimeInfo;
		}
	}
	return nullptr;
}

FLxManagedBuffRuntimeInfo* ULxManagedBuffModule::FindFirstRuntimeInfoByTagID(FGameplayTag InBuffIDTag, FName MaintainedSourceKey)
{
	for (FLxManagedBuffRuntimeInfo& RuntimeInfo : m_vBuffRuntimeInfos)
	{
		if (RuntimeInfo.BuffIDTag == InBuffIDTag
			&& (MaintainedSourceKey.IsNone() ? !RuntimeInfo.bMaintainedBySource
				: RuntimeInfo.bMaintainedBySource && RuntimeInfo.SourceKeyReferenceCounts.Contains(MaintainedSourceKey)))
		{
			return &RuntimeInfo;
		}
	}
	return nullptr;
}

int32 ULxManagedBuffModule::GetTotalSourceReferenceCount(const FLxManagedBuffRuntimeInfo& InRuntimeInfo) const
{
	int32 TotalReferenceCount = 0;
	for (const TPair<ELxCharacterEntrySource, int32>& SourceReferencePair : InRuntimeInfo.SourceReferenceCounts)
	{
		TotalReferenceCount += SourceReferencePair.Value;
	}
	return TotalReferenceCount;
}
