#include "LxItemTransferInteractionComponent.h"

#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxInteractableComponent.h"
#include "LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxGroundLootActor.h"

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
	if (InExchangeRecipe && InExchangeRecipe->Reward.ItemIDTag.IsValid())
	{
		ExchangeCosts = InExchangeRecipe->Costs;
		ExchangeReward = InExchangeRecipe->Reward;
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
	const ULxCharacterDataTransferComponent* DataTransferComponent = OwnerCharacter ? OwnerCharacter->GetCharacterDataTransferComponent() : nullptr;
	if (DataTransferComponent == nullptr)
	{
		return false;
	}

	// 背包变化回调发生在提交期间，保留正在浏览的配方。
	if (IsRecipe()) return true;
	if (bTransferring) return false;

	TArray<FLxItemQuote> Items;
	GetItemTransferList(Items);
	return !Items.IsEmpty() && (ItemTransferDirection == ELxItemTransferDirection::AddToPlayer
		? DataTransferComponent->CanAddItemListToBackpack(Items)
		: DataTransferComponent->CheckHaveBackpackItemList(Items));
}

bool ULxItemTransferInteractionComponent::ExecuteInteraction_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	// 配方点击只打开窗口，旧的物品传递请求不能结算配方。
	if (IsRecipe()) return IsRecipeAvailable(PlayerInteractionComponent);
	if (!Super::ExecuteInteraction_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	const ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(PlayerInteractionComponent->GetOwner());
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

	ULxCharacterDataTransferComponent* DataTransferComponent = OwnerCharacter ? OwnerCharacter->GetCharacterDataTransferComponent() : nullptr;
	if (DataTransferComponent == nullptr)
	{
		return false;
	}

	TGuardValue<bool> Guard(bTransferring, true);
	ALxGroundLootActor* Drop = Cast<ALxGroundLootActor>(OwnerActor);
	const bool bTransferSucceeded = Drop ? Drop->TransferToBackpack(*OwnerCharacter)
		: ItemTransferDirection == ELxItemTransferDirection::AddToPlayer
			? DataTransferComponent->AddItemListToBackpack(ItemTransferList)
			: DataTransferComponent->RemoveItemListFromBackpack(ItemTransferList);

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

bool ULxItemTransferInteractionComponent::GetRecipeTotals(int32 Quantity, TArray<FLxItemQuote>& Costs, FLxItemQuote& Reward) const
{
	Costs.Reset();
	Reward = FLxItemQuote();
	if (!IsRecipe() || Quantity <= 0 || ExchangeCosts.IsEmpty() || ExchangeReward.ItemCount <= 0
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
	const auto* Backpack = Character ? Character->GetCharacterBackpackComponent() : nullptr;
	if (!Backpack || !IsRecipeAvailable(Player))
		OutReason = NSLOCTEXT("ItemExchange", "Unavailable", "当前无法使用此配方");
	else if (!GetRecipeTotals(Quantity, Costs, Reward))
		OutReason = NSLOCTEXT("ItemExchange", "InvalidBatch", "配方或制作数量无效");
	else if (!LxItemConfig::GetItemData(Reward.ItemIDTag))
		OutReason = NSLOCTEXT("ItemExchange", "NoItem", "缺少成品配置");
	else if (!Backpack->CheckHaveItemList(Costs))
	{
		OutReason = NSLOCTEXT("ItemExchange", "NeedsMaterials", "材料不足");
		for (const FLxItemQuote& Cost : Costs)
		{
			if (Cost.ItemIDTag == LxTag_Item_Material_Currency_Gold && Cost.ItemCount > Backpack->GetGoldCount())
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

bool ULxItemTransferInteractionComponent::CanCraft(ULxPlayerInteractionModule* Player, int32 Quantity, FText& OutReason) const
{
	TArray<FLxItemQuote> Costs;
	FLxItemQuote Reward;
	if (!PrepareRecipe(Player, Quantity, Costs, Reward, OutReason)) return false;
	if (LxSafeItemOperations::CanExchangeBackpackItems(const_cast<ULxItemTransferInteractionComponent*>(this),
		Player->GetPlayerCharacter()->GetCharacterBackpackComponent(), Costs, Reward)) return true;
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
	if (!LxSafeItemOperations::ExchangeBackpackItems(this, Player->GetPlayerCharacter()->GetCharacterBackpackComponent(), Costs, Reward))
	{
		OutMessage = NSLOCTEXT("ItemExchange", "CraftFailed", "制作失败，请检查背包空间后重试");
		return false;
	}
	OutMessage = FText::Format(NSLOCTEXT("ItemExchange", "Crafted", "已制作 {0} ×{1}"), Name, FText::AsNumber(Reward.ItemCount));
	OnItemTransferCompleted.Broadcast();
	if (ULxInteractableComponent* Provider = GetInteractableComponent()) Provider->NotifyItemTransferCompleted();
	return true;
}
