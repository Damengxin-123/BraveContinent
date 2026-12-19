#include "LxItemTransferInteractionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxRuneSkillCompiler.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxInteractableComponent.h"
#include "LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxGroundLootActor.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRuneResource.h"

ULxItemTransferInteractionComponent::ULxItemTransferInteractionComponent()
{
	InteractionActionType = ELxInteractionActionType::ItemTransfer;
	bOpenFunctionUI = false;
}

void ULxItemTransferInteractionComponent::ApplyConfig(const FLxItemTransferInteractionConfig& InConfig,
	const FLxItemExchangeRecipe* InExchangeRecipe)
{
	ItemTransferList = InConfig.ItemList;
	ItemTransferDirection = InConfig.Direction;
	ExchangeCosts.Reset();
	ExchangeReward = FLxItemQuote();
	ExchangeRequiredRune = NAME_None;
	bApplyCraftRacialDiscount = false;
	ReputationFaction = ELxReputationFaction::None;
	ReputationCost = 0;
	if (InExchangeRecipe && InExchangeRecipe->Reward.ItemIDTag.IsValid())
	{
		ExchangeCosts = InExchangeRecipe->Costs;
		ExchangeReward = InExchangeRecipe->Reward;
		ExchangeRequiredRune = InExchangeRecipe->RequiredRune;
		bApplyCraftRacialDiscount = InExchangeRecipe->bApplyCraftRacialDiscount;
		ReputationFaction = InExchangeRecipe->ReputationFaction;
		ReputationCost = InExchangeRecipe->ReputationCost;
	}
	bOpenFunctionUI = IsRecipe();
	bGroundPickup = !IsRecipe() && InConfig.bGroundPickup && ItemTransferDirection == ELxItemTransferDirection::AddToPlayer;
}

void ULxItemTransferInteractionComponent::GetItemTransferList(TArray<FLxItemQuote>& OutItemTransferList) const
{
	if (const ALxGroundLootActor* Drop = Cast<ALxGroundLootActor>(GetOwner()))
	{
		const FLxItemQuote& Item = Drop->GetPickupItem();
		OutItemTransferList.Reset();
		if (Item.ItemIDTag.IsValid() && Item.ItemCount > 0) OutItemTransferList.Add(Item);
		return;
	}
	if (const ALxRuneVeinPickup* Crystal = Cast<ALxRuneVeinPickup>(GetOwner()))
	{
		OutItemTransferList.Reset();
		if (Crystal->CanPickUp()) OutItemTransferList.Emplace(Crystal->GetPickupReward(), 1);
		return;
	}
	OutItemTransferList = ItemTransferList;
}

FText ULxItemTransferInteractionComponent::GetPromptText() const
{
	if (IsRecipe()) return NSLOCTEXT("ItemExchange", "CraftPage", "物品制作");
	if (!bGroundPickup) return Super::GetPromptText();
	TArray<FLxItemQuote> Items;
	GetItemTransferList(Items);
	TArray<FText> Labels;
	for (const FLxItemQuote& Item : Items)
	{
		if (const FLxItemInformationBase* Info = LxItemConfig::GetItemData(Item.ItemIDTag))
		{
			Labels.Add(FText::Format(NSLOCTEXT("GroundLoot", "ItemLabel", "{0} ×{1}"),
				Info->ItemDisplayName, FText::AsNumber(Item.ItemCount)));
		}
	}
	return Labels.IsEmpty() ? Super::GetPromptText() : FText::Join(FText::FromString(TEXT("、")), Labels);
}

bool ULxItemTransferInteractionComponent::CheckInteractionRequirement_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent) const
{
	if (!Super::CheckInteractionRequirement_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner());
	const ULxCharacterDataTransactionComponent* Transaction = OwnerCharacter ? OwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (Transaction == nullptr)
	{
		return false;
	}

	// 背包变化回调发生在提交期间，保留正在浏览的配方。
	if (IsRecipe()) return true;
	if (bTransferring) return false;

	TArray<FLxItemQuote> Items;
	GetItemTransferList(Items);
	return !Items.IsEmpty() && (ItemTransferDirection == ELxItemTransferDirection::AddToPlayer
		? Transaction->CanAddItemList(Items)
		: Transaction->CheckHaveItemList(Items));
}

bool ULxItemTransferInteractionComponent::ExecuteInteraction_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	// 配方点击只打开窗口，旧的物品传递请求不能结算配方。
	if (IsRecipe()) return IsRecipeAvailable(PlayerInteractionComponent);
	if (!Super::ExecuteInteraction_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner());
	AActor* OwnerActor = GetOwner();
	if (OwnerActor && !OwnerActor->HasAuthority())
	{
		ALxPlayerController* PlayerController = OwnerCharacter ? Cast<ALxPlayerController>(OwnerCharacter->GetController()) : nullptr;
		if (PlayerController == nullptr)
		{
			return false;
		}

		PlayerController->ServerExecuteItemTransfer(OwnerActor, GetRuntimeNodeIndex(), GetInteractionTreeRevision());
		return true;
	}

	ULxCharacterDataTransactionComponent* Transaction = OwnerCharacter ? OwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (Transaction == nullptr)
	{
		return false;
	}

	TGuardValue<bool> Guard(bTransferring, true);
	bool bTransferSucceeded = false;
	if (auto* Drop = Cast<ALxGroundLootActor>(OwnerActor))
		bTransferSucceeded = Drop->TransferToBackpack(*OwnerCharacter);
	else if (auto* Crystal = Cast<ALxRuneVeinPickup>(OwnerActor))
		bTransferSucceeded = Crystal->CanPickUp() && Crystal->Gather(OwnerCharacter, true, 1);
	else
		bTransferSucceeded = ItemTransferDirection == ELxItemTransferDirection::AddToPlayer
			? Transaction->AddItemList(ItemTransferList)
			: Transaction->RemoveItemList(ItemTransferList);

	if (bTransferSucceeded)
	{
		if (bGroundPickup)
		{
			SetInteractionState(ELxInteractionDataState::Finished);
			// 留出本帧让入口完成交互回调，再移除对应世界物体。
			if (IsValid(OwnerActor)) OwnerActor->SetLifeSpan(0.01f);
		}
		OnItemTransferCompleted.Broadcast();
		if (ULxInteractableComponent* InteractableComponent = GetInteractableComponent())
		{
			InteractableComponent->NotifyItemTransferCompleted();
		}
	}
	return bTransferSucceeded;
}

bool ULxItemTransferInteractionComponent::GetRecipeTotals(int32 Quantity, TArray<FLxItemQuote>& Costs, FLxItemQuote& Reward, const ALxPlayerCharacter* Crafter) const
{
	Costs.Reset();
	Reward = FLxItemQuote();
	if (!IsRecipe() || Quantity <= 0 || (ExchangeCosts.IsEmpty() && ReputationCost <= 0) || ExchangeReward.ItemCount <= 0
		|| ExchangeReward.ItemCount > MAX_int32 / Quantity) return false;

	TArray<FLxItemQuote> Totals;
	TMap<FGameplayTag, int32> Indices;
	for (const FLxItemQuote& Cost : ExchangeCosts)
	{
		if (!Cost.ItemIDTag.IsValid() || Cost.ItemCount <= 0) return false;
		int32& Index = Indices.FindOrAdd(Cost.ItemIDTag, INDEX_NONE);
		if (Index == INDEX_NONE) Index = Totals.Emplace(Cost.ItemIDTag, 0);
		int32& Total = Totals[Index].ItemCount;
		if (Cost.ItemCount > (MAX_int32 - Total) / Quantity) return false;
		Total += Cost.ItemCount * Quantity;
	}
	if (bApplyCraftRacialDiscount && Crafter && Crafter->GetCharacterRace() == ELxCharacterRaceType::Dwarves)
	{
		// 每种材料先按批量合并，再向上取整保留不可拆分的数量。
		for (FLxItemQuote& Cost : Totals) Cost.ItemCount -= Cost.ItemCount / 10;
	}
	Costs = MoveTemp(Totals);
	Reward = FLxItemQuote(ExchangeReward.ItemIDTag, ExchangeReward.ItemCount * Quantity);
	return true;
}

bool ULxItemTransferInteractionComponent::IsRecipeAvailable(ULxPlayerInteractionModule* Player) const
{
	const ULxInteractableComponent* Provider = GetInteractableComponent();
	const ULxInteractionNode* Node = GetOwnerInteractionNode();
	if (!IsRecipe() || !IsValid(Player) || !IsValid(Provider) || !IsValid(Provider->GetOwner())
		|| GetInteractionTreeRevision() != Provider->GetInteractionTreeRevision()
		|| !IsValid(Node) || Node->GetInteractionFeature() != this
		|| !Player->IsInteractableComponentInRange(Provider)) return false;

	// 窗口可跨对话分支选配方，逐层复核限制，防止绕过父节点的任务或角色条件。
	for (; Node; Node = Node->GetParentNode())
	{
		if (!Provider->OwnsInteractionNode(Node) || !Node->CanProcessActiveInteractionRequest(Player)) return false;
	}
	return true;
}

bool ULxItemTransferInteractionComponent::PrepareRecipe(ULxPlayerInteractionModule* Player, int32 Quantity,
	TArray<FLxItemQuote>& Costs, FLxItemQuote& Reward, FText& OutReason) const
{
	const auto* Character = Player ? Player->GetPlayerCharacter() : nullptr;
	const auto* Transaction = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	FText ReputationLabel;
	bool bEnoughReputation = true;
	GetReputationQuote(Character, Quantity, ReputationLabel, bEnoughReputation);
	if (!Transaction || !IsRecipeAvailable(Player))
		OutReason = NSLOCTEXT("ItemExchange", "Unavailable", "当前无法使用此配方");
	else if (!ExchangeRequiredRune.IsNone() && !LxRuneSkill::IsLearnedRune(ExchangeRequiredRune, Transaction->GetRuneBook().Learned))
		OutReason = NSLOCTEXT("ItemExchange", "RequiredProductionRune", "请先学会配方要求的生活符文");
	else if (!GetRecipeTotals(Quantity, Costs, Reward, Character))
		OutReason = NSLOCTEXT("ItemExchange", "InvalidBatch", "配方或制作数量无效");
	else if (!LxItemConfig::GetItemData(Reward.ItemIDTag))
		OutReason = NSLOCTEXT("ItemExchange", "NoItem", "缺少成品配置");
	else if (ReputationCost > 0 && Reward.ItemIDTag.GetTagName() == TEXT("物品.装备.背包扩展")
		&& (Quantity != 1 || Transaction->HasDimensionalSatchel() || Transaction->CheckHaveItemList({FLxItemQuote(Reward.ItemIDTag, 1)})))
		OutReason = NSLOCTEXT("ItemExchange", "SatchelAlreadyOwned", "行囊每名角色仅需一件，已持有或装配时无法兑换");
	else if (!bEnoughReputation)
		OutReason = NSLOCTEXT("ItemExchange", "NeedsReputation", "声望不足");
	else if (!Costs.IsEmpty() && !Transaction->CheckHaveItemList(Costs))
	{
		OutReason = NSLOCTEXT("ItemExchange", "NeedsMaterials", "材料不足");
		for (const FLxItemQuote& Cost : Costs)
		{
			if (Cost.ItemIDTag == LxTag_Item_Material_Currency_Gold && Cost.ItemCount > Transaction->GetGoldCount())
				OutReason = NSLOCTEXT("ItemExchange", "NeedsGold", "金币不足");
		}
	}
	else
	{
		OutReason = FText::GetEmpty();
		return true;
	}
	return false;
}

bool ULxItemTransferInteractionComponent::GetReputationQuote(const ALxPlayerCharacter* Character, int32 Quantity,
	FText& OutLabel, bool& bOutEnough) const
{
	bOutEnough = true;
	if (ReputationCost <= 0) return false;
	const auto* Transaction = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	const int32 Have = Transaction ? Transaction->GetReputation(ReputationFaction) : 0;
	const int64 Need = static_cast<int64>(ReputationCost) * Quantity;
	bOutEnough = Transaction && Quantity > 0 && Need <= Have;
	OutLabel = FText::Format(NSLOCTEXT("ItemExchange", "ReputationQuote", "{0}声望  {1} / {2}"),
		StaticEnum<ELxReputationFaction>()->GetDisplayNameTextByValue(static_cast<int64>(ReputationFaction)),
		FText::AsNumber(Have), FText::AsNumber(FMath::Max<int64>(0, Need)));
	return true;
}

bool ULxItemTransferInteractionComponent::CanCraft(ULxPlayerInteractionModule* Player, int32 Quantity, FText& OutReason) const
{
	TArray<FLxItemQuote> Costs;
	FLxItemQuote Reward;
	if (!PrepareRecipe(Player, Quantity, Costs, Reward, OutReason)) return false;
	auto* Backpack = Player->GetPlayerCharacter()->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (Costs.IsEmpty() ? Backpack->CanAddItemList({Reward}) : LxSafeItemOperations::CanExchangeBackpackItems(
		const_cast<ULxItemTransferInteractionComponent*>(this), Backpack, Costs, Reward)) return true;
	OutReason = NSLOCTEXT("ItemExchange", "CannotFit", "背包无法容纳全部成品");
	return false;
}

void ULxItemTransferInteractionComponent::RequestRecipeCraft(ULxPlayerInteractionModule* Player, int32 Quantity)
{
	const auto* Character = Player ? Player->GetPlayerCharacter() : nullptr;
	if (auto* Controller = Character ? Cast<ALxPlayerController>(Character->GetController()) : nullptr)
		Controller->RequestRecipeCraft(this, Quantity);
}

bool ULxItemTransferInteractionComponent::ExecuteRecipeCraft(ULxPlayerInteractionModule* Player, int32 Quantity, FText& OutMessage)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bTransferring)
	{
		OutMessage = NSLOCTEXT("ItemExchange", "Busy", "暂时无法制作，请稍后重试");
		return false;
	}
	TGuardValue<bool> Guard(bTransferring, true);
	TArray<FLxItemQuote> Costs;
	FLxItemQuote Reward;
	if (!PrepareRecipe(Player, Quantity, Costs, Reward, OutMessage)) return false;
	const FText Name = LxItemConfig::GetItemData(Reward.ItemIDTag)->ItemDisplayName;
	auto* Character = Player->GetPlayerCharacter();
	auto* Transaction = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const int32 Points = ReputationCost * Quantity;
	if (Points > 0 && (!Transaction || !Transaction->SpendReputation(ReputationFaction, Points)))
	{
		OutMessage = NSLOCTEXT("ItemExchange", "NeedsReputation", "声望不足");
		return false;
	}
	if (!(Costs.IsEmpty() ? LxSafeItemOperations::GrantBackpackItems(this, Transaction, {Reward})
		: LxSafeItemOperations::ExchangeBackpackItems(this, Transaction, Costs, Reward)))
	{
		if (Points > 0) Transaction->RefundReputation(ReputationFaction, Points);
		OutMessage = NSLOCTEXT("ItemExchange", "CraftFailed", "制作失败，请检查背包空间后重试");
		return false;
	}
	OutMessage = FText::Format(NSLOCTEXT("ItemExchange", "Crafted", "已制作 {0} ×{1}"), Name, FText::AsNumber(Reward.ItemCount));
	if (Transaction && Points == 0) Transaction->RecordCraftedItem(Reward.ItemIDTag, Reward.ItemCount);
	// 标注为生产的配方结算制作经验，剧情兑换和典籍奖励不计入。
	if (bApplyCraftRacialDiscount)
		if (auto* Data = Player->GetPlayerCharacter()->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			Data->AddProfessionExperienceByType(ELxProfessionType::Crafting, static_cast<float>(Quantity) * 5.00f);
	OnItemTransferCompleted.Broadcast();
	if (ULxInteractableComponent* Provider = GetInteractableComponent()) Provider->NotifyItemTransferCompleted();
	return true;
}
