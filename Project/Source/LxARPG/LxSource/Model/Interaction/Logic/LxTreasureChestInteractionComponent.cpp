#include "LxTreasureChestInteractionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/World/Spawn/LxActorSpawnQueueSubsystem.h"
#include "LxSource/World/InteractionObjects/LxBreakableComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxRuneEconomy.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxInteractionSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxInteractionSaveHelpers.h"

#include "GameFramework/Actor.h"
#include "Dom/JsonObject.h"
#include "LxInteractableComponent.h"
#include "LxInteractionNode.h"
#include "Misc/SecureHash.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxChestInteractionActor.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxGroundLootActor.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 稀有度由普通到神话，未设置的旧物品使用普通档。 */
	int32 GetRarityIndex(ELxItemRarityType Rarity)
	{
		return FMath::Clamp(static_cast<int32>(Rarity) - 1, 0, 5);
	}

	/** 收集房主已加载的内容物品，离线和在线共用同一候选列表。 */
	void BuildChestItemTiers(TArray<FGameplayTag> (&Tiers)[6])
	{
		const auto AddToPool = [&Tiers](const auto& Definitions)
		{
			for (const auto& Entry : Definitions)
			{
				const FName Rune = LxRuneEconomy::ReadScroll(Entry.Key);
				if (!Rune.IsNone() && !LxRuneEconomy::Chest().Contains(Rune)) continue;
				if (Entry.Value.ItemCountMax > 0 && Entry.Key != LxTag_Item_Material_ChestKey)
					Tiers[GetRarityIndex(Entry.Value.ItemRarity)].Add(Entry.Key);
			}
		};
		AddToPool(LxItemConfig::GetEquipmentItemMap());
		AddToPool(LxItemConfig::GetConsumableItemMap());
		AddToPool(LxItemConfig::GetMaterialItemMap());
	}

	/** 账号服务暂不可用时，沿用原有的离线抽取规则。 */
	TArray<FLxItemQuote> RollChestItems(const TArray<FGameplayTag> (&Tiers)[6], ELxItemRarityType ChestRarity,
		int32 Count, bool bCanFindKeys, float Luck)
	{
		// 每档均有正权重。更稀有的箱子逐级把权重从低档移向高档。
		constexpr int32 Weights[6][6] = {
			{7000, 2300, 550, 120, 25, 5},
			{5300, 3250, 1130, 250, 60, 10},
			{3400, 3500, 2300, 620, 150, 30},
			{1900, 3000, 3100, 1500, 420, 80},
			{950, 1850, 3000, 2650, 1250, 300},
			{400, 1050, 2150, 3100, 2400, 900}
		};
		const int32* Row = Weights[GetRarityIndex(ChestRarity)];
		int32 Adjusted[6] = {};
		int32 TotalWeight = 0;
		for (int32 Tier = 0; Tier < UE_ARRAY_COUNT(Tiers); ++Tier)
		{
			if (Tiers[Tier].IsEmpty()) continue;
			// 幸运为零时沿用原概率。高档物品随幸运提升，避免挤掉已有低档候选。
			Adjusted[Tier] = FMath::RoundToInt(Row[Tier] * (1.00f + Luck * Tier / 500.00f));
			TotalWeight += Adjusted[Tier];
		}
		TArray<FLxItemQuote> Loot;
		if (TotalWeight == 0) return Loot;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (bCanFindKeys && FMath::FRand() < 0.10f && LxItemConfig::GetItemData(LxTag_Item_Material_ChestKey))
			{
				Loot.Emplace(LxTag_Item_Material_ChestKey, 1);
				continue;
			}
			int32 Roll = FMath::RandHelper(TotalWeight);
			for (int32 Tier = 0; Tier < UE_ARRAY_COUNT(Tiers); ++Tier)
			{
				if (Tiers[Tier].IsEmpty()) continue;
				Roll -= Adjusted[Tier];
				if (Roll >= 0) continue;
				Loot.Emplace(Tiers[Tier][FMath::RandHelper(Tiers[Tier].Num())], 1);
				break;
			}
		}
		return Loot;
	}
}

ULxTreasureChestInteractionComponent::ULxTreasureChestInteractionComponent()
{
	InteractionActionType = ELxInteractionActionType::TreasureChest;
	const TCHAR* Names[] = {TEXT("普通"), TEXT("高级"), TEXT("稀有"), TEXT("传说"), TEXT("史诗"), TEXT("神话")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
	{
		const FString Name = FString(TEXT("搜索")) + Names[Index];
		const FString Path = FString::Printf(TEXT("/Game/项目内容/功能资产/音效/宝箱/%s.%s"), *Name, *Name);
		ConstructorHelpers::FObjectFinder<USoundBase> Sound(*Path);
		if (Sound.Succeeded()) SearchSounds.Add(static_cast<ELxItemRarityType>(Index + 1), Sound.Object);
	}
}

bool ULxTreasureChestInteractionComponent::CapturePersistentData(FLxInteractionFeatureSaveRecord& OutRecord) const
{
	if (!Super::CapturePersistentData(OutRecord)) return false;
	OutRecord.ContainerSlotCount = TreasureChestItemSlotList.Num();
	if (!LxInteractionSaveHelpers::CaptureSlots(TreasureChestItemSlotList, OutRecord.ItemSlots)) return false;
	OutRecord.ChestRevealedSlots = RevealedSlotCount;
	OutRecord.bChestLootGenerated = bTreasureChestInitialized;
	OutRecord.bChestBroken = bChestBroken;
	OutRecord.bCompletionBroadcasted = bCompletionBroadcasted;
	return true;
}

void ULxTreasureChestInteractionComponent::ResetForBossSpawn()
{
	auto* Chest = Cast<ALxChestInteractionActor>(GetOwner());
	if (!Chest || !Chest->HasAuthority() || !GetOwnerInteractionNode()) return;
	FLxInteractionFeatureSaveRecord Fresh;
	Fresh.DataVersion = 1;
	Fresh.NodeID = GetOwnerInteractionNode()->GetPersistentNodeID();
	Fresh.InteractionType = InteractionActionType;
	Fresh.InteractionState = ELxInteractionDataState::Interactable;
	Fresh.ContainerSlotCount = 0;
	Fresh.ChestRevealedSlots = 0;
	if (RestorePersistentData(Fresh)) Chest->Breakable->RestoreBrokenState(false);
}

bool ULxTreasureChestInteractionComponent::RestorePersistentData(const FLxInteractionFeatureSaveRecord& InRecord)
{
	if (!CanRestorePersistentData(InRecord)) return false;
	PendingLootRequest.Invalidate();
	TArray<FLxInteractionItemSaveRecord> Records;
	if (!LxInteractionSaveHelpers::ReadItemSlots(InRecord, Records)) return false;
	TArray<TObjectPtr<ULxItemSlotData>> RestoredSlots;
	const bool bLegacy = InRecord.ChestRevealedSlots == INDEX_NONE;
	const int32 SlotCount = bLegacy ? FMath::Max(TreasureChestItemList.Num(), InRecord.ContainerSlotCount) : InRecord.ContainerSlotCount;
	if (!LxInteractionSaveHelpers::BuildRestoredSlots(this, Records, SlotCount,
		ELxItemSlotType::TreasureChest, RestoredSlots)) return false;
	DestroyBrokenLoot();
	for (ULxItemSlotData* Slot : TreasureChestItemSlotList)
	{
		if (Slot) Slot->OnItemDataChanged.RemoveAll(this);
	}
	TreasureChestItemSlotList = MoveTemp(RestoredSlots);
	for (ULxItemSlotData* Slot : TreasureChestItemSlotList)
	{
		Slot->OnItemDataChanged.AddUObject(this, &ULxTreasureChestInteractionComponent::HandleTreasureChestSlotChanged);
	}
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SearchTimer);
	SearchingPlayer.Reset();
	bTreasureChestInitialized = InRecord.bChestLootGenerated || (bLegacy && (SlotCount > 0 || !Records.IsEmpty()));
	bChestBroken = InRecord.bChestBroken;
	RevealedSlotCount = bLegacy ? TreasureChestItemSlotList.Num()
		: FMath::Clamp(InRecord.ChestRevealedSlots, 0, TreasureChestItemSlotList.Num());
	bCompletionBroadcasted = InRecord.bCompletionBroadcasted
		|| InRecord.InteractionState == ELxInteractionDataState::Finished;
	if (ALxChestInteractionActor* Chest = Cast<ALxChestInteractionActor>(GetOwner()))
		Chest->RestoreChestAppearance(bTreasureChestInitialized, bChestBroken);
	Super::RestorePersistentData(InRecord);
	if (bChestBroken)
	{
		RevealedSlotCount = 0;
		if (!bCompletionBroadcasted) SetTreasureChestState(ELxInteractionDataState::NotInteractable);
		SpawnBrokenLoot(false);
	}
	RefreshTreasureChestSlots();
	OnTreasureChestStateChanged.Broadcast(GetInteractionState());
	return true;
}

void ULxTreasureChestInteractionComponent::ApplyConfig(const FLxTreasureChestInteractionConfig& InConfig)
{
	TreasureChestItemList = InConfig.ItemList;
	AcquireCompletionLimit = FMath::Max(0, InConfig.AcquireCompletionLimit);
	ChestRarity = InConfig.ChestRarity;
	MinLootSlots = FMath::Clamp(InConfig.MinLootSlots, 1, 24);
	MaxLootSlots = FMath::Clamp(InConfig.MaxLootSlots, MinLootSlots, 24);
	RequiredKey = InConfig.RequiredKey;
}

void ULxTreasureChestInteractionComponent::OnInitializeInteractionFeature_Implementation()
{
	Super::OnInitializeInteractionFeature_Implementation();
	if (AActor* OwnerActor = GetOwner())
	{
		if (!OwnerActor->HasAuthority())
		{
			// 服务端读档后的库存可能先于节点绑定到达，客户端只能重放服务器快照。
			ApplyReplicatedTreasureChestSlots();
			return;
		}
		OwnerActor->SetReplicates(true);
	}
}

void ULxTreasureChestInteractionComponent::OnShutdownInteractionFeature_Implementation()
{
	PendingLootRequest.Invalidate();
	DestroyBrokenLoot();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SearchTimer);
	SearchingPlayer.Reset();
	Super::OnShutdownInteractionFeature_Implementation();
}

void ULxTreasureChestInteractionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ULxTreasureChestInteractionComponent, ReplicatedSearch);
}

bool ULxTreasureChestInteractionComponent::ExecuteInteraction_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	if (!Super::ExecuteInteraction_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	if (NeedsUnlock()) return true;
	AActor* Owner = GetOwner();
	if (!Owner) return false;
	if (Owner->HasAuthority()) return OpenForPlayer(PlayerInteractionComponent, false);
	const ALxPlayerCharacter* Player = PlayerInteractionComponent->GetPlayerCharacter();
	ALxPlayerController* Controller = Player ? Cast<ALxPlayerController>(Player->GetController()) : nullptr;
	if (!Controller) return false;
	Controller->ServerRequestChestOpen(Owner, GetRuntimeNodeIndex(), GetInteractionTreeRevision(), false);
	return true;
}

bool ULxTreasureChestInteractionComponent::OpenForPlayer(ULxPlayerInteractionModule* Player, bool bUseKey)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Player || bOpening || PendingLootRequest.IsValid() || bChestBroken
		|| GetInteractionState() == ELxInteractionDataState::Finished) return false;
	if (SearchingPlayer.IsValid() && SearchingPlayer != Player)
	{
		if (SearchingPlayer->IsInteractableComponentInRange(GetInteractableComponent())) return false;
		CloseForPlayer(SearchingPlayer.Get());
	}
	TGuardValue<bool> OpeningGuard(bOpening, true);
	if (NeedsUnlock())
	{
		const ALxPlayerCharacter* Character = Player->GetPlayerCharacter();
		ULxCharacterDataTransactionComponent* Backpack = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (!bUseKey || !Backpack || !Backpack->RemoveItemList({FLxItemQuote(RequiredKey, 1)})) return false;
	}
	SearchingPlayer = Player;
	InitializeTreasureChestSlots(false, Player->GetPlayerCharacter());
	SetTreasureChestState(ELxInteractionDataState::Interacting);
	ScheduleSearch();
	return true;
}

void ULxTreasureChestInteractionComponent::CloseForPlayer(ULxPlayerInteractionModule* Player)
{
	if (!Player || !GetOwner() || !GetOwner()->HasAuthority() || SearchingPlayer != Player) return;
	ReplicatedSearch.SearchDuration = 0.f;
	GetOwner()->ForceNetUpdate();
	SearchingPlayer.Reset();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SearchTimer);
	if (GetInteractionState() == ELxInteractionDataState::Interacting)
		SetTreasureChestState(ELxInteractionDataState::Interactable);
}

void ULxTreasureChestInteractionComponent::BreakChest()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bTreasureChestInitialized || bOpening || PendingLootRequest.IsValid()) return;
	bChestBroken = true;
	SetTreasureChestState(ELxInteractionDataState::NotInteractable);
	InitializeTreasureChestSlots(true);
}

void ULxTreasureChestInteractionComponent::SpawnBrokenLoot(bool bPlaySound)
{
	AActor* Owner = GetOwner();
	auto* Queue = GetWorld() ? GetWorld()->GetSubsystem<ULxActorSpawnQueueSubsystem>() : nullptr;
	if (!Queue || !Owner || !Owner->HasAuthority() || !bChestBroken || QueuedBrokenLootCount > 0 || !BrokenLootActors.IsEmpty())
		return;
	int32 DropIndex = 0;
	const int32 DropCount = TreasureChestItemSlotList.Num() - GetTakenItemEntryCount();
	for (ULxItemSlotData* Slot : TreasureChestItemSlotList)
	{
		if (!Slot || !Slot->IsValid()) continue;
		if (Queue->Enqueue([Weak = TWeakObjectPtr<ULxTreasureChestInteractionComponent>(this),
			WeakSlot = TWeakObjectPtr<ULxItemSlotData>(Slot), Revision = BrokenLootRevision,
			Index = DropIndex++, DropCount, bPlaySound](UWorld&)
		{
			auto* Chest = Weak.Get();
			if (!Chest || Chest->BrokenLootRevision != Revision) return;
			--Chest->QueuedBrokenLootCount;
			AActor* Source = Chest->GetOwner();
			ULxItemSlotData* CurrentSlot = WeakSlot.Get();
			if (!IsValid(Source) || Source->IsActorBeingDestroyed() || !CurrentSlot || !CurrentSlot->IsValid()) return;
			if (ALxGroundLootActor* Drop = ALxGroundLootActor::SpawnDrop(*Source, Chest->BuildItemQuoteFromSlot(CurrentSlot),
				Index, DropCount, bPlaySound && Chest->BrokenLootActors.IsEmpty(), CurrentSlot, bPlaySound))
			{
				Chest->BrokenLootActors.Add(Drop);
			}
		}))
		{
			++QueuedBrokenLootCount;
		}
	}
}

void ULxTreasureChestInteractionComponent::DestroyBrokenLoot()
{
	++BrokenLootRevision;
	QueuedBrokenLootCount = 0;
	for (const TWeakObjectPtr<ALxGroundLootActor>& Drop : BrokenLootActors)
	{
		if (Drop.IsValid()) Drop->Destroy();
	}
	BrokenLootActors.Reset();
}

void ULxTreasureChestInteractionComponent::ScheduleSearch()
{
	UWorld* World = GetWorld();
	if (!World || !bTreasureChestInitialized || !SearchingPlayer.IsValid() || GetInteractionState() != ELxInteractionDataState::Interacting
		|| World->GetTimerManager().IsTimerActive(SearchTimer)) return;
	constexpr float SearchSeconds[] = {0.40f, 0.65f, 0.95f, 1.35f, 1.85f, 3.00f};
	if (!TreasureChestItemSlotList.IsValidIndex(RevealedSlotCount)) return;
	ULxItemBase* Item = TreasureChestItemSlotList[RevealedSlotCount]->GetItem();
	const float Delay = Item ? SearchSeconds[GetRarityIndex(Item->ItemRarity())] : 0.50f;
	World->GetTimerManager().SetTimer(SearchTimer, this, &ThisClass::RevealNextSlot, Delay, false);
	ReplicatedSearch.SearchStartTime = World->GetTimeSeconds();
	ReplicatedSearch.SearchDuration = Delay;
	GetOwner()->ForceNetUpdate();
}

float ULxTreasureChestInteractionComponent::GetSearchProgress() const
{
	const UWorld* World = GetWorld();
	if (!World || ReplicatedSearch.SearchDuration <= 0.f || !HasPendingSearch()
		|| GetInteractionState() != ELxInteractionDataState::Interacting) return -1.f;
	const AGameStateBase* State = World->GetGameState();
	const double Now = State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	return FMath::Clamp((Now - ReplicatedSearch.SearchStartTime) / ReplicatedSearch.SearchDuration, 0., 1.);
}

void ULxTreasureChestInteractionComponent::RevealNextSlot()
{
	SearchTimer.Invalidate();
	if (!SearchingPlayer.IsValid() || !SearchingPlayer->IsInteractableComponentInRange(GetInteractableComponent()))
	{
		SearchingPlayer.Reset();
		if (GetInteractionState() == ELxInteractionDataState::Interacting)
			SetTreasureChestState(ELxInteractionDataState::Interactable);
		return;
	}
	if (TreasureChestItemSlotList.IsValidIndex(RevealedSlotCount))
	{
		++RevealedSlotCount;
		RefreshTreasureChestSlots();
	}
	ScheduleSearch();
}

void ULxTreasureChestInteractionComponent::PlaySearchSound(ELxItemRarityType Rarity, UObject* WorldContext) const
{
	const ELxItemRarityType Tier = static_cast<ELxItemRarityType>(GetRarityIndex(Rarity) + 1);
	if (USoundBase* Sound = SearchSounds.FindRef(Tier)) UGameplayStatics::PlaySound2D(WorldContext, Sound);
}

void ULxTreasureChestInteractionComponent::GetTreasureChestItemSlotList(TArray<ULxItemSlotData*>& OutTreasureChestSlots) const
{
	OutTreasureChestSlots.Reset();
	for (int32 Index = 0; Index < TreasureChestItemSlotList.Num(); ++Index)
	{
		OutTreasureChestSlots.Add(GetTreasureChestSlotAt(Index));
	}
}

void ULxTreasureChestInteractionComponent::RefreshTreasureChestSlots()
{
	RebuildTreasureChestItemList();
	BroadcastTreasureChestSlotsChanged();
	NotifyFeatureDataChanged();
	SyncReplicatedTreasureChestSlots();
}

void ULxTreasureChestInteractionComponent::SetTreasureChestState(ELxInteractionDataState InState)
{
	SetInteractionState(InState);
	OnTreasureChestStateChanged.Broadcast(GetInteractionState());
}

void ULxTreasureChestInteractionComponent::InitializeTreasureChestSlots(bool bFromBreak, const ALxPlayerCharacter* Player)
{
	if (bTreasureChestInitialized) return;
	if (ChestRarity == ELxItemRarityType::None) { ApplyChestLoot(TreasureChestItemList, bFromBreak); return; }
	float Luck = 0.00f;
	const auto* Transaction = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	FLxScalarAttributeData LuckAttribute;
	if (Transaction && Transaction->GetScalarAttribute(LxTag_Attribute_Loot_Luck, LuckAttribute) && FMath::IsFinite(LuckAttribute.Value))
		Luck = FMath::Clamp(LuckAttribute.Value, 0.00f, 100.00f);
	const int32 Count = FMath::RandRange(MinLootSlots, MaxLootSlots);
	const bool bCanFindKeys = !RequiredKey.IsValid();
	TArray<FGameplayTag> Tiers[6];
	BuildChestItemTiers(Tiers);
	auto* Instance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	auto* Account = Instance ? Instance->GetSubsystem<ULxAccountSyncSubsystem>() : nullptr;
	if (Account && Account->IsAccountOnline() && GetOwner())
	{
		auto Rules = MakeShared<FJsonObject>();
		Rules->SetNumberField(TEXT("tier"), GetRarityIndex(ChestRarity));
		Rules->SetNumberField(TEXT("luck"), Luck);
		Rules->SetNumberField(TEXT("count"), Count);
		if (bCanFindKeys && LxItemConfig::GetItemData(LxTag_Item_Material_ChestKey))
			Rules->SetStringField(TEXT("key"), LxTag_Item_Material_ChestKey.GetTag().ToString());
		TArray<TSharedPtr<FJsonValue>> Pools;
		for (const auto& Tier : Tiers)
		{
			TArray<TSharedPtr<FJsonValue>> Items;
			for (const auto& Tag : Tier) Items.Add(MakeShared<FJsonValueString>(Tag.ToString()));
			Pools.Add(MakeShared<FJsonValueArray>(MoveTemp(Items)));
		}
		Rules->SetArrayField(TEXT("items"), MoveTemp(Pools));
		const auto* Node = GetOwnerInteractionNode();
		const auto* Interaction = GetInteractableComponent();
		const FString OwnerID = Interaction && Interaction->InteractionIDTag.IsValid()
			? Interaction->InteractionIDTag.ToString() : GetOwner()->GetName();
		const FString Identity = OwnerID + TEXT("/") +
			(Node ? Node->GetPersistentNodeID().ToString() : FString::FromInt(GetRuntimeNodeIndex()));
		const FTCHARToUTF8 IdentityUtf8(*Identity);
		FSHAHash Digest;
		FSHA1::HashBuffer(IdentityUtf8.Get(), IdentityUtf8.Length(), Digest.Hash);
		const FGuid RequestID = FGuid::NewGuid();
		PendingLootRequest = RequestID;
		if (Account->RequestWorldReward(TEXT("chest"), Digest.ToString(), Rules,
			[Weak = TWeakObjectPtr<ULxTreasureChestInteractionComponent>(this), RequestID, Count, Luck, bFromBreak, bCanFindKeys]
			(bool bSuccess, TArray<FLxItemQuote> Loot)
		{
			auto* Self = Weak.Get();
			if (!Self || Self->PendingLootRequest != RequestID) return;
			Self->PendingLootRequest.Invalidate();
			if (!bSuccess)
			{
				TArray<FGameplayTag> FallbackTiers[6];
				BuildChestItemTiers(FallbackTiers);
				Loot = RollChestItems(FallbackTiers, Self->ChestRarity, Count, bCanFindKeys, Luck);
			}
			Self->ApplyChestLoot(Loot, bFromBreak);
		})) return;
		PendingLootRequest.Invalidate();
	}
	ApplyChestLoot(RollChestItems(Tiers, ChestRarity, Count, bCanFindKeys, Luck), bFromBreak);
}

void ULxTreasureChestInteractionComponent::ApplyChestLoot(const TArray<FLxItemQuote>& Loot, bool bFromBreak)
{
	if (bTreasureChestInitialized) return;
	constexpr float LossChance[] = {0.45f, 0.36f, 0.28f, 0.21f, 0.14f, 0.08f};
	for (const FLxItemQuote& ItemQuote : Loot)
	{
		if (bFromBreak && FMath::FRand() < LossChance[GetRarityIndex(ChestRarity)]) continue;
		ULxItemBase* NewItem = ULxItemBase::CreateItemObject(this, ItemQuote);
		if (!NewItem || !NewItem->ItemIsValid()) continue;
		ULxItemSlotData* NewSlot = NewObject<ULxItemSlotData>(this);
		NewSlot->SetSlotIndex(TreasureChestItemSlotList.Num());
		NewSlot->InitItemSlot(ELxItemSlotType::TreasureChest, LxTag_Item, NewItem);
		NewSlot->OnItemDataChanged.AddUObject(this, &ULxTreasureChestInteractionComponent::HandleTreasureChestSlotChanged);

		TreasureChestItemSlotList.Add(NewSlot);
	}

	bTreasureChestInitialized = true;
	if (ALxChestInteractionActor* Chest = Cast<ALxChestInteractionActor>(GetOwner()))
		Chest->RestoreChestAppearance(true, bFromBreak);
	RefreshTreasureChestSlots();
	if (bFromBreak) SpawnBrokenLoot(true);
	else ScheduleSearch();
}

void ULxTreasureChestInteractionComponent::RebuildTreasureChestItemList()
{
	TreasureChestItems.Reset();
	for (int32 Index = 0; Index < RevealedSlotCount; ++Index)
	{
		ULxItemSlotData* SlotData = GetTreasureChestSlotAt(Index);
		if (SlotData && SlotData->IsValid() && SlotData->GetItem())
		{
			TreasureChestItems.AddUnique(SlotData->GetItem());
		}
	}
}

void ULxTreasureChestInteractionComponent::BroadcastTreasureChestSlotsChanged() const
{
	TArray<ULxItemSlotData*> SlotList;
	GetTreasureChestItemSlotList(SlotList);
	OnTreasureChestSlotListChanged.Broadcast(SlotList);
}

void ULxTreasureChestInteractionComponent::CheckAcquireCompletion()
{
	// 完成事件只广播一次；空宝箱不主动触发完成。
	if (bCompletionBroadcasted || TreasureChestItemSlotList.IsEmpty())
	{
		return;
	}

	const int32 TargetCount = GetAcquireCompletionTargetCount();
	if (TargetCount <= 0 || GetTakenItemEntryCount() < TargetCount)
	{
		return;
	}

	bCompletionBroadcasted = true;
	SearchingPlayer.Reset();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SearchTimer);
	SetTreasureChestState(ELxInteractionDataState::Finished);
	OnItemAcquireCompleted.Broadcast();
	if (ULxInteractableComponent* InteractableComponent = GetInteractableComponent())
	{
		InteractableComponent->NotifyTreasureChestCompleted();
	}
}

int32 ULxTreasureChestInteractionComponent::GetTakenItemEntryCount() const
{
	int32 TakenCount = 0;
	for (ULxItemSlotData* SlotData : TreasureChestItemSlotList)
	{
		if (SlotData == nullptr || !SlotData->IsValid())
		{
			++TakenCount;
		}
	}
	return TakenCount;
}

int32 ULxTreasureChestInteractionComponent::GetAcquireCompletionTargetCount() const
{
	const int32 ItemEntryCount = TreasureChestItemSlotList.Num();
	if (AcquireCompletionLimit <= 0)
	{
		return ItemEntryCount;
	}
	return FMath::Min(AcquireCompletionLimit, ItemEntryCount);
}

void ULxTreasureChestInteractionComponent::HandleTreasureChestSlotChanged(ULxItemBase* InItemData)
{
	if (bApplyingTreasureChestSnapshot || SafeItemBatchDepth > 0) return;
	RefreshTreasureChestSlots();
	CheckAcquireCompletion();
}

ULxItemSlotData* ULxTreasureChestInteractionComponent::GetTreasureChestSlotAt(int32 SlotIndex) const
{
	return SlotIndex < RevealedSlotCount && TreasureChestItemSlotList.IsValidIndex(SlotIndex)
		? TreasureChestItemSlotList[SlotIndex] : nullptr;
}

bool ULxTreasureChestInteractionComponent::MoveTreasureChestSlotToBackpack(ULxCharacterDataTransactionComponent* BackpackComponent, int32 TreasureChestSlotIndex, int32 BackpackSlotIndex)
{
	if (LxSafeItemOperations::IsContainerBusy(this) || LxSafeItemOperations::IsContainerBusy(BackpackComponent)) return false;
	if (AActor* OwnerActor = GetOwner(); OwnerActor && !OwnerActor->HasAuthority())
	{
		const ALxBaseCharacter* OwnerCharacter = BackpackComponent ? Cast<ALxBaseCharacter>(BackpackComponent->GetOwner()) : nullptr;
		ALxPlayerController* PlayerController = OwnerCharacter ? Cast<ALxPlayerController>(OwnerCharacter->GetController()) : nullptr;
		if (PlayerController == nullptr)
		{
			return false;
		}

		PlayerController->ServerMoveTreasureChestSlotToBackpack(
			OwnerActor, GetRuntimeNodeIndex(), GetInteractionTreeRevision(), TreasureChestSlotIndex, BackpackSlotIndex);
		return true;
	}

	if (!GetOwner() || !GetOwner()->HasAuthority() || !BackpackComponent)
	{
		return false;
	}

	ULxItemSlotData* SourceSlot = GetTreasureChestSlotAt(TreasureChestSlotIndex);
	ULxItemSlotData* TargetSlot = BackpackComponent->GetBackpackSlotAt(BackpackSlotIndex);
	if (!SourceSlot || !SourceSlot->IsValid() || !SourceSlot->GetItem() || !TargetSlot)
	{
		return false;
	}
	// 宝箱只允许取出到空格或兼容堆叠，不能将目标背包物品交换回宝箱。
	if (TargetSlot->IsValid() && (!TargetSlot->GetItem()->ItemIsStackable()
		|| TargetSlot->GetItem()->ItemIDTag() != SourceSlot->GetItem()->ItemIDTag()))
	{
		return false;
	}

	const ELxItemSlotDropResult DropResult = TargetSlot->ItemEnterToThis(SourceSlot);
	const bool bSucceeded = DropResult == ELxItemSlotDropResult::StackedAll
		|| DropResult == ELxItemSlotDropResult::StackedPartial
		|| DropResult == ELxItemSlotDropResult::EnterSuccess;
	if (!bSucceeded)
	{
		return false;
	}

	BackpackComponent->SyncReplicatedBackpackSlots();
	RefreshTreasureChestSlots();
	CheckAcquireCompletion();
	return true;
}

ULxItemTransferTicket* ULxTreasureChestInteractionComponent::BeginSafeExtractItem(int32 SlotIndex, FText& OutReason)
{
	ULxItemSlotData* SourceSlot = GetTreasureChestSlotAt(SlotIndex);
	if (!SourceSlot || SourceSlot->GetOuter() != this || SourceSlot->GetSlotIndex() != SlotIndex
		|| GetInteractionState() == ELxInteractionDataState::Finished)
	{
		OutReason = NSLOCTEXT("LxItemOperations", "TreasureSourceInvalid", "宝箱物品或交互状态已失效");
		return nullptr;
	}
	return LxSafeItemOperations::BeginSafeExtract(SourceSlot, OutReason);
}

void ULxTreasureChestInteractionComponent::BeginSafeItemBatch()
{
	++SafeItemBatchDepth;
}

void ULxTreasureChestInteractionComponent::EndSafeItemBatch()
{
	if (SafeItemBatchDepth <= 0) return;
	if (--SafeItemBatchDepth == 0)
	{
		RefreshTreasureChestSlots();
		CheckAcquireCompletion();
	}
}

void ULxTreasureChestInteractionComponent::SyncReplicatedTreasureChestSlots()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	// 完整采集成功后再替换网络快照，避免失败时向客户端发送部分容器。
	FLxChestSearchSnapshot Snapshot;
	if (ReplicatedSearch.RevealedSlots == RevealedSlotCount && SearchingPlayer.IsValid()
		&& GetWorld()->GetTimerManager().TimerExists(SearchTimer))
	{
		Snapshot.SearchStartTime = ReplicatedSearch.SearchStartTime;
		Snapshot.SearchDuration = ReplicatedSearch.SearchDuration;
	}
	Snapshot.bGenerated = bTreasureChestInitialized;
	Snapshot.RevealedSlots = RevealedSlotCount;
	Snapshot.Slots.SetNum(TreasureChestItemSlotList.Num());
	for (int32 Index = 0; Index < RevealedSlotCount; ++Index)
	{
		ULxItemSlotData* SlotData = GetTreasureChestSlotAt(Index);
		if (!LxItemSaveData::CaptureItem(SlotData ? SlotData->GetItem() : nullptr, Snapshot.Slots[Index])) return;
	}
	ReplicatedSearch = MoveTemp(Snapshot);
	GetOwner()->ForceNetUpdate();
}

void ULxTreasureChestInteractionComponent::ApplyReplicatedTreasureChestSlots()
{
	TGuardValue<bool> SnapshotGuard(bApplyingTreasureChestSnapshot, true);
	const int32 DesiredSlotCount = ReplicatedSearch.Slots.Num();
	bTreasureChestInitialized = ReplicatedSearch.bGenerated;
	RevealedSlotCount = FMath::Clamp(ReplicatedSearch.RevealedSlots, 0, DesiredSlotCount);
	if (TreasureChestItemSlotList.Num() != DesiredSlotCount)
	{
		for (ULxItemSlotData* SlotData : TreasureChestItemSlotList)
		{
			if (SlotData)
			{
				SlotData->OnItemDataChanged.RemoveAll(this);
			}
		}

		TreasureChestItemSlotList.Reset();
		TreasureChestItems.Reset();
		for (int32 Index = 0; Index < DesiredSlotCount; ++Index)
		{
			ULxItemSlotData* NewSlot = NewObject<ULxItemSlotData>(this);
			NewSlot->SetSlotIndex(Index);
			NewSlot->InitItemSlot(ELxItemSlotType::TreasureChest, LxTag_Item, nullptr);
			NewSlot->OnItemDataChanged.AddUObject(this, &ULxTreasureChestInteractionComponent::HandleTreasureChestSlotChanged);
			TreasureChestItemSlotList.Add(NewSlot);
		}
	}

	for (int32 Index = 0; Index < TreasureChestItemSlotList.Num(); ++Index)
	{
		ULxItemSlotData* SlotData = TreasureChestItemSlotList[Index];
		if (!SlotData)
		{
			continue;
		}

		SlotData->SetSlotIndex(Index);
		const FLxItemSaveRecord& Record = ReplicatedSearch.Slots[Index];
		if (!Record.ItemIDTag.IsValid() || Record.ItemCount <= 0)
		{
			SlotData->ClearItem();
			continue;
		}

		ULxItemBase* NewItem = LxItemSaveData::CreateItem(this, Record);
		if (NewItem)
		{
			SlotData->SetItem(NewItem);
		}
		else
		{
			SlotData->ClearItem();
		}
	}

	RebuildTreasureChestItemList();
	BroadcastTreasureChestSlotsChanged();
	NotifyFeatureDataChanged();
}

FLxItemQuote ULxTreasureChestInteractionComponent::BuildItemQuoteFromSlot(ULxItemSlotData* SlotData) const
{
	if (!SlotData || !SlotData->IsValid() || !SlotData->GetItem())
	{
		return FLxItemQuote();
	}

	return FLxItemQuote(SlotData->GetItem()->ItemIDTag(), SlotData->GetItem()->ItemCount());
}

void ULxTreasureChestInteractionComponent::OnRep_TreasureChestSlots()
{
	ApplyReplicatedTreasureChestSlots();
}
