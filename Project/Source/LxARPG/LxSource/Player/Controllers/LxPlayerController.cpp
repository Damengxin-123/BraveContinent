// Fill out your copyright notice in the Description page of Project Settings.


#include "LxPlayerController.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/UI/MainMenu/LxConfirmDialogWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWeatherView.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANPlayerComponent.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Model/Input/Logic/LxInputComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxItemTransferInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxProfessionLearningInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Consumable/LxConsumable.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxQuestInteractionComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTradeContainerInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTriggerMechanismInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxWarehouseInteractionComponent.h"
#include "LxSource/World/InteractionObjects/LxHouseFurniture.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Chat/Logic/LxPlayerChatComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/World/InteractionObjects/LxHouseControl.h"
#include "LxARPG/LxSource/Model/SystemOperate/LxPlayerSystemOperateComponent.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/World/Travel/LxRegionTravelComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

void ALxPlayerController::ServerUpdateNpcConversation_Implementation(AActor* NpcActor, int32 RuntimeNodeIndex, int32 TreeRevision)
{
	ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	ALxBaseCharacter* Npc = Cast<ALxBaseCharacter>(NpcActor);
	if (!PlayerCharacter || !IsValid(Npc) || Npc->IsPlayerControlled()) return;
	ULxInteractableComponent* Interaction = Npc->FindComponentByClass<ULxInteractableComponent>();
	if (!Interaction) return;

	if (RuntimeNodeIndex == INDEX_NONE)
	{
		Interaction->EndNpcFacing(PlayerCharacter);
		return;
	}

	ULxPlayerInteractionModule* Module = ULxCharacterDataTransactionComponent::InteractionContext(PlayerCharacter);
	if (!Module || Interaction->GetInteractionTreeRevision() != TreeRevision
		|| !Module->IsInteractableComponentInRange(Interaction)) return;
	const ULxInteractionNode* Node = Interaction->FindInteractionNodeByRuntimeIndex(RuntimeNodeIndex);
	if (Node && Node->IsNodeInteractable(Module) && Node->GetInteractionActionType() != ELxInteractionActionType::InteractionExit)
	{
		Interaction->BeginNpcFacing(PlayerCharacter);
	}
}

namespace
{
	/** 根据对象、资产实例版本和节点序号获取功能，拒绝树切换前发出的过期请求。 */
	template <typename TFeature>
	TFeature* FindInteractionFeature(const ALxPlayerController& PlayerController, AActor* InteractionOwner,
		int32 RuntimeNodeIndex, int32 InteractionTreeRevision,
		ELxInteractionActionType ExpectedType, ULxInteractableComponent* ExactComponent = nullptr)
	{
		if (!InteractionOwner)
		{
			return nullptr;
		}
		const ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(PlayerController.GetPawn());
		auto* PlayerInteractionModule = PlayerCharacter
			? PlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>()
			: nullptr;
		// 同一建筑可有多扇门窗，按请求的组件校验范围、版本和节点。
		ULxInteractableComponent* InteractableComponent = ExactComponent ? ExactComponent
			: InteractionOwner->FindComponentByClass<ULxInteractableComponent>();
		if (!PlayerInteractionModule || !InteractableComponent
			|| InteractableComponent->GetInteractionTreeRevision() != InteractionTreeRevision
			|| !PlayerInteractionModule->IsInteractionInRange(InteractableComponent))
		{
			return nullptr;
		}

		ULxInteractionNode* InteractionNode = InteractableComponent->FindInteractionNodeByRuntimeIndex(RuntimeNodeIndex);
		if (!InteractionNode || InteractionNode->GetInteractionActionType() != ExpectedType
			|| !PlayerInteractionModule->CanRequestInteraction(InteractionNode))
		{
			return nullptr;
		}

		return Cast<TFeature>(InteractionNode->GetInteractionFeature());
	}

	/** 服务器已解析并验证权限的容器，界面地址不能直接访问其他角色的数据模块。 */
	struct FLxResolvedItemContainer
	{
		/** 当前控制角色自己的背包模块。 */
		ULxCharacterDataTransactionComponent* Backpack = nullptr;
		/** 通过交互权限检查的仓库模块。 */
		ULxWarehouseInteractionComponent* Warehouse = nullptr;
		/** 只作为快速取出来源的宝箱模块。 */
		ULxTreasureChestInteractionComponent* TreasureChest = nullptr;
		/** 只能通过原有购买与出售流程提交的交易模块。 */
		ULxTradeContainerInteractionComponent* Trade = nullptr;

		/** 获取实际来源槽位，界面筛选顺序不会影响数据位置。 */
		ULxItemSlotData* GetSlot(int32 SlotIndex) const
		{
			if (Backpack) return Backpack->GetBackpackSlotAt(SlotIndex);
			if (Warehouse) return Warehouse->GetWarehouseSlotAt(SlotIndex);
			if (TreasureChest) return TreasureChest->GetTreasureChestSlotAt(SlotIndex);
			return Trade ? Trade->GetTradeSlotAt(SlotIndex) : nullptr;
		}

		/** 标识同一数据容器，防止快速存取退化为容器内的重复放置。 */
		const UObject* GetModule() const
		{
			if (Backpack) return Backpack;
			if (Warehouse) return Warehouse;
			if (TreasureChest) return TreasureChest;
			return Trade;
		}

		/** 数据模块托管原实例，提取阶段不减少来源数量。 */
		ULxItemTransferTicket* BeginSafeExtract(int32 SlotIndex, FText& OutFailure) const
		{
			if (Backpack) return Backpack->BeginSafeExtractItem(SlotIndex, OutFailure);
			if (Warehouse) return Warehouse->BeginSafeExtractItem(SlotIndex, OutFailure);
			if (TreasureChest) return TreasureChest->BeginSafeExtractItem(SlotIndex, OutFailure);
			OutFailure = NSLOCTEXT("LxItemOperation", "TradeRequiresPurchase", "交易商品必须通过购买流程获取。");
			return nullptr;
		}

		/** 目标模块验证能否整堆接收，禁止部分转移后把余量交给界面保管。 */
		bool CanAccept(ULxItemTransferTicket* Ticket, FText& OutFailure) const
		{
			if (Backpack) return Backpack->CanAcceptSafeItem(Ticket, OutFailure);
			if (Warehouse) return Warehouse->CanAcceptSafeItem(Ticket, OutFailure);
			OutFailure = NSLOCTEXT("LxItemOperation", "UnsupportedReceiver", "该容器不能直接接收快速存取物品。");
			return false;
		}

		/** 由目标模块安全提交来源提取与目标放置，并负责两边的数据通知。 */
		bool Accept(ULxItemTransferTicket* Ticket, FText& OutFailure) const
		{
			if (Backpack) return Backpack->AcceptSafeItem(Ticket, OutFailure);
			if (Warehouse) return Warehouse->AcceptSafeItem(Ticket, OutFailure);
			OutFailure = NSLOCTEXT("LxItemOperation", "UnsupportedReceiver", "该容器不能直接接收快速存取物品。");
			return false;
		}

		/** 在来源模块内寻找独立空格执行拆分，本次操作不会合并其他堆叠。 */
		bool Split(int32 SlotIndex, int32 Count, FText& OutFailure) const
		{
			if (Backpack) return Backpack->SplitItemStack(SlotIndex, Count, OutFailure);
			if (Warehouse) return Warehouse->SplitItemStack(SlotIndex, Count, OutFailure);
			OutFailure = NSLOCTEXT("LxItemOperation", "UnsupportedSplitContainer", "宝箱和交易商品不能执行拆分。");
			return false;
		}
	};

	/** 从通用容器地址解析服务器模块，同时验证所属角色、交互距离、节点及树版本。 */
	bool ResolveItemContainer(const ALxPlayerController& PlayerController, const FLxItemContainerAddress& Address,
		FLxResolvedItemContainer& OutContainer, FText& OutFailure)
	{
		const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(PlayerController.GetPawn());
		if (!Character || Character->GetController() != &PlayerController || !Character->HasAuthority())
		{
			OutFailure = NSLOCTEXT("LxItemOperation", "InvalidCharacter", "当前角色不可操作物品。");
			return false;
		}
		if (Address.Kind == ELxItemContainerKind::Backpack)
		{
        auto* Backpack = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
			if ((Address.Owner && Address.Owner != Character) || !Backpack)
			{
				OutFailure = NSLOCTEXT("LxItemOperation", "InvalidBackpack", "无法访问该背包。");
				return false;
			}
			OutContainer.Backpack = Backpack;
			return true;
		}
		if (Address.Kind == ELxItemContainerKind::Warehouse)
		{
			if (!IsValid(Address.Owner) || Address.Owner->GetWorld() != PlayerController.GetWorld()
				|| !Address.Owner->HasAuthority())
			{
				OutFailure = NSLOCTEXT("LxItemOperation", "InvalidWarehouse", "仓库已失效，无法操作物品。");
				return false;
			}
			OutContainer.Warehouse = FindInteractionFeature<ULxWarehouseInteractionComponent>(PlayerController,
				Address.Owner, Address.RuntimeNodeIndex, Address.InteractionTreeRevision, ELxInteractionActionType::Warehouse);
			if (!OutContainer.Warehouse)
			{
				OutFailure = NSLOCTEXT("LxItemOperation", "WarehousePermission", "仓库交互已变化、超出距离或不允许访问。");
				return false;
			}
			return true;
		}
		if (Address.Kind == ELxItemContainerKind::TreasureChest || Address.Kind == ELxItemContainerKind::Trade)
		{
			if (!IsValid(Address.Owner) || Address.Owner->GetWorld() != PlayerController.GetWorld()
				|| !Address.Owner->HasAuthority())
			{
				OutFailure = NSLOCTEXT("LxItemOperation", "InvalidInteractionContainer", "物品交互对象已失效。");
				return false;
			}
			if (Address.Kind == ELxItemContainerKind::TreasureChest)
			{
				OutContainer.TreasureChest = FindInteractionFeature<ULxTreasureChestInteractionComponent>(PlayerController,
					Address.Owner, Address.RuntimeNodeIndex, Address.InteractionTreeRevision, ELxInteractionActionType::TreasureChest);
				if (OutContainer.TreasureChest) return true;
			}
			else
			{
				OutContainer.Trade = FindInteractionFeature<ULxTradeContainerInteractionComponent>(PlayerController,
					Address.Owner, Address.RuntimeNodeIndex, Address.InteractionTreeRevision, ELxInteractionActionType::TradeContainer);
				if (OutContainer.Trade) return true;
			}
			OutFailure = NSLOCTEXT("LxItemOperation", "InteractionContainerPermission", "物品交互已变化、超出距离或不允许访问。");
			return false;
		}
		OutFailure = NSLOCTEXT("LxItemOperation", "UnsupportedContainer", "该容器不支持物品存取或拆分。");
		return false;
	}
}

ALxPlayerController::ALxPlayerController()
{
	CreateDefaultSubobject<ULxHouseControl>(TEXT("住宅建造"));
	m_pInputComponent = CreateDefaultSubobject<ULxInputComponent>(TEXT("外部输入管理组件"));
	m_pSystemOperateComponent = CreateDefaultSubobject<ULxPlayerSystemOperateComponent>(TEXT("系统操作组件"));
	CreateDefaultSubobject<ULxLANPlayerComponent>(TEXT("局域网角色连接"));
	m_pChatComponent = CreateDefaultSubobject<ULxPlayerChatComponent>(TEXT("玩家聊天组件"));
	RegionTravelComponent = CreateDefaultSubobject<ULxRegionTravelComponent>(TEXT("RegionTravelComponent"));

}


void ALxPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController() && GetNetMode() != NM_DedicatedServer)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.ObjectFlags |= RF_Transient;
		WeatherViewActor = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (WeatherViewActor.IsValid())
		{
			auto* View = NewObject<ULxWeatherView>(WeatherViewActor.Get(), NAME_None, RF_Transient);
			WeatherViewActor->AddInstanceComponent(View);
			View->RegisterComponent();
		}
	}
	SubmitLocalCharacterIdentity();
	InitializeLocalPlayer();
}

void ALxPlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	if (HasActorBegunPlay())
	{
		InitializeLocalPlayer();
		SubmitLocalCharacterIdentity();
	}
}

void ALxPlayerController::InitializeLocalPlayer()
{
	if (!IsLocalController() || !GetLocalPlayer()) return;
	InitializePauseMenuInput();
	if (ULxLocalPlayerSubsystem* LocalPlayerSubsystem = GET_LOCAL_PLAYER_SYSTEM())
	{
		LocalPlayerSubsystem->SetPlayerControllerQuote(this);
		SyncControlledCharacter(GetPawn());
		RefreshDeathNotice();
	}
	if (m_pSystemOperateComponent)
	{
		m_pSystemOperateComponent->BaseComponentInitialize();
	}
	if (m_pInputComponent)
	{
		
		m_pInputComponent->BaseComponentInitialize();
	}
}

void ALxPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (m_pInputComponent)
	{
		m_pInputComponent->BaseComponentInitialize();
	}
}

void ALxPlayerController::CreatePlayerCharacter()
{
	if (GetNetMode() == NM_Client) { SubmitLocalCharacterIdentity(); return; }
	if (GetNetMode() == NM_Standalone)
	{
		SpawnAndPossessPlayerCharacter();
		return;
	}

	CreateServerPlayerCharacter();
}

void ALxPlayerController::RequestItemOperation(const FLxItemOperationRequest& Request)
{
	if (!IsLocalController() || IsPauseMenuOpen() || UGameplayStatics::IsGamePaused(this) || !Request.RequestId.IsValid())
	{
		FLxItemOperationResult Result;
		Result.RequestId = Request.RequestId;
		Result.Kind = Request.Kind;
		if (!Request.RequestId.IsValid())
		{
			Result.Message = NSLOCTEXT("LxItemOperation", "InvalidRequestId", "物品操作缺少有效的请求标识。");
		}
		else if (!IsLocalController())
		{
			Result.Message = NSLOCTEXT("LxItemOperation", "LocalControllerRequired", "只能从本地玩家界面发起物品操作。");
		}
		else
		{
			Result.Message = NSLOCTEXT("LxItemOperation", "LocalUnavailable", "游戏暂停期间无法执行物品操作。");
		}
		ClientCompleteItemOperation_Implementation(Result);
		return;
	}
	ServerExecuteItemOperation(Request);
}

void ALxPlayerController::ServerExecuteItemOperation_Implementation(const FLxItemOperationRequest& Request)
{
	if (const FLxItemOperationResult* ExistingResult = CompletedItemOperations.Find(Request.RequestId))
	{
		// 同一请求返回已完成结果；即使物品后来回到原槽位，也不再次执行。
		ClientCompleteItemOperation(*ExistingResult);
		return;
	}
	if (ExecutingItemOperations.Contains(Request.RequestId))
	{
		// 同步数据通知也可能重发当前标识；等待原请求完成，不能用忙碌失败覆盖其最终结果。
		return;
	}

	FLxItemOperationResult Result;
	Result.RequestId = Request.RequestId;
	Result.Kind = Request.Kind;
	if (!HasAuthority() || !GetWorld() || !Request.RequestId.IsValid()
		|| UGameplayStatics::IsGamePaused(this) || IsPauseMenuOpen())
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "ServerUnavailable", "物品操作请求无效或游戏已暂停。");
		CompleteItemOperation(Result);
		return;
	}
	if (Request.Kind != ELxItemOperationKind::QuickTransfer && Request.Kind != ELxItemOperationKind::SplitStack)
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "UnsupportedOperation", "不支持该物品操作。");
		CompleteItemOperation(Result);
		return;
	}
	ExecutingItemOperations.Add(Request.RequestId);

	FLxResolvedItemContainer SourceContainer;
	if (!ResolveItemContainer(*this, Request.Source, SourceContainer, Result.Message))
	{
		CompleteItemOperation(Result);
		return;
	}
	ULxItemSlotData* SourceSlot = SourceContainer.GetSlot(Request.SourceSlotIndex);
	if (!LxSafeItemOperations::MatchesExpectedRecord(SourceSlot, Request.ExpectedItem))
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "SourceChanged", "来源物品已变化，请等待界面刷新后重试。");
		CompleteItemOperation(Result);
		return;
	}

	if (Request.Kind == ELxItemOperationKind::SplitStack)
	{
		Result.bSucceeded = SourceContainer.Split(Request.SourceSlotIndex, Request.Count, Result.Message);
		if (Result.bSucceeded)
		{
			Result.Message = NSLOCTEXT("LxItemOperation", "SplitSucceeded", "物品拆分成功。");
		}
		CompleteItemOperation(Result);
		return;
	}

	if (Request.Count != 0 && Request.Count != Request.ExpectedItem.ItemCount)
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "WholeStackRequired", "快速存取必须移动这一格中的完整物品。");
		CompleteItemOperation(Result);
		return;
	}
	FLxResolvedItemContainer TargetContainer;
	if (!ResolveItemContainer(*this, Request.Target, TargetContainer, Result.Message))
	{
		CompleteItemOperation(Result);
		return;
	}
	if (SourceContainer.GetModule() == TargetContainer.GetModule())
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "SameContainer", "快速存取的目标不能是来源容器。");
		CompleteItemOperation(Result);
		return;
	}
	if (TargetContainer.TreasureChest || (SourceContainer.TreasureChest && !TargetContainer.Backpack))
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "ChestWithdrawOnly", "宝箱物品只能快速取出到背包。");
		CompleteItemOperation(Result);
		return;
	}
	if (SourceContainer.Trade || TargetContainer.Trade)
	{
		const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
		ULxCharacterDataTransactionComponent* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (Transaction && SourceContainer.Trade && TargetContainer.Backpack)
		{
			// 商品不走普通物品转移，沿用交易模块原有整堆购买规则与金币事务。
			Result.bSucceeded = SourceContainer.Trade->BuyTradeSlot(SourceSlot, Transaction);
			Result.Message = Result.bSucceeded
				? NSLOCTEXT("LxItemOperation", "QuickPurchaseSucceeded", "物品购买成功。")
				: NSLOCTEXT("LxItemOperation", "QuickPurchaseFailed", "购买失败，请检查金币、背包空间或商品状态；物品与金币已保留。");
		}
		else if (Transaction && SourceContainer.Backpack && TargetContainer.Trade)
		{
			// 出售仍由交易模块按当前收购比例执行，界面不直接清槽或增加金币。
			Result.bSucceeded = TargetContainer.Trade->SellBackpackSlot(SourceSlot, Transaction);
			Result.Message = Result.bSucceeded
				? NSLOCTEXT("LxItemOperation", "QuickSaleSucceeded", "物品出售成功。")
				: NSLOCTEXT("LxItemOperation", "QuickSaleFailed", "出售失败，请检查物品状态或金币容量；物品与金币已保留。");
		}
		else
		{
			Result.Message = NSLOCTEXT("LxItemOperation", "UnsupportedTradeRoute", "交易快捷操作只支持商品买入背包和背包物品出售。");
		}
		CompleteItemOperation(Result);
		return;
	}

	ULxItemTransferTicket* Ticket = SourceContainer.BeginSafeExtract(Request.SourceSlotIndex, Result.Message);
	if (!Ticket)
	{
		CompleteItemOperation(Result);
		return;
	}
	if (!TargetContainer.CanAccept(Ticket, Result.Message) || !TargetContainer.Accept(Ticket, Result.Message))
	{
		// 提取凭据尚未提交时来源始终保留原实例，取消只释放临时托管状态。
		LxSafeItemOperations::Cancel(Ticket);
		CompleteItemOperation(Result);
		return;
	}
	Result.bSucceeded = true;
	Result.Message = NSLOCTEXT("LxItemOperation", "TransferSucceeded", "物品快速存取成功。");
	CompleteItemOperation(Result);
}

void ALxPlayerController::CompleteItemOperation(const FLxItemOperationResult& InResult)
{
	FLxItemOperationResult Result = InResult;
	ExecutingItemOperations.Remove(Result.RequestId);
	if (!Result.bSucceeded && Result.Message.IsEmpty())
	{
		Result.Message = NSLOCTEXT("LxItemOperation", "OperationFailed", "物品操作失败，原物品已保留。");
	}
	if (Result.RequestId.IsValid() && !CompletedItemOperations.Contains(Result.RequestId))
	{
		/** 每个控制器仅缓存近期请求，避免长期游戏产生无界增长。 */
		constexpr int32 MaximumRememberedRequests = 256;
		if (CompletedItemOperationOrder.Num() >= MaximumRememberedRequests)
		{
			CompletedItemOperations.Remove(CompletedItemOperationOrder[0]);
			CompletedItemOperationOrder.RemoveAt(0);
		}
		CompletedItemOperationOrder.Add(Result.RequestId);
		CompletedItemOperations.Add(Result.RequestId, Result);
	}
	ClientCompleteItemOperation(Result);
}

void ALxPlayerController::ClientCompleteItemOperation_Implementation(const FLxItemOperationResult& Result)
{
	OnItemOperationCompleted.Broadcast(Result);
}

void ALxPlayerController::WatchDedicatedWarehouse(ULxWarehouseInteractionComponent* Warehouse)
{
	const auto* LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr;
	if (!IsLocalController() || HasAuthority()) return;
	if ((!LAN || !LAN->IsDedicatedSession()) && !LxHouseFurniture::ChestOf(Warehouse)) Warehouse = nullptr;
	if (ViewedDedicatedWarehouse.Get() == Warehouse) return;
	ViewedDedicatedWarehouse = Warehouse;
	PendingDedicatedWarehouseSlots.Reset();
	if (Warehouse) Warehouse->ApplyDedicatedWarehouseInventory({});
	ServerWatchDedicatedWarehouse(Warehouse ? Warehouse->GetOwner() : nullptr,
		Warehouse ? Warehouse->GetRuntimeNodeIndex() : INDEX_NONE, Warehouse ? Warehouse->GetInteractionTreeRevision() : 0);
}

void ALxPlayerController::ServerWatchDedicatedWarehouse_Implementation(AActor* WarehouseOwner, int32 NodeIndex, int32 TreeRevision)
{
	if (GetNetMode() != NM_DedicatedServer && WarehouseOwner && !Cast<ALxHouseChest>(WarehouseOwner)) return;
	auto* Warehouse = FindInteractionFeature<ULxWarehouseInteractionComponent>(*this, WarehouseOwner, NodeIndex,
		TreeRevision, ELxInteractionActionType::Warehouse);
	if (auto* Previous = ViewedDedicatedWarehouse.Get(); Previous && Previous != Warehouse) Previous->RemoveDedicatedViewer(this);
	ViewedDedicatedWarehouse = Warehouse;
	if (Warehouse) Warehouse->AddDedicatedViewer(this);
}

bool ALxPlayerController::SendDedicatedWarehouseInventory(ULxWarehouseInteractionComponent& Warehouse,
	const TArray<FLxItemSaveRecord>& Slots)
{
	AActor* WarehouseOwner = Warehouse.GetOwner();
	const int32 Index = Warehouse.GetRuntimeNodeIndex();
	const int32 Revision = Warehouse.GetInteractionTreeRevision();
	if (ViewedDedicatedWarehouse.Get() != &Warehouse
		|| FindInteractionFeature<ULxWarehouseInteractionComponent>(*this, WarehouseOwner, Index, Revision, ELxInteractionActionType::Warehouse) != &Warehouse) return false;
	/** 限制单条可靠消息内的库存槽数量。 */
	constexpr int32 SlotsPerMessage = 12;
	for (int32 Offset = 0; Offset < Slots.Num(); Offset += SlotsPerMessage)
	{
		TArray<FLxItemSaveRecord> Chunk;
		Chunk.Append(Slots.GetData() + Offset, FMath::Min(SlotsPerMessage, Slots.Num() - Offset));
		ClientReceiveDedicatedWarehouse(WarehouseOwner, Index, Revision, Offset, Offset + Chunk.Num() == Slots.Num(), Chunk);
	}
	if (Slots.IsEmpty()) ClientReceiveDedicatedWarehouse(WarehouseOwner, Index, Revision, 0, true, Slots);
	return true;
}

void ALxPlayerController::ClientReceiveDedicatedWarehouse_Implementation(AActor* WarehouseOwner, int32 NodeIndex, int32 TreeRevision,
	int32 Offset, bool bLast, const TArray<FLxItemSaveRecord>& Slots)
{
	auto* Warehouse = ViewedDedicatedWarehouse.Get();
	if (!Warehouse || Warehouse->GetOwner() != WarehouseOwner || Warehouse->GetRuntimeNodeIndex() != NodeIndex
		|| Warehouse->GetInteractionTreeRevision() != TreeRevision) return;
	if (Offset == 0) PendingDedicatedWarehouseSlots.Reset();
	if (PendingDedicatedWarehouseSlots.Num() != Offset) return;
	PendingDedicatedWarehouseSlots.Append(Slots);
	if (bLast)
	{
		Warehouse->ApplyDedicatedWarehouseInventory(PendingDedicatedWarehouseSlots);
		PendingDedicatedWarehouseSlots.Reset();
	}
}

void ALxPlayerController::ServerMoveItemBetweenBackpackAndWarehouse_Implementation(AActor* WarehouseOwner,
	int32 RuntimeNodeIndex, int32 InteractionTreeRevision, int32 SourceSlotIndex, int32 TargetSlotIndex, bool bMoveToWarehouse)
{
	ULxWarehouseInteractionComponent* WarehouseComponent = FindInteractionFeature<ULxWarehouseInteractionComponent>(
		*this, WarehouseOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::Warehouse);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* BackpackComponent = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (WarehouseComponent == nullptr || BackpackComponent == nullptr)
	{
		return;
	}

	if (bMoveToWarehouse)
	{
		WarehouseComponent->MoveBackpackSlotToWarehouse(BackpackComponent, SourceSlotIndex, TargetSlotIndex);
		return;
	}

	WarehouseComponent->MoveWarehouseSlotToBackpack(BackpackComponent, SourceSlotIndex, TargetSlotIndex);
}

void ALxPlayerController::ServerMoveBackpackSlot_Implementation(int32 SourceSlotIndex, int32 TargetSlotIndex)
{
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* BackpackComponent = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (BackpackComponent)
	{
		BackpackComponent->MoveBackpackSlot(SourceSlotIndex, TargetSlotIndex);
	}
}

void ALxPlayerController::ServerMoveEquipmentSlot_Implementation(bool bSourceEquipment, int32 SourceSlotIndex, int32 TargetSlotIndex)
{
    auto* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
    auto* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
    if (!Transaction) return;
    const auto& Slots = Transaction->GetEquipmentSlots();
    const int32 EquipmentIndex = bSourceEquipment ? SourceSlotIndex : TargetSlotIndex;
    if (!Slots.IsValidIndex(EquipmentIndex)) return;
    ULxItemSlotData* EquipmentSlot = Slots[EquipmentIndex];
    ULxItemSlotData* BackpackSlot = Transaction->GetBackpackSlotAt(bSourceEquipment ? TargetSlotIndex : SourceSlotIndex);
    if (!EquipmentSlot || !BackpackSlot) return;
    if (bSourceEquipment) Transaction->MoveEquipmentItem(BackpackSlot, EquipmentSlot);
    else Transaction->MoveEquipmentItem(EquipmentSlot, BackpackSlot);
}

void ALxPlayerController::ServerMoveWarehouseSlot_Implementation(AActor* WarehouseOwner,
	int32 RuntimeNodeIndex, int32 InteractionTreeRevision, int32 SourceSlotIndex, int32 TargetSlotIndex)
{
	if (ULxWarehouseInteractionComponent* WarehouseComponent = FindInteractionFeature<ULxWarehouseInteractionComponent>(
		*this, WarehouseOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::Warehouse))
	{
		WarehouseComponent->MoveWarehouseSlot(SourceSlotIndex, TargetSlotIndex);
	}
}

void ALxPlayerController::ServerMoveTreasureChestSlotToBackpack_Implementation(AActor* TreasureChestOwner,
	int32 RuntimeNodeIndex, int32 InteractionTreeRevision, int32 TreasureChestSlotIndex, int32 BackpackSlotIndex)
{
	ULxTreasureChestInteractionComponent* TreasureChestComponent = FindInteractionFeature<ULxTreasureChestInteractionComponent>(
		*this, TreasureChestOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::TreasureChest);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* BackpackComponent = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TreasureChestComponent && BackpackComponent)
	{
		TreasureChestComponent->MoveTreasureChestSlotToBackpack(BackpackComponent, TreasureChestSlotIndex, BackpackSlotIndex);
	}
}

void ALxPlayerController::ServerRequestChestOpen_Implementation(AActor* ChestOwner, int32 NodeIndex, int32 TreeRevision, bool bUseKey)
{
	if (ULxTreasureChestInteractionComponent* Chest = FindInteractionFeature<ULxTreasureChestInteractionComponent>(
		*this, ChestOwner, NodeIndex, TreeRevision, ELxInteractionActionType::TreasureChest))
	{
		if (const ALxPlayerCharacter* CurrentCharacter = Cast<ALxPlayerCharacter>(GetPawn());
			CurrentCharacter && Chest->OpenForPlayer(ULxCharacterDataTransactionComponent::InteractionContext(CurrentCharacter), bUseKey)) return;
	}
	ClientChestOpenFailed(ChestOwner, NodeIndex);
}

void ALxPlayerController::ClientChestOpenFailed_Implementation(AActor* ChestOwner, int32 NodeIndex)
{
	OnChestOpenFailed.Broadcast(ChestOwner, NodeIndex);
}

void ALxPlayerController::ServerCloseChest_Implementation(AActor* ChestOwner, int32 NodeIndex, int32 TreeRevision)
{
	const ALxPlayerCharacter* CurrentCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	ULxInteractableComponent* Interactable = ChestOwner ? ChestOwner->FindComponentByClass<ULxInteractableComponent>() : nullptr;
	// 玩家可能在取消时已经走出范围，仍要关闭属于自己的搜索。
	if (!CurrentCharacter || !Interactable || Interactable->GetInteractionTreeRevision() != TreeRevision) return;
	if (ULxInteractionNode* Node = Interactable->FindInteractionNodeByRuntimeIndex(NodeIndex))
	{
		if (ULxTreasureChestInteractionComponent* Chest = Cast<ULxTreasureChestInteractionComponent>(Node->GetInteractionFeature()))
			Chest->CloseForPlayer(ULxCharacterDataTransactionComponent::InteractionContext(CurrentCharacter));
	}
}

void ALxPlayerController::ServerBuyTradeSlot_Implementation(AActor* TradeOwner, int32 RuntimeNodeIndex, int32 InteractionTreeRevision,
	int32 TradeSlotIndex)
{
	ULxTradeContainerInteractionComponent* TradeComponent = FindInteractionFeature<ULxTradeContainerInteractionComponent>(
		*this, TradeOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::TradeContainer);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TradeComponent && Transaction)
	{
		TradeComponent->BuyTradeSlot(TradeComponent->GetTradeSlotAt(TradeSlotIndex), Transaction);
	}
}

void ALxPlayerController::ServerBuyTradeSlotCount_Implementation(AActor* TradeOwner,
	int32 RuntimeNodeIndex, int32 InteractionTreeRevision, int32 TradeSlotIndex, int32 Count)
{
	if (Count <= 0) return;
	ULxTradeContainerInteractionComponent* TradeComponent = FindInteractionFeature<ULxTradeContainerInteractionComponent>(
		*this, TradeOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::TradeContainer);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TradeComponent && Transaction)
		TradeComponent->BuyTradeSlotCount(TradeComponent->GetTradeSlotAt(TradeSlotIndex), Transaction, Count);
}

void ALxPlayerController::ServerBuyTradeSlotToBackpackSlot_Implementation(AActor* TradeOwner,
	int32 RuntimeNodeIndex, int32 InteractionTreeRevision, int32 TradeSlotIndex, int32 BackpackSlotIndex)
{
	ULxTradeContainerInteractionComponent* TradeComponent = FindInteractionFeature<ULxTradeContainerInteractionComponent>(
		*this, TradeOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::TradeContainer);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TradeComponent && Transaction)
	{
		TradeComponent->BuyTradeSlotToBackpackSlot(
			TradeComponent->GetTradeSlotAt(TradeSlotIndex),
			Transaction->GetBackpackSlotAt(BackpackSlotIndex),
			Transaction);
	}
}

void ALxPlayerController::ServerSellBackpackSlot_Implementation(AActor* TradeOwner, int32 RuntimeNodeIndex, int32 InteractionTreeRevision,
	int32 BackpackSlotIndex)
{
	ULxTradeContainerInteractionComponent* TradeComponent = FindInteractionFeature<ULxTradeContainerInteractionComponent>(
		*this, TradeOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::TradeContainer);
	const ALxBaseCharacter* CurrentCharacter = Cast<ALxBaseCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TradeComponent && Transaction)
	{
		TradeComponent->SellBackpackSlot(Transaction->GetBackpackSlotAt(BackpackSlotIndex), Transaction);
	}
}

void ALxPlayerController::ServerExecuteItemTransfer_Implementation(AActor* ItemTransferOwner, int32 RuntimeNodeIndex, int32 InteractionTreeRevision)
{
	ULxItemTransferInteractionComponent* ItemTransferComponent = FindInteractionFeature<ULxItemTransferInteractionComponent>(
		*this, ItemTransferOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::ItemTransfer);
	const ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	ULxPlayerInteractionModule* PlayerInteractionComponent = PlayerCharacter ? ULxCharacterDataTransactionComponent::InteractionContext(PlayerCharacter) : nullptr;
	if (ItemTransferComponent && !ItemTransferComponent->IsRecipe() && PlayerInteractionComponent)
	{
		ItemTransferComponent->ExecuteInteraction(PlayerInteractionComponent);
	}
}

void ALxPlayerController::RequestRecipeCraft(ULxItemTransferInteractionComponent* Recipe, int32 Quantity)
{
	if (!IsLocalController() || !IsValid(Recipe) || !Recipe->IsRecipe() || IsRecipeCraftPending()) return;
	PendingRecipe = Recipe;
	ServerCraftRecipe(GetPawn(), Recipe->GetOwner(), Recipe->GetRuntimeNodeIndex(), Recipe->GetInteractionTreeRevision(), Quantity);
}

void ALxPlayerController::ServerCraftRecipe_Implementation(APawn* ExpectedPawn, AActor* Provider,
	int32 NodeIndex, int32 TreeRevision, int32 Quantity)
{
	FText Message = NSLOCTEXT("ItemExchange", "Stale", "已离开交互范围或配方已失效");
	const auto* CurrentPlayer = Cast<ALxPlayerCharacter>(GetPawn());
	auto* Recipe = CurrentPlayer && CurrentPlayer == ExpectedPawn && IsValid(Provider)
		? FindInteractionFeature<ULxItemTransferInteractionComponent>(*this, Provider, NodeIndex, TreeRevision,
			ELxInteractionActionType::ItemTransfer) : nullptr;
	const bool bSuccess = Recipe && Recipe->IsRecipe()
		&& Recipe->ExecuteRecipeCraft(ULxCharacterDataTransactionComponent::InteractionContext(CurrentPlayer), Quantity, Message);
	ClientRecipeCraftResult(bSuccess, Message);
}

void ALxPlayerController::ClientRecipeCraftResult_Implementation(bool bSuccess, const FText& Message)
{
	ULxItemTransferInteractionComponent* Recipe = PendingRecipe.Get();
	PendingRecipe.Reset();
	OnRecipeCraftCompleted.Broadcast(Recipe, bSuccess, Message);
}

void ALxPlayerController::ServerLearnProfessionFromNPC_Implementation(AActor* Teacher, int32 NodeIndex, int32 TreeRevision)
{
	if (auto* Teaching = FindInteractionFeature<ULxProfessionLearningInteractionComponent>(
		*this, Teacher, NodeIndex, TreeRevision, ELxInteractionActionType::LearnProfession))
	{
		const auto* CurrentCharacter = Cast<ALxPlayerCharacter>(GetPawn());
		if (CurrentCharacter) Teaching->ExecuteInteraction(ULxCharacterDataTransactionComponent::InteractionContext(CurrentCharacter));
	}
}

void ALxPlayerController::ServerReadProfessionBook_Implementation(int32 BackpackSlotIndex, FGameplayTag ExpectedItem)
{
	const auto* CurrentCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	if (!CurrentCharacter) return;
	ULxCharacterDataTransactionComponent* Backpack = CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	ULxItemSlotData* Slot = Backpack ? Backpack->GetBackpackSlotAt(BackpackSlotIndex) : nullptr;
	const ULxConsumable* Book = Slot && Slot->IsValid() ? Cast<ULxConsumable>(Slot->GetItem()) : nullptr;
	if (Book && Book->IsProfessionBook() && Slot->GetItem()->ItemIDTag() == ExpectedItem) Slot->ItemUse();
}

void ALxPlayerController::ServerUseBackpackConsumable_Implementation(int32 BackpackSlotIndex, FGameplayTag ExpectedItem)
{
	const auto* CurrentPlayer = Cast<ALxPlayerCharacter>(GetPawn());
	ULxCharacterDataTransactionComponent* Backpack = CurrentPlayer ? CurrentPlayer->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	ULxItemSlotData* Slot = Backpack ? Backpack->GetBackpackSlotAt(BackpackSlotIndex) : nullptr;
	const ULxConsumable* Item = Slot && Slot->IsValid() ? Cast<ULxConsumable>(Slot->GetItem()) : nullptr;
	if (!Slot || !Slot->IsValid() || Slot->GetItem()->ItemIDTag() != ExpectedItem) return;
	// 次元行囊复用背包使用请求，其他装备仍由各自装备槽处理。
	const bool bSatchel = Cast<ULxEquipment>(Slot->GetItem()) && ExpectedItem.GetTagName() == TEXT("物品.装备.背包扩展");
	if ((Item && !Item->IsProfessionBook()) || bSatchel) Slot->ItemUse();
}

void ALxPlayerController::ServerTriggerMechanism_Implementation(ULxInteractableComponent* Mechanism, int32 RuntimeNodeIndex, int32 InteractionTreeRevision)
{
	ULxTriggerMechanismInteractionComponent* TriggerMechanismComponent = FindInteractionFeature<ULxTriggerMechanismInteractionComponent>(
		*this, IsValid(Mechanism) ? Mechanism->GetOwner() : nullptr, RuntimeNodeIndex, InteractionTreeRevision,
		ELxInteractionActionType::TriggerMechanism, Mechanism);
	const ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	ULxPlayerInteractionModule* PlayerInteractionComponent = PlayerCharacter ? ULxCharacterDataTransactionComponent::InteractionContext(PlayerCharacter) : nullptr;
	if (TriggerMechanismComponent && PlayerInteractionComponent)
	{
		TriggerMechanismComponent->TriggerMechanism(PlayerInteractionComponent);
	}
}

void ALxPlayerController::ClientShowQuestNotice_Implementation(const FText& Title, const FText& Message)
{
	auto* Local = ULxLocalPlayerSubsystem::GetFromLocalPlayer(GetLocalPlayer());
	auto* Manager = Local ? Local->GetUIManager() : nullptr;
	if (auto* Dialog = Manager ? Manager->CreateQuestDialog() : nullptr) Dialog->OpenQuestNotice(Title, Message);
}

void ALxPlayerController::ServerExecuteQuestInteraction_Implementation(
	AActor* QuestOwner, int32 RuntimeNodeIndex, int32 InteractionTreeRevision, ELxQuestHint ExpectedHint)
{
	ULxQuestInteractionComponent* QuestInteractionComponent =
		FindInteractionFeature<ULxQuestInteractionComponent>(
			*this, QuestOwner, RuntimeNodeIndex, InteractionTreeRevision, ELxInteractionActionType::Quest);
	const ALxPlayerCharacter* PlayerCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	ULxPlayerInteractionModule* PlayerInteractionComponent = PlayerCharacter
		? ULxCharacterDataTransactionComponent::InteractionContext(PlayerCharacter)
		: nullptr;
	if (QuestInteractionComponent && PlayerInteractionComponent
		&& (ExpectedHint == ELxQuestHint::Available || ExpectedHint == ELxQuestHint::ReadyToSubmit)
		&& QuestInteractionComponent->GetQuestHint(PlayerInteractionComponent) == ExpectedHint)
	{
		QuestInteractionComponent->ExecuteInteraction(PlayerInteractionComponent);
	}
}

void ALxPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	SyncControlledCharacter(InPawn);
}

void ALxPlayerController::SetPawn(APawn* InPawn)
{
	CancelRespawnForPawnChange(InPawn);
	Super::SetPawn(InPawn);

	SyncControlledCharacter(InPawn);
}

void ALxPlayerController::OnUnPossess()
{
	// 先在仍拥有旧角色时由权威端结束施法，避免切换角色后旧角色继续供能或维持伤害。
	if (HasAuthority())
		if (ALxBaseCharacter* PreviousCharacter = Cast<ALxBaseCharacter>(GetPawn()))
			if (ULxCharacterDataTransactionComponent* Casting = PreviousCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
				Casting->CancelManagedCast();
	Super::OnUnPossess();
	m_pCurrentCharacter = nullptr;
	if (ULxLocalPlayerSubsystem* LocalPlayerSubsystem = GET_LOCAL_PLAYER_SYSTEM())
	{
		LocalPlayerSubsystem->SetControlledCharacter(nullptr);
	}
}

void ALxPlayerController::SyncControlledCharacter(APawn* InPawn)
{
	m_pCurrentCharacter =  Cast<ALxBaseCharacter>(InPawn);
	if (m_pCurrentCharacter)
	{
		m_pCurrentCharacter->InitialCharacterInformation();
	}
	if (ULxLocalPlayerSubsystem* LocalPlayerSubsystem = GET_LOCAL_PLAYER_SYSTEM())
	{
		LocalPlayerSubsystem->SetControlledCharacter(m_pCurrentCharacter);
	}
}

void ALxPlayerController::SpawnAndPossessPlayerCharacter()
{
	if (ALxARPGGameMode* GameMode = GetWorld() ? Cast<ALxARPGGameMode>(GetWorld()->GetAuthGameMode()) : nullptr)
	{
		if (APawn* NewPawn = GameMode->SpawnPlayerCharacter(this))
		{
			Possess(NewPawn);
		}
	}
}

void ALxPlayerController::ShowCursorFun()
{
	if (IsPauseMenuOpen()) return;
	// 显示鼠标
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);

	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void ALxPlayerController::HideCursorFun()
{
	if (IsPauseMenuOpen()) return;
	// 隐藏鼠标
	FInputModeGameOnly Mode;
	SetInputMode(Mode);

	bShowMouseCursor = false;
}

void ALxPlayerController::CreateServerPlayerCharacter_Implementation()
{
	SpawnAndPossessPlayerCharacter();
}
