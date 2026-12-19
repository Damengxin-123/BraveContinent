#include "LxCharacterItemManagementComponent.h"
#include "LxManagedItemSaveModule.h"

#include "LxCharacterDataTransactionComponent.h"
#include "LxManagedExchange.h"
#include "GameFramework/Actor.h"
#include "LxManagedBackpackModule.h"
#include "LxManagedEquipmentModule.h"
#include "LxManagedSkillBackpackModule.h"
#include "LxManagedBuffModule.h"
#include "LxManagedProfessionModule.h"
#include "LxManagedQuestModule.h"

ULxCharacterDataTransactionComponent* ULxCharacterItemManagementComponent::GetTransaction() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
}

void ULxCharacterItemManagementComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
}

void ULxCharacterItemManagementComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	RegisterReplicatedModules();
}

ULxCharacterItemManagementComponent::ULxCharacterItemManagementComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;

	Manufacturing = CreateDefaultSubobject<ULxManagedManufacturingModule>(TEXT("物品制造模块"));
	ItemSave = CreateDefaultSubobject<ULxManagedItemSaveModule>(TEXT("物品存档模块"));
	BackpackModule = CreateDefaultSubobject<ULxManagedBackpackModule>(TEXT("背包模块"));
	EquipmentModule = CreateDefaultSubobject<ULxManagedEquipmentModule>(TEXT("装备模块"));
	SkillBackpackModule = CreateDefaultSubobject<ULxManagedSkillBackpackModule>(TEXT("技能背包模块"));
	BuffModule = CreateDefaultSubobject<ULxManagedBuffModule>(TEXT("Buff模块"));
	ProfessionModule = CreateDefaultSubobject<ULxManagedProfessionModule>(TEXT("职业模块"));
	QuestModule = CreateDefaultSubobject<ULxManagedQuestModule>(TEXT("任务模块"));
}

void ULxCharacterItemManagementComponent::BaseComponentInitialize()
{
	if (bContentInitialized)
	{
		return;
	}

	bContentInitialized = true;
	// 手动初始化可能早于网络就绪，两个入口均按对象去重注册。
	RegisterReplicatedModules();
	Manufacturing->InitializeModule(this);
	ItemSave->InitializeModule(this);
	if (BackpackModule) BackpackModule->InitializeModule(this);
	if (EquipmentModule) EquipmentModule->InitializeModule(this);
	if (SkillBackpackModule) SkillBackpackModule->InitializeModule(this);
	if (BuffModule) BuffModule->InitializeModule(this);
	if (ProfessionModule) ProfessionModule->InitializeModule(this);
	if (QuestModule) QuestModule->InitializeModule(this);
	BackpackModule->OnDataChange.AddUObject(this, &ThisClass::HandleBackpackChanged);
	BackpackModule->OnItemUsed.AddUObject(this, &ThisClass::HandleBackpackItemUsed);
	EquipmentModule->OnDataChange.AddUObject(this, &ThisClass::HandleEquipmentChanged);
	BuffModule->OnDataChange.AddUObject(this, &ThisClass::HandleBuffsChanged);
	SkillBackpackModule->OnDataChange.AddUObject(this, &ThisClass::HandleSkillsChanged);
	SkillBackpackModule->OnRuneSkillSubmitted.AddUObject(this, &ThisClass::HandleRuneResult);
	ProfessionModule->OnProfessionChanged.AddUObject(this, &ThisClass::HandleProfessionsChanged);
	QuestModule->OnQuestProgressChanged.AddUObject(this, &ThisClass::HandleQuestsChanged);
	bModulesReady = true;
	HandleEquipmentChanged();
	HandleProfessionsChanged();
	HandleBuffsChanged();
	HandleBackpackChanged();
}

void ULxCharacterItemManagementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bModulesReady = false;
	Manufacturing->ShutdownModule();
	ItemSave->ShutdownModule();
	bContentInitialized = false;
	BackpackModule->OnDataChange.RemoveAll(this);
	BackpackModule->OnItemUsed.RemoveAll(this);
	EquipmentModule->OnDataChange.RemoveAll(this);
	BuffModule->OnDataChange.RemoveAll(this);
	SkillBackpackModule->OnDataChange.RemoveAll(this);
	SkillBackpackModule->OnRuneSkillSubmitted.RemoveAll(this);
	ProfessionModule->OnProfessionChanged.RemoveAll(this);
	QuestModule->OnQuestProgressChanged.RemoveAll(this);
	if (QuestModule) QuestModule->ShutdownModule();
	if (ProfessionModule) ProfessionModule->ShutdownModule();
	if (BuffModule) BuffModule->ShutdownModule();
	if (SkillBackpackModule) SkillBackpackModule->ShutdownModule();
	if (EquipmentModule) EquipmentModule->ShutdownModule();
	if (BackpackModule) BackpackModule->ShutdownModule();
	Super::EndPlay(EndPlayReason);
}

void ULxCharacterItemManagementComponent::ServerAddBackpackItems_Implementation(const TArray<FLxItemQuote>& InItems)
{
	// 专用服的物品来源由服务端交互、奖励和结算决定。
	if (!GetOwner() || GetOwner()->GetNetMode() == NM_DedicatedServer) return;
	if (BackpackModule != nullptr)
	{
		BackpackModule->AddItemList(InItems);
	}
}

void ULxCharacterItemManagementComponent::RegisterReplicatedModules()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}

	const ELifetimeCondition PersonalData = GetOwner()->GetNetMode() == NM_DedicatedServer ? COND_OwnerOnly : COND_None;
	if (!IsReplicatedSubObjectRegistered(BackpackModule)) AddReplicatedSubObject(BackpackModule, PersonalData);
	if (!IsReplicatedSubObjectRegistered(EquipmentModule)) AddReplicatedSubObject(EquipmentModule);
	if (!IsReplicatedSubObjectRegistered(SkillBackpackModule)) AddReplicatedSubObject(SkillBackpackModule, PersonalData);
	if (!IsReplicatedSubObjectRegistered(BuffModule)) AddReplicatedSubObject(BuffModule);
	if (!IsReplicatedSubObjectRegistered(ProfessionModule)) AddReplicatedSubObject(ProfessionModule, PersonalData);
	if (!IsReplicatedSubObjectRegistered(QuestModule)) AddReplicatedSubObject(QuestModule, PersonalData);
}

void ULxCharacterItemManagementComponent::ServerCommitRuneSkill_Implementation(const FLxRuneSkillRecipe& Recipe, FGuid RequestId)
{
	if (!RequestId.IsValid() || !SkillBackpackModule || !GetOwner() || !GetOwner()->HasAuthority()) return;
	const FText Error = SkillBackpackModule->CommitRuneSkill(Recipe);
	ClientRuneSkillCommitted(RequestId, Error);
}

void ULxCharacterItemManagementComponent::ClientRuneSkillCommitted_Implementation(FGuid RequestId, const FText& Error)
{
	if (SkillBackpackModule) SkillBackpackModule->OnRuneSkillSubmitted.Broadcast(RequestId, Error);
}

void ULxCharacterItemManagementComponent::HandleBackpackChanged()
{
	if (!bModulesReady) return;
	SkillBackpackModule->ScheduleRuneIntake();
	QuestModule->RefreshItemGoals();
	if (auto* Transaction = GetTransaction())
	{
		Transaction->OnBackpackChanged.Broadcast();
		if (Transaction->OnBackpackItemChanged.IsBound())
		{
			TArray<ULxItemSlotData*> Values;
			Transaction->GetAllBackpackItems(Values);
			Transaction->OnBackpackItemChanged.Broadcast(Values);
		}
	}
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleEquipmentChanged()
{
	if (!bModulesReady) return;
	if (auto* T = GetTransaction()) T->RefreshItemEntries(ELxCharacterEntrySource::Equipment);
	QuestModule->RefreshItemGoals();
	if (auto* Transaction = GetTransaction()) Transaction->OnEquipmentChanged.Broadcast();
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleSkillsChanged()
{
	if (!bModulesReady) return;

	if (auto* Transaction = GetTransaction())
	{
		Transaction->OnSkillsChanged.Broadcast();
		if (Transaction->OnSkillBackpackChanged.IsBound())
		{
			TArray<ULxItemSlotData*> Values;
			Transaction->GetAllSkillItemSlots(Values);
			Transaction->OnSkillBackpackChanged.Broadcast(Values);
		}
	}
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleBuffsChanged()
{
	if (!bModulesReady) return;
	if (auto* T = GetTransaction()) T->RefreshItemEntries(ELxCharacterEntrySource::Buff);
	if (auto* Transaction = GetTransaction())
	{
		Transaction->OnBuffsChanged.Broadcast();
		if (Transaction->OnBuffChanged.IsBound())
		{
			TArray<ULxBuff*> Values;
			Transaction->GetActiveBuffs(Values);
			Transaction->OnBuffChanged.Broadcast(Values);
		}
	}
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleProfessionsChanged()
{
	if (!bModulesReady) return;
	if (auto* T = GetTransaction()) T->RefreshItemEntries(ELxCharacterEntrySource::Profession);
	if (auto* Transaction = GetTransaction())
	{
		Transaction->OnProfessionsChanged.Broadcast();
		Transaction->OnProfessionChanged.Broadcast();
	}
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleQuestsChanged()
{
	if (!bModulesReady) return;

	if (auto* Transaction = GetTransaction())
	{
		Transaction->OnQuestsChanged.Broadcast();
		Transaction->OnQuestProgressChanged.Broadcast();
	}
	OnDataChange.Broadcast();
}

void ULxCharacterItemManagementComponent::HandleRuneResult(FGuid Id, const FText& Error)
{
	if (auto* Transaction = GetTransaction()) Transaction->OnRuneSkillSubmitted.Broadcast(Id, Error);
}

const TArray<TObjectPtr<ULxItemSlotData>>& ULxCharacterItemManagementComponent::BackpackSlots() const
{
	return BackpackModule->GetAllItems();
}

void ULxCharacterItemManagementComponent::BeginEquipmentBatch()
{
	BackpackModule->BeginSafeItemBatch();
}

void ULxCharacterItemManagementComponent::EndEquipmentBatch()
{
	BackpackModule->EndSafeItemBatch();
}

bool ULxCharacterItemManagementComponent::SpendMaterials(UObject* Source, const TArray<FLxItemQuote>& Cost, const FLxItemQuote* Reward)
{
	return Reward ? LxManagedExchange::ExchangeBackpackItems(Source, BackpackModule, Cost, *Reward)
		: LxManagedExchange::SpendBackpackItems(Source, BackpackModule, Cost);
}

bool ULxCharacterItemManagementComponent::SettleQuest(UObject* Source, const TArray<FLxItemQuote>& Rewards, int32 Count,
	TFunctionRef<bool(FGameplayTag)> Matches)
{
	return LxManagedExchange::ExchangeBackpackRewards(Source, BackpackModule, Rewards, Count, Matches);
}

void ULxCharacterItemManagementComponent::ServerCraft_Implementation(ELxEquipmentCraftOperation Operation, FGuid ID,
	ULxInteractableComponent* NPC, int32 NodeIndex, int32 Revision, int32 EntryIndex, const FLxEquipmentSaveRecord& ExpectedState)
{
	if (bModulesReady) Manufacturing->ServerCraft(Operation, ID, NPC, NodeIndex, Revision, EntryIndex, ExpectedState);
}

void ULxCharacterItemManagementComponent::ClientCraftResult_Implementation(const FLxEquipmentCraftResult& Result)
{
	Manufacturing->ClientCraftResult(Result);
}
