#include "LxTreasureChestWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/TextBlock.h"
#include "Components/TileView.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/MainMenu/LxConfirmDialogWidget.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "UObject/ConstructorHelpers.h"

ULxTreasureChestWidget::ULxTreasureChestWidget()
{
	static ConstructorHelpers::FClassFinder<ULxConfirmDialogWidget> Dialog(
		TEXT("/Game/项目内容/UI/主菜单界面/通用确认"));
	UnlockDialogClass = Dialog.Class;
}

void ULxTreasureChestWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bBlockSceneMouseInput = true;
	LastChestHeight = 0.00f;
	if (ALxPlayerController* Controller = GetOwningPlayer<ALxPlayerController>())
		Controller->OnChestOpenFailed.AddUObject(this, &ThisClass::HandleUnlockFailure);
	HideTreasureChestInteraction();
	RefreshTreasureChestPresentation();
}

void ULxTreasureChestWidget::CloseUIDisplay()
{
	EndUIDrag();
	CloseTreasureChestInteraction();
}

bool ULxTreasureChestWidget::GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const
{
	if (!IsVisible() || !GetIsEnabled() || !TreasureChestComponent || !TreasureChestComponent->GetOwner()
		|| TreasureChestComponent->GetInteractionState() == ELxInteractionDataState::Finished) return false;
	OutContainer = FLxItemContainerAddress();
	OutContainer.Kind = ELxItemContainerKind::TreasureChest;
	OutContainer.Owner = TreasureChestComponent->GetOwner();
	OutContainer.RuntimeNodeIndex = TreasureChestComponent->GetRuntimeNodeIndex();
	OutContainer.InteractionTreeRevision = TreasureChestComponent->GetInteractionTreeRevision();
	return true;
}

ULxItemTransferTicket* ULxTreasureChestWidget::PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason)
{
	FLxItemContainerAddress Address;
	if (!GetQuickItemContainer_Implementation(Address) || !SourceSlot
		|| TreasureChestComponent->GetTreasureChestSlotAt(SourceSlot->GetSlotIndex()) != SourceSlot)
	{
		OutReason = NSLOCTEXT("LxItemOperations", "TreasureWindowSourceInvalid", "宝箱来源槽位已失效");
		return nullptr;
	}
	return TreasureChestComponent->BeginSafeExtractItem(SourceSlot->GetSlotIndex(), OutReason);
}

bool ULxTreasureChestWidget::CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
	OutReason = NSLOCTEXT("LxItemOperations", "TreasureReceiveDenied", "宝箱只支持快速取出物品");
	return false;
}

bool ULxTreasureChestWidget::ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket,
	const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason)
{
	OutReason = NSLOCTEXT("LxItemOperations", "TreasureReceiveDenied", "宝箱只支持快速取出物品");
	return false;
}

void ULxTreasureChestWidget::NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result)
{
	LastItemOperationResult = Result;
	OnItemOperationCompleted(Result);
	RefreshTreasureChestPresentation();
}

void ULxTreasureChestWidget::NativeDestruct()
{
	if (ALxPlayerController* Controller = GetOwningPlayer<ALxPlayerController>())
		Controller->OnChestOpenFailed.RemoveAll(this);
	EndChestSession();
	RemoveUnlockPrompt();
	HideTreasureChestInteraction();
	UnbindTreasureChestComponent();
	UnbindPlayerInteractionComponent();
	if (ChestItemList) ChestItemList->ClearListItems();
	Super::NativeDestruct();
}

void ULxTreasureChestWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
	Super::NativeTick(Geometry, DeltaSeconds);
	if (bShowingSearch) RefreshChestHeight();
	if (auto* Manager = GetOwningUIManager()) Manager->FitContainerBesideBackpack(this, Geometry.GetLocalSize());
}

void ULxTreasureChestWidget::SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent)
{
	if (PlayerInteractionComponent == InPlayerInteractionComponent)
	{
		return;
	}

	UnbindPlayerInteractionComponent();
	PlayerInteractionComponent = InPlayerInteractionComponent;
	BindPlayerInteractionComponent();

	if (!PlayerInteractionComponent)
	{
		SetTreasureChestComponent(nullptr);
	}
}

void ULxTreasureChestWidget::SetTreasureChestComponent(ULxTreasureChestInteractionComponent* InTreasureChestComponent)
{
	if (TreasureChestComponent == InTreasureChestComponent)
	{
		RefreshTreasureChestItemList();
		RefreshChestPhase();
		return;
	}

	EndChestSession();
	RemoveUnlockPrompt();
	bShowingSearch = false;
	bWaitingUnlockResponse = false;
	UnbindTreasureChestComponent();
	TreasureChestComponent = InTreasureChestComponent;
	LastRevealedSlots = TreasureChestComponent ? TreasureChestComponent->GetRevealedSlotCount() : 0;
	bChestProgressPending = bChestCompletionPending = false;
	BindTreasureChestComponent();
	RefreshTreasureChestItemList();
	RefreshChestPhase();

	if (!TreasureChestComponent)
	{
		OnTreasureChestClosed();
		RefreshTreasureChestPresentation();
	}
}

float ULxTreasureChestWidget::GetCurrentSearchProgress() const
{
	return TreasureChestComponent ? TreasureChestComponent->GetSearchProgress() : -1.f;
}

void ULxTreasureChestWidget::EndChestSession()
{
	if (!TreasureChestComponent || !TreasureChestComponent->GetOwner()) return;
	if (ALxPlayerController* Controller = GetOwningPlayer<ALxPlayerController>())
	{
		Controller->ServerCloseChest(TreasureChestComponent->GetOwner(),
			TreasureChestComponent->GetRuntimeNodeIndex(), TreasureChestComponent->GetInteractionTreeRevision());
	}
}

void ULxTreasureChestWidget::RefreshChestPhase()
{
	if (!TreasureChestComponent)
	{
		HideTreasureChestInteraction();
		return;
	}
	if (TreasureChestComponent->NeedsUnlock())
	{
		HideTreasureChestInteraction();
		if (!UnlockDialog && !bWaitingUnlockResponse) ShowUnlockPrompt();
		return;
	}
	if (UnlockDialog && !bWaitingUnlockResponse)
	{
		// 其他玩家先开箱或击破时，取消当前过期的解锁交互。
		CloseTreasureChestInteraction();
		return;
	}
	bWaitingUnlockResponse = false;
	RemoveUnlockPrompt();
	if (!bShowingSearch)
	{
		bShowingSearch = true;
		RefreshChestHeight();
		ShowTreasureChestInteraction();
		OnTreasureChestOpened(TreasureChestComponent);
	}
}

void ULxTreasureChestWidget::ShowUnlockPrompt(const FText& Failure)
{
	if (!TreasureChestComponent || !UnlockDialogClass) return;
	APlayerController* Controller = GetOwningPlayer();
	if (!Controller) return;
	const FLxItemInformationBase* Key = LxItemConfig::GetItemData(TreasureChestComponent->GetRequiredKey());
	const FText KeyName = Key ? Key->ItemDisplayName : NSLOCTEXT("LxChestUnlock", "Key", "宝箱钥匙");
	const FText Message = Failure.IsEmpty()
		? FText::Format(NSLOCTEXT("LxChestUnlock", "ConfirmMessage", "消耗一把「{0}」来开启宝箱。"), KeyName)
		: Failure;
	if (!UnlockDialog)
	{
		UnlockDialog = CreateWidget<ULxConfirmDialogWidget>(Controller, UnlockDialogClass);
		if (!UnlockDialog) return;
		UnlockDialog->SetVisibility(ESlateVisibility::Collapsed);
		UnlockDialog->OnResponse.AddUniqueDynamic(this, &ThisClass::HandleUnlockResponse);
		ULxUIManager* Manager = GetOwningUIManager();
		if (!Manager || !Manager->MountRoleWindow(UnlockDialog, true))
			UnlockDialog->AddToPlayerScreen(100);
	}
	UnlockDialog->OpenDialog(NSLOCTEXT("LxChestUnlock", "Title", "宝箱解锁"), Message,
		NSLOCTEXT("LxChestUnlock", "Confirm", "使用钥匙"));
	SetMouseCursorVisible(true);
}

void ULxTreasureChestWidget::RemoveUnlockPrompt()
{
	if (!UnlockDialog) return;
	UnlockDialog->OnResponse.RemoveAll(this);
	if (ULxUIManager* Manager = UnlockDialog->GetOwningUIManager()) Manager->UnmountRoleWindow(UnlockDialog);
	else UnlockDialog->RemoveFromParent();
	UnlockDialog = nullptr;
}

void ULxTreasureChestWidget::HandleUnlockResponse(bool bConfirmed)
{
	if (!bConfirmed)
	{
		CloseTreasureChestInteraction();
		return;
	}
	ALxPlayerController* Controller = GetOwningPlayer<ALxPlayerController>();
	if (!TreasureChestComponent || !Controller || !TreasureChestComponent->GetOwner()) return;
	const ALxPlayerCharacter* Character = PlayerInteractionComponent ? PlayerInteractionComponent->GetPlayerCharacter() : nullptr;
	const ULxCharacterDataTransactionComponent* Backpack = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (TreasureChestComponent->NeedsUnlock()
		&& (!Backpack || !Backpack->CheckHaveItemList({FLxItemQuote(TreasureChestComponent->GetRequiredKey(), 1)})))
	{
		ShowUnlockPrompt(NSLOCTEXT("LxChestUnlock", "MissingKey", "背包里没有所需的钥匙。"));
		return;
	}
	bWaitingUnlockResponse = true;
	Controller->ServerRequestChestOpen(TreasureChestComponent->GetOwner(), TreasureChestComponent->GetRuntimeNodeIndex(),
		TreasureChestComponent->GetInteractionTreeRevision(), true);
}

void ULxTreasureChestWidget::HandleUnlockFailure(AActor* ChestOwner, int32 NodeIndex)
{
	if (!TreasureChestComponent || TreasureChestComponent->GetOwner() != ChestOwner
		|| TreasureChestComponent->GetRuntimeNodeIndex() != NodeIndex) return;
	bWaitingUnlockResponse = false;
	if (TreasureChestComponent->NeedsUnlock())
		ShowUnlockPrompt(NSLOCTEXT("LxChestUnlock", "UnlockFailed", "无法解锁，请确认仍在宝箱附近且背包内有钥匙。"));
	else CloseTreasureChestInteraction();
}

void ULxTreasureChestWidget::RefreshChestHeight()
{
	USizeBox* Frame = Cast<USizeBox>(GetRootWidget());
	if (!Frame || !ChestItemList) return;
	const float FrameWidth = Frame->GetWidthOverride();
	const float TileWidth = FMath::Max(1.00f, ChestItemList->GetEntryWidth() + ChestItemList->GetHorizontalEntrySpacing());
	const float TileHeight = ChestItemList->GetEntryHeight() + ChestItemList->GetVerticalEntrySpacing();
	// 为边框、内边距和滚动条留出空间。超过屏幕时仍可滚动。
	const int32 Columns = FMath::Max(1, FMath::FloorToInt((FrameWidth - 48.00f) / TileWidth));
	const int32 Rows = FMath::DivideAndRoundUp(FMath::Max(1, TreasureChestItemSlotList.Num()), Columns);
	const float ScreenHeight = UWidgetLayoutLibrary::GetViewportSize(this).Y / FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
	const float Height = FMath::Min(232.00f + Rows * TileHeight, FMath::Max(258.00f, ScreenHeight - 64.00f));
	if (FMath::IsNearlyEqual(Height, LastChestHeight)) return;
	LastChestHeight = Height;
	Frame->SetHeightOverride(Height);
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot); CanvasSlot && !CanvasSlot->GetAutoSize())
	{
		FVector2D Size = CanvasSlot->GetSize();
		Size.Y = Height;
		CanvasSlot->SetSize(Size);
	}
}

void ULxTreasureChestWidget::CloseTreasureChestInteraction()
{
	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->CancelInteraction();
		return;
	}

	SetTreasureChestComponent(nullptr);
}

TArray<UObject*> ULxTreasureChestWidget::GetTreasureChestItemUIDataList()
{
	TArray<UObject*> ItemUIDataList;
	for (int32 Index = 0; Index < TreasureChestItemSlotList.Num(); ++Index)
	{
		ULxItemUIData* ItemUIData = NewObject<ULxItemUIData>(this);
		ItemUIData->m_pSlotData = TreasureChestItemSlotList[Index];
		ItemUIData->ItemOwnerWindow = this;
		ItemUIData->bAwaitingChestSearch = TreasureChestComponent && Index >= TreasureChestComponent->GetRevealedSlotCount();
		ItemUIData->bCurrentChestSearch = ItemUIData->bAwaitingChestSearch && Index == TreasureChestComponent->GetRevealedSlotCount();
		ItemUIDataList.Add(ItemUIData);
	}
	return ItemUIDataList;
}

int32 ULxTreasureChestWidget::GetRemainingItemEntryCount() const
{
	int32 RemainingCount = 0;
	for (ULxItemSlotData* ItemSlot : TreasureChestItemSlotList)
	{
		// 已取走的槽位保留原索引，只从展示统计中排除，不修改容器的真实槽位列表。
		if (ItemSlot && ItemSlot->IsValid() && ItemSlot->GetItem()) ++RemainingCount;
	}
	return RemainingCount;
}

void ULxTreasureChestWidget::RefreshTreasureChestPresentation()
{
	const int32 RemainingCount = GetRemainingItemEntryCount();
	const bool bSearching = TreasureChestComponent && TreasureChestComponent->HasPendingSearch();
	if (RemainingItemsText)
		RemainingItemsText->SetText(FText::Format(NSLOCTEXT("LxTreasureChestUI", "RemainingItems", "剩余物品 {0} 项"), FText::AsNumber(RemainingCount)));
	if (InteractionHintText)
	{
		const bool bFinished = TreasureChestComponent && TreasureChestComponent->GetInteractionState() == ELxInteractionDataState::Finished;
		InteractionHintText->SetText(!TreasureChestComponent ? NSLOCTEXT("LxTreasureChestUI", "NoChest", "尚未打开宝箱")
			: bSearching ? FText::Format(NSLOCTEXT("LxTreasureChestUI", "SearchProgress", "正在搜索宝箱　{0} / {1}"),
				FText::AsNumber(TreasureChestComponent->GetRevealedSlotCount()), FText::AsNumber(TreasureChestComponent->GetChestSlotCount()))
			: RemainingCount == 0 ? NSLOCTEXT("LxTreasureChestUI", "ChestEmpty", "宝箱已空")
			: bFinished ? NSLOCTEXT("LxTreasureChestUI", "AcquireFinished", "已完成本次宝箱获取")
			: NSLOCTEXT("LxTreasureChestUI", "ExtractionHint", "打开背包后，可拖拽物品或按住 Ctrl 左键快速取出"));
	}
	if (EmptyStateText)
	{
		EmptyStateText->SetText(NSLOCTEXT("LxTreasureChestUI", "ChestEmpty", "宝箱已空"));
		EmptyStateText->SetVisibility(TreasureChestComponent && !bSearching && RemainingCount == 0
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void ULxTreasureChestWidget::ShowTreasureChestInteraction()
{
	SetVisibility(ESlateVisibility::Visible);
	if (auto* Manager = GetOwningUIManager()) Manager->OpenContainerWithBackpack(this);
	SetMouseCursorVisible(true);
}

void ULxTreasureChestWidget::HideTreasureChestInteraction()
{
	SetVisibility(ESlateVisibility::Collapsed);
	SetMouseCursorVisible(false);
}

void ULxTreasureChestWidget::SetMouseCursorVisible(bool bInVisible)
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (!PlayerController)
	{
		return;
	}

	if (ULxLocalPlayerSubsystem* LocalPlayerSubsystem = ULxLocalPlayerSubsystem::GetFromLocalPlayer(PlayerController->GetLocalPlayer()))
	{
		if (ULxUIManager* UIManager = LocalPlayerSubsystem->GetUIManager())
		{
			UIManager->RefreshCursorState();
			return;
		}
	}

	if (bInVisible)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = true;
		return;
	}

	FInputModeGameOnly InputMode;
	PlayerController->SetInputMode(InputMode);
	PlayerController->bShowMouseCursor = false;
}

void ULxTreasureChestWidget::BindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.AddUObject(this, &ULxTreasureChestWidget::HandleInteractionOptionActivated);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.AddUObject(this, &ULxTreasureChestWidget::HandleInteractionCancelled);
}

void ULxTreasureChestWidget::UnbindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent = nullptr;
}

void ULxTreasureChestWidget::BindTreasureChestComponent()
{
	if (!TreasureChestComponent)
	{
		return;
	}

	TreasureChestComponent->OnTreasureChestSlotListChanged.RemoveAll(this);
	TreasureChestComponent->OnTreasureChestSlotListChanged.AddUObject(this, &ULxTreasureChestWidget::HandleTreasureChestSlotListChanged);
	TreasureChestComponent->OnItemAcquireCompleted.RemoveAll(this);
	TreasureChestComponent->OnItemAcquireCompleted.AddUObject(this, &ULxTreasureChestWidget::HandleTreasureChestCompleted);
	if (TreasureChestComponent->GetOwner() && !TreasureChestComponent->GetOwner()->HasAuthority())
		TreasureChestComponent->OnInteractionStateChanged.AddUObject(this, &ThisClass::HandleReplicatedChestState);
}

void ULxTreasureChestWidget::UnbindTreasureChestComponent()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(EmptyCloseTimer);
    bHasDisplayedItems = false;
	if (!TreasureChestComponent)
	{
		return;
	}

	TreasureChestComponent->OnTreasureChestSlotListChanged.RemoveAll(this);
	TreasureChestComponent->OnItemAcquireCompleted.RemoveAll(this);
	TreasureChestComponent->OnInteractionStateChanged.RemoveAll(this);
	TreasureChestComponent = nullptr;
	TreasureChestItemSlotList.Reset();
}

void ULxTreasureChestWidget::RefreshTreasureChestItemList()
{
	TreasureChestItemSlotList.Reset();

	if (TreasureChestComponent)
	{
		TArray<ULxItemSlotData*> Slots;
		TreasureChestComponent->GetTreasureChestItemSlotList(Slots);
		HandleTreasureChestSlotListChanged(Slots);
		return;
	}

	PublishTreasureChestItemList();
}

void ULxTreasureChestWidget::PublishTreasureChestItemList()
{
	RequestUIRefresh();
}

void ULxTreasureChestWidget::HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType)
{
	if (InteractionType != ELxInteractionActionType::TreasureChest || !Option.InteractionNode)
	{
		return;
	}

	SetTreasureChestComponent(Cast<ULxTreasureChestInteractionComponent>(Option.InteractionNode->GetInteractionFeature()));
}

void ULxTreasureChestWidget::HandleInteractionCancelled()
{
	SetTreasureChestComponent(nullptr);
}

void ULxTreasureChestWidget::HandleTreasureChestSlotListChanged(const TArray<ULxItemSlotData*>& TreasureChestSlots)
{
	TreasureChestItemSlotList.Reset();
	for (ULxItemSlotData* SlotData : TreasureChestSlots)
	{
		TreasureChestItemSlotList.Add(SlotData);
	}

    bHasDisplayedItems |= GetRemainingItemEntryCount() > 0;
	if (TreasureChestComponent)
	{
		RevealedSlotsSnapshot = TreasureChestComponent->GetRevealedSlotCount();
		ChestSlotCountSnapshot = TreasureChestComponent->GetChestSlotCount();
		bChestProgressPending = true;
	}
	RefreshChestPhase();
	PublishTreasureChestItemList();
	QueueCloseIfEmptied();
}

void ULxTreasureChestWidget::HandleTreasureChestCompleted()
{
	bChestCompletionPending = true;
	RequestUIRefresh();
	QueueCloseIfEmptied();
}

void ULxTreasureChestWidget::HandleReplicatedChestState(ELxInteractionDataState State)
{
	if (State == ELxInteractionDataState::Finished) HandleTreasureChestCompleted();
}

void ULxTreasureChestWidget::QueueCloseIfEmptied()
{
    UWorld* World = GetWorld();
    if (!World || !TreasureChestComponent || !bHasDisplayedItems || GetRemainingItemEntryCount() != 0
		|| (TreasureChestComponent->GetOwner() && TreasureChestComponent->HasPendingSearch())) return;
    if (World->GetTimerManager().TimerExists(EmptyCloseTimer)) return;
    const TWeakObjectPtr<ULxTreasureChestInteractionComponent> ExpectedChest = TreasureChestComponent;
    EmptyCloseTimer = World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, ExpectedChest]()
    {
        EmptyCloseTimer.Invalidate();
        if (ExpectedChest.IsValid() && TreasureChestComponent == ExpectedChest.Get()
            && bHasDisplayedItems && GetRemainingItemEntryCount() == 0)
        {
            // 复用标题栏关闭流程，统一结束拖动、交互会话和鼠标输入占用。
            CloseUIDisplay();
        }
    }));
}

void ULxTreasureChestWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	OnTreasureChestItemListUpdated(GetTreasureChestItemUIDataList());
	// 旧蓝图回调可能切换或关闭交互，原生网格应在回调后读取当前槽位，避免重新显示旧宝箱。
	if (ChestItemList) ChestItemList->SetListItems(GetTreasureChestItemUIDataList());
	RefreshTreasureChestPresentation();

	if (bChestProgressPending && TreasureChestComponent)
	{
		bChestProgressPending = false;
		const int32 PreviouslyRevealed = LastRevealedSlots;
		const int32 Revealed = RevealedSlotsSnapshot;
		LastRevealedSlots = Revealed;
		for (int32 Index = PreviouslyRevealed; Index < Revealed; ++Index)
		{
			ULxItemSlotData* SlotData = TreasureChestItemSlotList.IsValidIndex(Index) ? TreasureChestItemSlotList[Index].Get() : nullptr;
			if (!SlotData || !SlotData->IsValid()) continue;
			const ELxItemRarityType Rarity = SlotData->GetItem()->ItemRarity();
			if (GetOwningPlayer()) TreasureChestComponent->PlaySearchSound(Rarity, this);
			OnChestItemRevealed(Index, Rarity);
			if (!TreasureChestComponent) return;
		}
		OnChestSearchProgress(Revealed, ChestSlotCountSnapshot);
	}
	if (bChestCompletionPending)
	{
		bChestCompletionPending = false;
		OnTreasureChestCompleted();
	}
}
