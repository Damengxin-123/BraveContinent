#include "LxDialogueInteractionWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxQuestInteractionComponent.h"

#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/Option/LxOptionViewData.h"
#include "GameFramework/PlayerController.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"

ULxDialogueInteractionWidget::ULxDialogueInteractionWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NpcDisplayName = NSLOCTEXT("LxDialogueUI", "DefaultNpc", "交谈对象");
	NpcPortrait = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/界面装饰/角色属性/人类女性头像.人类女性头像")));
	const auto Icon = [](const TCHAR* Name) { return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/%s.%s"), Name, Name))); };
	DialogueOptionIcons.Add(ELxInteractionActionType::Entrance, Icon(TEXT("交谈")));
	DialogueOptionIcons.Add(ELxInteractionActionType::Dialogue, Icon(TEXT("交谈")));
	DialogueOptionIcons.Add(ELxInteractionActionType::TreasureChest, Icon(TEXT("宝箱")));
	DialogueOptionIcons.Add(ELxInteractionActionType::Warehouse, Icon(TEXT("仓库")));
	DialogueOptionIcons.Add(ELxInteractionActionType::TriggerMechanism, Icon(TEXT("开门")));
	DialogueOptionIcons.Add(ELxInteractionActionType::ItemTransfer, Icon(TEXT("拾取")));
	DialogueOptionIcons.Add(ELxInteractionActionType::LearnProfession,
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/功能/职业.职业"))));
}

void ULxDialogueInteractionWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bBlockSceneMouseInput = true;
	BindPlayerInteractionComponent();
	HideDialogueInteraction();
}

void ULxDialogueInteractionWidget::CloseUIDisplay()
{
	EndUIDrag();
	if (PlayerInteractionComponent) PlayerInteractionComponent->CancelInteraction();
	else HideDialogueInteraction();
}

void ULxDialogueInteractionWidget::SetNpcPresentation(const FText& Name, const FText& Subtitle, UTexture2D* Portrait)
{
	NpcDisplayName = Name;
	NpcSubtitle = Subtitle;
	NpcPortrait = Portrait;
	RefreshDialoguePresentation();
}

void ULxDialogueInteractionWidget::RefreshDialoguePresentation()
{
	if (DialogueNpcName) DialogueNpcName->SetText(NpcDisplayName);
	if (DialogueNpcSubtitle) DialogueNpcSubtitle->SetText(NpcSubtitle);
	if (DialogueSpeakerText) DialogueSpeakerText->SetText(NpcDisplayName);
	if (DialogueNpcPortrait) DialogueNpcPortrait->SetBrushFromTexture(NpcPortrait.LoadSynchronous());
	if (DialogueSpeechText) DialogueSpeechText->SetText(CachedNpcDialogueText);
	if (DialogueOptionsList)
	{
		TArray<UObject*> Items;
		for (ULxOptionViewData* Data : CachedDialogueOptionViewData) Items.Add(Data);
		DialogueOptionsList->SetListItems(Items);
	}
	if (DialogueHintText) DialogueHintText->SetText(CachedDialogueOptionViewData.IsEmpty()
		? NSLOCTEXT("LxDialogueUI", "NoOptions", "暂无可选回应，可关闭对话")
		: NSLOCTEXT("LxDialogueUI", "ChooseOption", "选择回应继续交谈"));
	OnDialoguePresentationUpdated();
}

void ULxDialogueInteractionWidget::NativeDestruct()
{
	HideDialogueInteraction();
	UnbindPlayerInteractionComponent();
	Super::NativeDestruct();
}

void ULxDialogueInteractionWidget::SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent)
{
	if (PlayerInteractionComponent == InPlayerInteractionComponent)
	{
		return;
	}

	UnbindPlayerInteractionComponent();
	HideDialogueInteraction();
	PlayerInteractionComponent = InPlayerInteractionComponent;
	BindPlayerInteractionComponent();
}

FText ULxDialogueInteractionWidget::GetDialogueOptionPromptText(int32 OptionIndex) const
{
	return CachedDialogueOptions.IsValidIndex(OptionIndex) ? CachedDialogueOptions[OptionIndex].PromptText : FText();
}

void ULxDialogueInteractionWidget::SubmitDialogueOptionIndex(int32 OptionIndex)
{
	if (!PlayerInteractionComponent || !CachedDialogueOptions.IsValidIndex(OptionIndex))
	{
		return;
	}

	const FLxInteractionOption SelectedOption = CachedDialogueOptions[OptionIndex];
	if (!SelectedOption.InteractionNode && !SelectedOption.SourceInteractionComponent)
	{
		CloseUIDisplay();
		return;
	}
	CurrentDialogueOptionIndex = OptionIndex;
	if (!PlayerInteractionComponent->ActivateInteractionOption(SelectedOption))
	{
		HideDialogueInteraction();
	}
}

void ULxDialogueInteractionWidget::BindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnCurrentInteractionOptionsUpdated.RemoveAll(this);
	PlayerInteractionComponent->OnCurrentInteractionOptionsUpdated.AddUObject(this, &ULxDialogueInteractionWidget::HandleCurrentInteractionOptionsUpdated);

	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.AddUObject(this, &ULxDialogueInteractionWidget::HandleInteractionOptionActivated);

	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.AddUObject(this, &ULxDialogueInteractionWidget::HandleInteractionCancelled);
}

void ULxDialogueInteractionWidget::UnbindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnCurrentInteractionOptionsUpdated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
}

void ULxDialogueInteractionWidget::RebuildDialogueOptionViewData()
{
	InvalidateDialogueOptionCallbacks();
	if (CachedDialogueOptions.IsEmpty() && IsVisible())
	{
		FLxInteractionOption& Exit = CachedDialogueOptions.AddDefaulted_GetRef();
		Exit.PromptText = INVTEXT("确定");
		CurrentDialogueOptionIndex = 0;
	}
	CachedDialogueOptionViewData.Reset(CachedDialogueOptions.Num());

	for (int32 OptionIndex = 0; OptionIndex < CachedDialogueOptions.Num(); ++OptionIndex)
	{
		ULxOptionViewData* Data = NewObject<ULxOptionViewData>(this);
		const FLxInteractionOption& Option = CachedDialogueOptions[OptionIndex];
		Data->OptionText = Option.GetDisplayText();
		Data->QuestHint = Option.QuestHint;
		Data->Emphasis = Option.Emphasis;
		Data->OptionIndex = OptionIndex;
		Data->bSelected = OptionIndex == CurrentDialogueOptionIndex;
		const auto* Icon = DialogueOptionIcons.Find(CachedDialogueOptions[OptionIndex].InteractionType);
		Data->OptionIcon = !Option.InteractionIcon.IsNull() ? Option.InteractionIcon
			: Icon && !Icon->IsNull() ? *Icon : DefaultDialogueOptionIcon;
		Data->OnOptionTriggered.BindUObject(this, &ULxDialogueInteractionWidget::SubmitDialogueOptionIndex);
		CachedDialogueOptionViewData.Add(Data);
	}
}

void ULxDialogueInteractionWidget::InvalidateDialogueOptionCallbacks()
{
	for (ULxOptionViewData* Data : CachedDialogueOptionViewData)
	{
		Data->OnOptionTriggered.Unbind();
	}
}

void ULxDialogueInteractionWidget::BroadcastDialogueUpdated()
{
	// 蓝图回调可能重建列表，使用快照保持本次事件参数稳定。
	const FText NpcDialogueText = CachedNpcDialogueText;
	const TArray<ULxOptionViewData*> Options = CachedDialogueOptionViewData;
	OnDialogueInteractionUpdated(NpcDialogueText, Options);
	RefreshDialoguePresentation();
}

void ULxDialogueInteractionWidget::ShowDialogueInteraction(FText NpcDialogueText)
{
	CachedNpcDialogueText = NpcDialogueText;
	SetVisibility(ESlateVisibility::Visible);
	SetMouseCursorVisible(true);
	RequestUIRefresh();
}

void ULxDialogueInteractionWidget::HideDialogueInteraction()
{
	InvalidateDialogueOptionCallbacks();
	CachedDialogueOptions.Reset();
	CachedDialogueOptionViewData.Reset();
	CurrentDialogueOptionIndex = INDEX_NONE;
	CachedNpcDialogueText = FText::GetEmpty();
	SetVisibility(ESlateVisibility::Collapsed);
	SetMouseCursorVisible(false);
	RequestUIRefresh();
}

void ULxDialogueInteractionWidget::SetMouseCursorVisible(bool bInVisible)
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
	}
	else
	{
		FInputModeGameOnly InputMode;
		PlayerController->SetInputMode(InputMode);
		PlayerController->bShowMouseCursor = false;
	}
}

void ULxDialogueInteractionWidget::HandleCurrentInteractionOptionsUpdated(const TArray<FLxInteractionOption>& Options)
{
	CachedDialogueOptions.Reset();
	CachedDialogueOptions.Reserve(Options.Num());

	for (const FLxInteractionOption& Option : Options)
	{
		if (!Option.bIsBackOption)
		{
			CachedDialogueOptions.Add(Option);
		}
	}

	CurrentDialogueOptionIndex = CachedDialogueOptions.IsEmpty() ? INDEX_NONE : 0;
	RequestUIRefresh();
}

void ULxDialogueInteractionWidget::HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType)
{
	// 导航阶段也包含执行完毕的任务等功能节点；独立功能界面按节点配置隐藏对话。
	if (!PlayerInteractionComponent || !Option.InteractionNode
		|| (PlayerInteractionComponent->GetInteractionPhase() != ELxPlayerInteractionPhase::Navigation
			&& (Option.bOpensItemCrafting || Option.InteractionNode->ShouldCloseInteractionDialogue())))
	{
		HideDialogueInteraction();
		return;
	}

	const auto* ListQuest = Cast<ULxQuestInteractionComponent>(Option.InteractionNode->GetInteractionFeature());
	if (ListQuest && ListQuest->GetQuestInteractionConfig().bKeepQuestList)
	{
		if (Option.QuestHint == ELxQuestHint::None)
			ShowDialogueInteraction(NSLOCTEXT("Coast", "CannotSubmit", "请检查背包空位和任务状态，再来领取奖励。"));
		else if (Option.QuestHint == ELxQuestHint::ReadyToSubmit)
			ShowDialogueInteraction(Option.InteractionNode->GetNpcDialogueText());
		else ShowDialogueInteraction(ListQuest->GetInProgressDialogue());
		return;
	}
	if (Option.QuestHint == ELxQuestHint::InProgress)
	{
		if (const auto* Quest = Cast<ULxQuestInteractionComponent>(Option.InteractionNode->GetInteractionFeature()))
		{
			ShowDialogueInteraction(Quest->GetInProgressDialogue());
			return;
		}
	}
	FString Dialogue = Option.InteractionNode->GetNpcDialogueText().ToString();
	if (Dialogue.Contains(TEXT("{角色声望}")))
	{
		const auto* Player = PlayerInteractionComponent->GetPlayerCharacter();
		const auto* Transaction = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		if (Transaction) Dialogue.ReplaceInline(TEXT("{角色声望}"), *Transaction->GetCivicRecordText().ToString());
		ShowDialogueInteraction(FText::FromString(Dialogue));
	}
	else ShowDialogueInteraction(Option.InteractionNode->GetNpcDialogueText());
}

void ULxDialogueInteractionWidget::HandleInteractionCancelled()
{
	HideDialogueInteraction();
}

void ULxDialogueInteractionWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	RebuildDialogueOptionViewData();
	BroadcastDialogueUpdated();
}
