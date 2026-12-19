#include "LxChatWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "TimerManager.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Model/Chat/Logic/LxPlayerChatComponent.h"
#include "LxARPG/LxSource/Model/Style/RichText/LxRichTextStyleTypes.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/UI/UICore/LxUITextData.h"

void ULxChatWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindOwningPlayerChatComponent();
	if (UButton* Close = Cast<UButton>(GetWidgetFromName(TEXT("关闭聊天"))))
		Close->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseChat);
}

void ULxChatWidget::NativeDestruct()
{
	UnbindPlayerChatComponent();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MessageTimeout);
	bComposing = false;
	Super::NativeDestruct();
}

bool ULxChatWidget::BeginChatInput()
{
	UEditableTextBox* Input = Cast<UEditableTextBox>(GetWidgetFromName(TEXT("文本输入框")));
	if (!Input || !GetOwningPlayer()) return false;
	bComposing = true;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MessageTimeout);
	SetVisibility(ESlateVisibility::Visible);
	if (ULxUIManager* Manager = GetOwningUIManager()) Manager->RefreshCursorState();
	Input->SetUserFocus(GetOwningPlayer());
	return true;
}

bool ULxChatWidget::HasChatInputFocus() const
{
	const UWidget* Input = GetWidgetFromName(TEXT("文本输入框"));
	APlayerController* Player = GetOwningPlayer();
	return Input && IsVisible() && Player && (Input->HasUserFocus(Player) || Input->HasUserFocusedDescendants(Player));
}

void ULxChatWidget::CloseChat()
{
	const bool bRestoreFocus = IsComposing();
	bComposing = false;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MessageTimeout);
	SetVisibility(ESlateVisibility::Collapsed);
	if (ULxUIManager* Manager = GetOwningUIManager()) Manager->RefreshCursorState();
	if (bRestoreFocus) UWidgetBlueprintLibrary::SetFocusToGameViewport();
}

void ULxChatWidget::RestartMessageTimeout()
{
	if (UWorld* World = GetWorld())
		World->GetTimerManager().SetTimer(MessageTimeout, this, &ThisClass::HandleMessageTimeout, 8.00f, false);
}

void ULxChatWidget::HandleMessageTimeout()
{
	if (bComposing) return;
	if (HasChatInputFocus()) RestartMessageTimeout();
	else CloseChat();
}

void ULxChatWidget::SetPlayerChatComponent(ULxPlayerChatComponent* InPlayerChatComponent)
{
	if (PlayerChatComponent == InPlayerChatComponent)
	{
		return;
	}

	UnbindPlayerChatComponent();
	PlayerChatComponent = InPlayerChatComponent;
	if (PlayerChatComponent)
	{
		PlayerChatComponent->OnChatMessageReceived.RemoveAll(this);
		PlayerChatComponent->OnChatMessageReceived.AddUObject(this, &ULxChatWidget::HandleChatMessageReceived);
		PlayerChatComponent->OnChatMessageListChanged.RemoveAll(this);
		PlayerChatComponent->OnChatMessageListChanged.AddUObject(this, &ULxChatWidget::HandleChatMessageListChanged);
	}

	RefreshChatMessageList();
}

bool ULxChatWidget::SendChatInputText(const FText& InMessageText)
{
	if (!PlayerChatComponent)
	{
		BindOwningPlayerChatComponent();
	}

	if (!PlayerChatComponent)
	{
		return false;
	}

	const bool bSent = PlayerChatComponent->SubmitPlayerChatMessage(InMessageText);
	if (bSent && IsComposing())
	{
		bComposing = false;
		UWidgetBlueprintLibrary::SetFocusToGameViewport();
		if (ULxUIManager* Manager = GetOwningUIManager()) Manager->RefreshCursorState();
		RestartMessageTimeout();
	}
	return bSent;
}

void ULxChatWidget::SubmitPlayerChatMessage(const FText& InMessageText)
{
	SendChatInputText(InMessageText);
}

void ULxChatWidget::AddLocalSystemMessage(const FText& InMessageText)
{
	if (PlayerChatComponent)
	{
		PlayerChatComponent->AddLocalSystemMessage(InMessageText);
	}
}

void ULxChatWidget::AddLocalDebugMessage(const FText& InMessageText)
{
	if (PlayerChatComponent)
	{
		PlayerChatComponent->AddLocalDebugMessage(InMessageText);
	}
}

void ULxChatWidget::ClearLocalChatMessages()
{
	if (PlayerChatComponent)
	{
		PlayerChatComponent->ClearLocalChatMessages();
		return;
	}

	bHasNewMessage = false;
	HandleChatMessageListChanged({});
}

void ULxChatWidget::HandleChatMessageReceived(const FLxChatMessageData& InMessageData)
{
	// 聊天组件随后广播含这条消息的完整快照，由同一次刷新发布列表。
	bHasNewMessage = true;
}

void ULxChatWidget::HandleChatMessageListChanged(const TArray<FLxChatMessageData>& InMessageList)
{
	MessageSnapshot = InMessageList;
	if (bHasNewMessage && !MessageSnapshot.IsEmpty())
	{
		SetVisibility(ESlateVisibility::Visible);
		if (!bComposing) RestartMessageTimeout();
	}
	RequestUIRefresh();
}

void ULxChatWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	ChatMessageUIDataList.Reset();
	ChatMessageUIDataList.Reserve(MessageSnapshot.Num());

	for (int32 Index = 0; Index < MessageSnapshot.Num(); ++Index)
	{
		if (ULxUITextData* MessageUIData = BuildChatMessageUIData(MessageSnapshot[Index], Index % 2 == 0))
		{
			ChatMessageUIDataList.Add(MessageUIData);
		}
	}

	const bool bNotifyNewMessage = bHasNewMessage && !ChatMessageUIDataList.IsEmpty();
	bHasNewMessage = false;
	if (bNotifyNewMessage) OnChatMessageAdded(ChatMessageUIDataList.Last());
	OnChatMessageListUpdated(ChatMessageUIDataList);
}

void ULxChatWidget::BindOwningPlayerChatComponent()
{
	ALxPlayerController* PlayerController = Cast<ALxPlayerController>(GetOwningPlayer());
	SetPlayerChatComponent(PlayerController ? PlayerController->GetPlayerChatComponent() : nullptr);
}

void ULxChatWidget::UnbindPlayerChatComponent()
{
	if (!PlayerChatComponent)
	{
		return;
	}

	PlayerChatComponent->OnChatMessageReceived.RemoveAll(this);
	PlayerChatComponent->OnChatMessageListChanged.RemoveAll(this);
	PlayerChatComponent = nullptr;
}

void ULxChatWidget::RefreshChatMessageList()
{
	if (!PlayerChatComponent)
	{
		ChatMessageUIDataList.Reset();
		OnChatMessageListUpdated(ChatMessageUIDataList);
		return;
	}

	HandleChatMessageListChanged(PlayerChatComponent->GetChatMessageList());
}

ULxUITextData* ULxChatWidget::BuildChatMessageUIData(const FLxChatMessageData& InMessageData, bool bInIsDarkColor)
{
	ULxUITextData* MessageUIData = NewObject<ULxUITextData>(this);
	if (!MessageUIData)
	{
		return nullptr;
	}

	MessageUIData->DisplayText = BuildChatDisplayText(InMessageData);
	MessageUIData->IsDarkColor = bInIsDarkColor;
	return MessageUIData;
}

FText ULxChatWidget::BuildChatDisplayText(const FLxChatMessageData& InMessageData) const
{
	FString DisplayString = InMessageData.MessageText;
	if (InMessageData.SourceType == ELxChatMessageSourceType::Player && !InMessageData.SpeakerName.IsEmpty())
	{
		DisplayString = FString::Printf(TEXT("%s：%s"), *InMessageData.SpeakerName, *InMessageData.MessageText);
	}

	FLxRichStyledText StyledText;
	StyledText.TextStyleIDTag = GetMessageStyleIDTag(InMessageData.SourceType);
	StyledText.Text = FText::FromString(DisplayString);
	return StyledText.GetStyledText();
}

FGameplayTag ULxChatWidget::GetMessageStyleIDTag(ELxChatMessageSourceType InSourceType) const
{
	switch (InSourceType)
	{
	case ELxChatMessageSourceType::Player:
		return PlayerMessageStyleIDTag;
	case ELxChatMessageSourceType::System:
		return SystemMessageStyleIDTag;
	case ELxChatMessageSourceType::Debug:
		return DebugMessageStyleIDTag;
	default:
		return FGameplayTag();
	}
}
