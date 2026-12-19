#include "LxManagedQuestModule.h"
#include "LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxProfessionDefinition.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/StaticDataSystem/LxGlobalStaticDataManager.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** 从当前游戏实例读取系列，已加载的任务不会重复读盘。 */
	ULxQuestSeriesAsset* ManagedFindPlayerQuestSeries(UWorld* World, FGameplayTag Id)
	{
		auto* Game = ULxGameInstanceSubsystem::GetInstance(World);
		auto* Manager = Game ? Game->GetGlobalStaticDataManager() : nullptr;
		auto* Quests = Manager ? Manager->GetQuestStaticDataModule() : nullptr;
		return Quests && Quests->ContainsQuestSeries(Id) ? Quests->LoadQuestSeries(Id) : nullptr;
	}

	/** 历史存档的系列移除后仍保留记录，但不会继续计数或发奖。 */
	const FLxQuestNodeDefinition* ManagedFindPlayerQuest(UWorld* World, FGameplayTag SeriesId, FGameplayTag Id)
	{
		const auto* Series = ManagedFindPlayerQuestSeries(World, SeriesId);
		return Series ? Series->FindQuestNode(Id) : nullptr;
	}
}

TArray<FLxQuestRuntimeRecord> ULxManagedQuestModule::GetAllQuestRecords() const
{
	return QuestRecords.FilterByPredicate([World = GetWorld()](const FLxQuestRuntimeRecord& Record)
	{
		return !ULxQuestStaticDataModule::IsSeriesDetached(World, Record.QuestSeriesId);
	});
}

ELxQuestRuntimeState ULxManagedQuestModule::GetQuestState(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	// 存档中未挂接的任务不能参与交互、刷怪、称号或提交判定。
	if (ULxQuestStaticDataModule::IsSeriesDetached(GetWorld(), QuestSeriesId)) return ELxQuestRuntimeState::NotAccepted;
	const FLxQuestRuntimeRecord* Record = FindQuestRecord(QuestSeriesId, QuestId);
	if (Record && Record->State == ELxQuestRuntimeState::ReadyToSubmit && !Record->bConfirmedCraftProgress)
	{
		const auto* Definition = ManagedFindPlayerQuest(GetWorld(), QuestSeriesId, QuestId);
		if (Definition && Definition->Goal == ELxQuestGoal::Craft) return ELxQuestRuntimeState::InProgress;
	}
	return Record ? Record->State : ELxQuestRuntimeState::NotAccepted;
}

bool ULxManagedQuestModule::CanAcceptQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	if (!IsQuestIdentityValid(QuestSeriesId, QuestId)
		|| GetQuestState(QuestSeriesId, QuestId) != ELxQuestRuntimeState::NotAccepted)
	{
		return false;
	}

	const auto* Series = ManagedFindPlayerQuestSeries(GetWorld(), QuestSeriesId);
	// 无法取得实际任务配置时禁止接取，避免绕过前置任务限制。
	const FLxQuestNodeDefinition* Definition = Series ? Series->FindQuestNode(QuestId) : nullptr;
	if (!Definition)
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
	for (const FLxQuestPrerequisite& Required : Definition->CompletedQuestPrerequisites)
	{
		if (!IsQuestCompleted(Required.SeriesId, Required.QuestId)
			|| !ManagedFindPlayerQuest(GetWorld(), Required.SeriesId, Required.QuestId)) return false;
	}
	if (Definition->MinimumCompletedQuestCount > 0)
	{
		TSet<FGameplayTag> Completed;
		for (const FLxQuestPrerequisite& Candidate : Definition->CountedQuestPrerequisites)
		{
			if (IsQuestCompleted(Candidate.SeriesId, Candidate.QuestId)
				&& ManagedFindPlayerQuest(GetWorld(), Candidate.SeriesId, Candidate.QuestId))
				Completed.Add(Candidate.QuestId);
		}
		if (Completed.Num() < Definition->MinimumCompletedQuestCount) return false;
	}
	if (Definition->bRequireLearnedModifierRune)
	{
		const auto* Runes = GetItemManager()->GetTransaction();
		if (!Runes || !Runes->GetLearnedRunes().ContainsByPredicate([](const FLxRuneDisplayData& Rune)
		{
			return Rune.Category == ELxRuneCategory::DamageModifier || Rune.Category == ELxRuneCategory::EffectModifier;
		})) return false;
	}
	if (Definition->AnyLearnedProfessions.IsEmpty() && Definition->MinimumCombatProfessionLevel <= 0) return true;
	const auto* Jobs = GetItemManager()->GetTransaction();
	if (!Jobs) return false;
	TArray<FLxProfessionRuntimeData> Learned;
	Jobs->GetLearnedProfessions(Learned);
	if (!Definition->AnyLearnedProfessions.IsEmpty()
		&& !Learned.ContainsByPredicate([Definition](const FLxProfessionRuntimeData& Job)
		{
			return Definition->AnyLearnedProfessions.Contains(Job.ProfessionIDTag);
		})) return false;
	return Definition->MinimumCombatProfessionLevel <= 0
		|| Learned.ContainsByPredicate([Jobs, Definition](const FLxProfessionRuntimeData& Job)
		{
			const auto* JobDefinition = Jobs->GetProfessionDefinition(Job.ProfessionIDTag);
			return JobDefinition && JobDefinition->GetProfessionType() == ELxProfessionType::Combat
				&& Job.Level >= Definition->MinimumCombatProfessionLevel;
		});
}

bool ULxManagedQuestModule::AcceptDialogueQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
{
	if (!CanModifyQuestState() || !CanAcceptQuest(QuestSeriesId, QuestId))
	{
		return false;
	}

	const auto* Definition = ManagedFindPlayerQuest(GetWorld(), QuestSeriesId, QuestId);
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

void ULxManagedQuestModule::RecordFieldKill(int32 Tier, bool bElite, FGameplayTag MonsterKind)
{
	if (Tier > 0 || MonsterKind.IsValid()) UpdateGoals(Tier, bElite, {}, MonsterKind);
}

void ULxManagedQuestModule::RecordItemUse(FGameplayTag Item, FGuid ActionInstanceId)
{
	if (Item.IsValid()) UpdateGoals(0, false, Item, {}, false, ActionInstanceId);
}

void ULxManagedQuestModule::RecordCraftedItem(FGameplayTag Item, int32 Quantity)
{
	if (!Item.IsValid() || Quantity <= 0 || !CanModifyQuestState()) return;
	bool bChanged = false;
	for (FLxQuestRuntimeRecord& Record : QuestRecords)
	{
		if (Record.State != ELxQuestRuntimeState::InProgress
			&& (Record.State != ELxQuestRuntimeState::ReadyToSubmit || Record.bConfirmedCraftProgress)) continue;
		const auto* Definition = ManagedFindPlayerQuest(GetWorld(), Record.QuestSeriesId, Record.QuestId);
		if (!Definition || Definition->Goal != ELxQuestGoal::Craft || Definition->GoalCount <= 0 || !Definition->MatchesItem(Item)) continue;
		const int64 Prior = Record.bConfirmedCraftProgress ? Record.GoalProgress : 0;
		Record.GoalProgress = static_cast<int32>(FMath::Min<int64>(Prior + Quantity, Definition->GoalCount));
		Record.bConfirmedCraftProgress = true;
		Record.State = Record.GoalProgress == Definition->GoalCount
			? ELxQuestRuntimeState::ReadyToSubmit : ELxQuestRuntimeState::InProgress;
		bChanged = true;
	}
	if (bChanged) BroadcastQuestProgressChanged();
}

void ULxManagedQuestModule::RefreshItemGoals()
{
	if (bSubmittingQuest) return;
	UpdateGoals(0, false, {});
}

void ULxManagedQuestModule::UpdateGoals(int32 KillTier, bool bElite, FGameplayTag UsedItem, FGameplayTag MonsterKind, bool bDeliveryOnly,
	FGuid ActionInstanceId)
{
	if (!CanModifyQuestState() || !GetItemManager()) return;
	const auto* Data = GetItemManager()->GetTransaction();
	if (!Data) return;
	bool bChanged = false;
	TArray<ULxItemSlotData*> Backpack, Equipped;
	bool bReadSlots = false;
	for (auto& Record : QuestRecords)
	{
		if (Record.State != ELxQuestRuntimeState::InProgress && Record.State != ELxQuestRuntimeState::ReadyToSubmit) continue;
		const auto* Def = ManagedFindPlayerQuest(GetWorld(), Record.QuestSeriesId, Record.QuestId);
		if (!Def || Def->GoalCount <= 0) continue;
		if ((bDeliveryOnly || Record.State == ELxQuestRuntimeState::ReadyToSubmit) && Def->Goal != ELxQuestGoal::Deliver) continue;
		int64 Count = Record.GoalProgress;
		if (KillTier > 0 || MonsterKind.IsValid())
		{
			if (Def->Goal == ELxQuestGoal::MonsterKill)
			{
				if (!Def->MatchesMonster(MonsterKind)) continue;
			}
			else if (KillTier <= 0 || KillTier != Def->FieldTier || (Def->Goal != ELxQuestGoal::FieldKill
				&& !(bElite && Def->Goal == ELxQuestGoal::EliteKill))) continue;
			++Count;
		}
		else if (UsedItem.IsValid())
		{
			if (Def->Goal != ELxQuestGoal::Use || !Def->MatchesItem(UsedItem)) continue;
			if (Def->SourceInstanceQuestId.IsValid())
			{
				const auto* Source = FindQuestRecord(Record.QuestSeriesId, Def->SourceInstanceQuestId);
				if (!Source || !ActionInstanceId.IsValid() || Source->ActionInstanceId != ActionInstanceId) continue;
			}
			if (ActionInstanceId.IsValid()) Record.ActionInstanceId = ActionInstanceId;
			++Count;
		}
		else if (Def->Goal == ELxQuestGoal::Collect || Def->Goal == ELxQuestGoal::Equip || Def->Goal == ELxQuestGoal::Deliver)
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
				if (ItemSlot && ItemSlot->IsValid()
					&& (Def->Goal != ELxQuestGoal::Deliver || ItemSlot->ItemIsLeave())
					&& Def->MatchesItem(ItemSlot->GetItem()->ItemIDTag()))
					Count += ItemSlot->GetItem()->ItemCount();
			}
		}
		else continue;
		const int32 Progress = static_cast<int32>(FMath::Clamp<int64>(Count, 0, Def->GoalCount));
		const auto State = Progress == Def->GoalCount ? ELxQuestRuntimeState::ReadyToSubmit : ELxQuestRuntimeState::InProgress;
		if (Progress != Record.GoalProgress || State != Record.State)
		{
			Record.GoalProgress = Progress;
			Record.State = State;
			bChanged = true;
		}
	}
	if (bChanged) BroadcastQuestProgressChanged();
}

bool ULxManagedQuestModule::CanSubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	return IsQuestIdentityValid(QuestSeriesId, QuestId)
		&& GetQuestState(QuestSeriesId, QuestId) == ELxQuestRuntimeState::ReadyToSubmit;
}

bool ULxManagedQuestModule::SubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId)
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

	const auto* Def = ManagedFindPlayerQuest(GetWorld(), QuestSeriesId, QuestId);
	auto* Character = GetOwner();
	auto* Jobs = GetItemManager()->GetTransaction();
	if (!Def || (Def->RewardProfession.IsValid() && (!Jobs || !Jobs->GetProfessionDefinition(Def->RewardProfession)))
		|| (Def->CombatExperience > 0 && !Jobs)) return false;

	// 背包按整批处理。失败时保留可提交状态，腾出空间后可再次领取。
	TGuardValue<bool> Guard(bSubmittingQuest, true);
	const bool bDeliver = Def->Goal == ELxQuestGoal::Deliver;
	if (bDeliver && Def->GoalCount <= 0) return false;
	if ((bDeliver || !Def->RewardItemList.IsEmpty()) && (!Character || !GetItemManager()->SettleQuest(
		this, Def->RewardItemList, bDeliver ? Def->GoalCount : 0,
		[Def](FGameplayTag Item) { return Def->MatchesItem(Item); }))) return false;
	// 发奖可能触发背包事件，重新获取记录，避免继续使用可扩容数组的旧地址。
	Record = FindQuestRecord(QuestSeriesId, QuestId);
	Record->State = ELxQuestRuntimeState::Completed;
	if (Def->Goal == ELxQuestGoal::Deliver) Record->GoalProgress = Def->GoalCount;
	UpdateGoals(0, false, {});
	if (Def->RewardProfession.IsValid()) Jobs->GrantProfession(Def->RewardProfession, 1, true);
	if (Def->CombatExperience > 0) Jobs->AddProfessionExperienceByType(ELxProfessionType::Combat, Def->CombatExperience);
	BroadcastQuestProgressChanged();
	return true;
}

bool ULxManagedQuestModule::IsQuestCompleted(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const
{
	return GetQuestState(QuestSeriesId, QuestId) == ELxQuestRuntimeState::Completed;
}

void ULxManagedQuestModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ULxManagedQuestModule, QuestRecords, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ULxManagedQuestModule, ReputationSpent, COND_OwnerOnly);
}

int32 ULxManagedQuestModule::GetReputation(ELxReputationFaction Faction) const
{
	/** 以固定任务标识保存声望来源，存量任务记录可以直接结算。 */
	struct FGrant { ELxReputationFaction Faction; const TCHAR* Quest; int32 Points; };
	using F = ELxReputationFaction;
	static const FGrant Grants[] = {
		{F::City, TEXT("任务.拓荒者入籍.Q_001_05_交付"), 20},
		{F::City, TEXT("任务.篝火新筑.Q_005_05"), 50},
		{F::City, TEXT("任务.裂隙封印之战.Q_006_05"), 80},
		{F::Adventurers, TEXT("任务.拓荒者入籍.Q_001_02"), 20},
		{F::Adventurers, TEXT("任务.白石城民生委托.南坡巡猎"), 30},
		{F::Adventurers, TEXT("任务.裂隙封印之战.Q_006_05"), 60},
		{F::Tavern, TEXT("任务.烟火主城.烟火百业结算"), 30},
		{F::Smiths, TEXT("任务.烟火主城.烟火百业结算"), 30},
		{F::Smiths, TEXT("任务.白石城民生委托.爆破匠委托"), 20},
		{F::Mages, TEXT("任务.古代遗迹寻秘.Q_004_04"), 30},
		{F::Mages, TEXT("任务.白石城民生委托.遗迹文献考据"), 20},
		{F::Church, TEXT("任务.进阶职业试炼.圣堂受戒"), 30}
	};
	const int32 Index = static_cast<int32>(Faction);
	if (Faction == F::None || Faction >= F::Count) return 0;
	const auto* Player = Cast<ALxPlayerCharacter>(GetCharacterOwner());
	const bool bHuman = Player && Player->GetCharacterRace() == ELxCharacterRaceType::Human;
	int32 Points = 0;
	for (const auto& Grant : Grants)
		if (Faction == Grant.Faction && QuestRecords.ContainsByPredicate([&Grant, World = GetWorld()](const FLxQuestRuntimeRecord& Record)
			{
				return Record.State == ELxQuestRuntimeState::Completed && Record.QuestId.GetTagName() == FName(Grant.Quest)
					&& !ULxQuestStaticDataModule::IsSeriesDetached(World, Record.QuestSeriesId);
			}))
			Points += Grant.Points + (bHuman ? Grant.Points / 10 : 0);
	// 旧系列停用时不把历史兑换变成负债，职业本身的声望惩罚仍单独计算。
	Points = FMath::Max(0, Points - (ReputationSpent.IsValidIndex(Index) ? ReputationSpent[Index] : 0));
	if (Faction == F::Church && Player && GetItemManager()->GetTransaction()
		&& GetItemManager()->GetTransaction()->HasProfession(FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.召唤师.亡灵法师"), false)))
		Points -= 50;
	return Points;
}

FText ULxManagedQuestModule::GetHonorTitle() const
{
	const auto Quest = FGameplayTag::RequestGameplayTag(TEXT("任务.篝火新筑.Q_005_05"), false);
	const auto Series = FGameplayTag::RequestGameplayTag(TEXT("任务.篝火新筑"), false);
	return IsQuestCompleted(Series, Quest) ? NSLOCTEXT("CivicRecord", "Citizen", "主城荣誉市民") : FText::GetEmpty();
}

FText ULxManagedQuestModule::GetCivicRecordText() const
{
	TArray<FText> Lines;
	if (!GetHonorTitle().IsEmpty()) Lines.Add(GetHonorTitle());
	for (int32 Index = 1; Index < static_cast<int32>(ELxReputationFaction::Count); ++Index)
		Lines.Add(FText::Format(NSLOCTEXT("CivicRecord", "Faction", "{0}  {1}"),
			StaticEnum<ELxReputationFaction>()->GetDisplayNameTextByValue(Index),
			FText::AsNumber(GetReputation(static_cast<ELxReputationFaction>(Index)))));
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

bool ULxManagedQuestModule::SpendReputation(ELxReputationFaction Faction, int32 Amount)
{
	if (!CanModifyQuestState() || Amount <= 0 || GetReputation(Faction) < Amount) return false;
	ReputationSpent.SetNum(static_cast<int32>(ELxReputationFaction::Count));
	ReputationSpent[static_cast<int32>(Faction)] += Amount;
	if (auto* Owner = GetOwner()) Owner->ForceNetUpdate();
	return true;
}

void ULxManagedQuestModule::RefundReputation(ELxReputationFaction Faction, int32 Amount)
{
	const int32 Index = static_cast<int32>(Faction);
	if (CanModifyQuestState() && ReputationSpent.IsValidIndex(Index) && Amount > 0)
		ReputationSpent[Index] = FMath::Max(0, ReputationSpent[Index] - Amount);
}

bool ULxManagedQuestModule::RestoreReputationSpent(const TArray<int32>& Values, bool bApply)
{
	if (Values.Num() > static_cast<int32>(ELxReputationFaction::Count)
		|| Values.ContainsByPredicate([](int32 Value) { return Value < 0 || Value > 100000; })) return false;
	if (bApply) ReputationSpent = Values;
	return true;
}

bool ULxManagedQuestModule::IsQuestIdentityValid(const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId)
{
	return QuestSeriesId.IsValid() && QuestId.IsValid()
		&& QuestSeriesId != QuestId && QuestId.MatchesTag(QuestSeriesId);
}

FLxQuestRuntimeRecord* ULxManagedQuestModule::FindQuestRecord(
	const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId)
{
	return QuestRecords.FindByPredicate([&QuestSeriesId, &QuestId](const FLxQuestRuntimeRecord& Record)
	{
		return Record.QuestSeriesId == QuestSeriesId && Record.QuestId == QuestId;
	});
}

const FLxQuestRuntimeRecord* ULxManagedQuestModule::FindQuestRecord(
	const FGameplayTag& QuestSeriesId, const FGameplayTag& QuestId) const
{
	return QuestRecords.FindByPredicate([&QuestSeriesId, &QuestId](const FLxQuestRuntimeRecord& Record)
	{
		return Record.QuestSeriesId == QuestSeriesId && Record.QuestId == QuestId;
	});
}

bool ULxManagedQuestModule::CanModifyQuestState() const
{
	const AActor* OwnerActor = GetOwner();
	return OwnerActor == nullptr || OwnerActor->HasAuthority();
}

void ULxManagedQuestModule::BroadcastQuestProgressChanged()
{
	OnQuestProgressChanged.Broadcast();
	OnDataChange.Broadcast();
}

void ULxManagedQuestModule::OnRep_QuestRecords()
{
	BroadcastQuestProgressChanged();
}

bool ULxManagedQuestModule::RestoreQuestSaveData(const TArray<FLxQuestRuntimeRecord>& InRecords, bool bApply)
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
	for (FLxQuestRuntimeRecord& Record : QuestRecords)
	{
		if (Record.bConfirmedCraftProgress || Record.State == ELxQuestRuntimeState::Completed) continue;
		const auto* Definition = ManagedFindPlayerQuest(GetWorld(), Record.QuestSeriesId, Record.QuestId);
		if (Definition && Definition->Goal == ELxQuestGoal::Craft)
		{
			Record.State = ELxQuestRuntimeState::InProgress;
			Record.GoalProgress = 0;
		}
	}
	// 此时背包已经恢复，装备栏随后恢复。只重新核对待交付的库存。
	UpdateGoals(0, false, {}, {}, true);
	BroadcastQuestProgressChanged();
	return true;
}
