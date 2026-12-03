#include "LxCharacterQuestModule.h"

#include "GameFramework/Actor.h"
#include "LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxCharacterProfessionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/StaticDataSystem/LxGlobalStaticDataManager.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 从当前游戏实例读取系列，已加载的任务不会重复读盘。 */
	ULxQuestSeriesAsset* FindPlayerQuestSeries(UWorld* World, FGameplayTag Id)
	{
		auto* Game = ULxGameInstanceSubsystem::GetInstance(World);
		auto* Manager = Game ? Game->GetGlobalStaticDataManager() : nullptr;
		auto* Quests = Manager ? Manager->GetQuestStaticDataModule() : nullptr;
		return Quests && Quests->ContainsQuestSeries(Id) ? Quests->LoadQuestSeries(Id) : nullptr;
	}

	/** 历史存档的系列移除后仍保留记录，但不会继续计数或发奖。 */
	const FLxQuestNodeDefinition* FindPlayerQuest(UWorld* World, FGameplayTag SeriesId, FGameplayTag Id)
	{
		const auto* Series = FindPlayerQuestSeries(World, SeriesId);
		return Series ? Series->FindQuestNode(Id) : nullptr;
	}
}

ELxQuestRuntimeState ULxCharacterQuestModule::GetQuestState(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	const FLxQuestRuntimeRecord* Record = FindQuestRecord(QuestSeriesId, QuestId);
	return Record ? Record->State : ELxQuestRuntimeState::NotAccepted;
}

bool ULxCharacterQuestModule::CanAcceptQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	if (!IsQuestIdentityValid(QuestSeriesId, QuestId)
		|| GetQuestState(QuestSeriesId, QuestId) != ELxQuestRuntimeState::NotAccepted)
	{
		return false;
	}

	const auto* Series = FindPlayerQuestSeries(GetWorld(), QuestSeriesId);
	// 无法取得实际任务配置时禁止接取，避免绕过前置任务限制。
	if (!Series || !Series->ContainsQuestNode(QuestId))
	{
		return false;
	}

	for (const FGameplayTag& PredecessorId : Series->GetDirectPredecessorQuestIds(QuestId))
	{
		if (!Series->ContainsQuestNode(PredecessorId) || !IsQuestCompleted(QuestSeriesId, PredecessorId))
		{
			return false;
		}
	}
	return true;
}

bool ULxCharacterQuestModule::AcceptDialogueQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
{
	if (!CanModifyQuestState() || !CanAcceptQuest(QuestSeriesId, QuestId))
	{
		return false;
	}

	const auto* Definition = FindPlayerQuest(GetWorld(), QuestSeriesId, QuestId);
	if (!Definition) return false;
	FLxQuestRuntimeRecord& NewRecord = QuestRecords.AddDefaulted_GetRef();
	NewRecord.QuestSeriesId = QuestSeriesId;
	NewRecord.QuestId = QuestId;
	NewRecord.State = Definition->Goal == ELxQuestGoal::Dialogue
		? ELxQuestRuntimeState::ReadyToSubmit : ELxQuestRuntimeState::InProgress;
	RefreshItemGoals();
	BroadcastQuestProgressChanged();
	return true;
}

void ULxCharacterQuestModule::RecordFieldKill(int32 Tier, bool bElite)
{
	if (Tier > 0) UpdateGoals(Tier, bElite, {});
}

void ULxCharacterQuestModule::RecordItemUse(FGameplayTag Item)
{
	if (Item.IsValid()) UpdateGoals(0, false, Item);
}

void ULxCharacterQuestModule::RefreshItemGoals()
{
	UpdateGoals(0, false, {});
}

void ULxCharacterQuestModule::UpdateGoals(int32 KillTier, bool bElite, FGameplayTag UsedItem)
{
	if (!CanModifyQuestState() || !GetCharacterOwner()) return;
	const auto* Data = GetCharacterOwner()->GetCharacterDataTransferComponent();
	if (!Data) return;
	bool bChanged = false;
	TArray<ULxItemSlotData*> Backpack, Equipped;
	bool bReadSlots = false;
	for (auto& Record : QuestRecords)
	{
		if (Record.State != ELxQuestRuntimeState::InProgress) continue;
		const auto* Def = FindPlayerQuest(GetWorld(), Record.QuestSeriesId, Record.QuestId);
		if (!Def || Def->GoalCount <= 0) continue;
		int64 Count = Record.GoalProgress;
		if (KillTier > 0)
		{
			if (KillTier != Def->FieldTier || (Def->Goal != ELxQuestGoal::FieldKill
				&& !(bElite && Def->Goal == ELxQuestGoal::EliteKill))) continue;
			++Count;
		}
		else if (UsedItem.IsValid())
		{
			if (Def->Goal != ELxQuestGoal::Use || !Def->GoalItems.Contains(UsedItem)) continue;
			++Count;
		}
		else if (Def->Goal == ELxQuestGoal::Collect || Def->Goal == ELxQuestGoal::Equip)
		{
			// 同一次背包事件只取一份槽位视图，穿戴目标只读装备栏。
			if (!bReadSlots)
			{
				Data->GetAllBackpackItems(Backpack);
				Data->GetAllEquipment(Equipped);
				bReadSlots = true;
			}
			Count = 0;
			for (auto* ItemSlot : Def->Goal == ELxQuestGoal::Equip ? Equipped : Backpack)
			{
				if (ItemSlot && ItemSlot->IsValid() && Def->GoalItems.Contains(ItemSlot->GetItem()->ItemIDTag()))
					Count += ItemSlot->GetItem()->ItemCount();
			}
		}
		else continue;
		const int32 Progress = static_cast<int32>(FMath::Clamp<int64>(Count, 0, Def->GoalCount));
		if (Progress != Record.GoalProgress || Progress == Def->GoalCount)
		{
			Record.GoalProgress = Progress;
			if (Progress == Def->GoalCount) Record.State = ELxQuestRuntimeState::ReadyToSubmit;
			bChanged = true;
		}
	}
	if (bChanged) BroadcastQuestProgressChanged();
}

bool ULxCharacterQuestModule::CanSubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	return IsQuestIdentityValid(QuestSeriesId, QuestId)
		&& GetQuestState(QuestSeriesId, QuestId) == ELxQuestRuntimeState::ReadyToSubmit;
}

bool ULxCharacterQuestModule::SubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
{
	if (!CanModifyQuestState() || bSubmittingQuest || !CanSubmitQuest(QuestSeriesId, QuestId))
	{
		return false;
	}

	FLxQuestRuntimeRecord* Record = FindQuestRecord(QuestSeriesId, QuestId);
	if (!Record)
	{
		return false;
	}

	const auto* Def = FindPlayerQuest(GetWorld(), QuestSeriesId, QuestId);
	auto* Character = GetCharacterOwner();
	auto* Jobs = Character ? Character->GetCharacterProfessionComponent() : nullptr;
	if (!Def || (Def->RewardProfession.IsValid() && (!Jobs || !Jobs->GetProfessionDefinition(Def->RewardProfession)))
		|| (Def->CombatExperience > 0 && !Jobs)) return false;

	// 背包按整批处理。失败时保留可提交状态，腾出空间后可再次领取。
	TGuardValue<bool> Guard(bSubmittingQuest, true);
	if (!Def->RewardItemList.IsEmpty() && (!Character || !LxSafeItemOperations::GrantBackpackItems(
		this, Character->GetCharacterBackpackComponent(), Def->RewardItemList))) return false;
	// 发奖可能触发背包事件，重新获取记录，避免继续使用可扩容数组的旧地址。
	FindQuestRecord(QuestSeriesId, QuestId)->State = ELxQuestRuntimeState::Completed;
	if (Def->RewardProfession.IsValid()) Jobs->GrantProfession(Def->RewardProfession, 1, true);
	if (Def->CombatExperience > 0) Jobs->AddProfessionExperienceByType(ELxProfessionType::Combat, Def->CombatExperience);
	BroadcastQuestProgressChanged();
	return true;
}

bool ULxCharacterQuestModule::IsQuestCompleted(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	return GetQuestState(QuestSeriesId, QuestId) == ELxQuestRuntimeState::Completed;
}

void ULxCharacterQuestModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULxCharacterQuestModule, QuestRecords, COND_OwnerOnly);
}

bool ULxCharacterQuestModule::IsQuestIdentityValid(const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId)
{
	return QuestSeriesId.IsValid() && QuestId.IsValid()
		&& QuestSeriesId != QuestId && QuestId.MatchesTag(QuestSeriesId);
}

FLxQuestRuntimeRecord* ULxCharacterQuestModule::FindQuestRecord(
	const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId)
{
	return QuestRecords.FindByPredicate([&QuestSeriesId, &QuestId](const FLxQuestRuntimeRecord& Record)
	{
		return Record.QuestSeriesId == QuestSeriesId && Record.QuestId == QuestId;
	});
}

const FLxQuestRuntimeRecord* ULxCharacterQuestModule::FindQuestRecord(
	const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId) const
{
	return QuestRecords.FindByPredicate([&QuestSeriesId, &QuestId](const FLxQuestRuntimeRecord& Record)
	{
		return Record.QuestSeriesId == QuestSeriesId && Record.QuestId == QuestId;
	});
}

bool ULxCharacterQuestModule::CanModifyQuestState() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor == nullptr || OwnerActor->HasAuthority();
}

void ULxCharacterQuestModule::BroadcastQuestProgressChanged()
{
	OnQuestProgressChanged.Broadcast();
	OnDataChange.Broadcast();
}

void ULxCharacterQuestModule::OnRep_QuestRecords()
{
	BroadcastQuestProgressChanged();
}

bool ULxCharacterQuestModule::RestoreQuestSaveData(const TArray<FLxQuestRuntimeRecord>& InRecords, bool bApply)
{
	if (!CanModifyQuestState() || bSubmittingQuest)
	{
		return false;
	}
	TSet<FGameplayTag> QuestIds;
	for (const FLxQuestRuntimeRecord& Record : InRecords)
	{
		if (!IsQuestIdentityValid(Record.QuestSeriesId, Record.QuestId)
			|| QuestIds.Contains(Record.QuestId) || Record.GoalProgress < 0
			|| static_cast<uint8>(Record.State) > static_cast<uint8>(ELxQuestRuntimeState::Completed))
		{
			return false;
		}
		QuestIds.Add(Record.QuestId);
	}
	if (!bApply)
	{
		return true;
	}
	QuestRecords = InRecords;
	BroadcastQuestProgressChanged();
	return true;
}
