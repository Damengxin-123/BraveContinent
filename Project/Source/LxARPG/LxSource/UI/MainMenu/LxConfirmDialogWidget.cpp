#include "LxConfirmDialogWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"

void ULxConfirmDialogWidget::OpenQuestNotice(const FText& Title, const FText& Message)
{
	OnResponse.AddUniqueDynamic(this, &ThisClass::DismissQuestNotice);
	OpenRequiredDialog(Title, Message, INVTEXT("确定"));
}

void ULxConfirmDialogWidget::DismissQuestNotice(bool bConfirmed)
{
	if (auto* Manager = GetOwningUIManager()) Manager->UnmountRoleWindow(this);
}
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"
#include "LxARPG/LxSource/UI/UICore/LxUITitleBarWidget.h"

void ULxConfirmDialogWidget::CloseUIDisplay()
{
	EndUIDrag();
	Cancel();
}

void ULxConfirmDialogWidget::NativeConstruct()
{
	Super::NativeConstruct(); SetIsFocusable(true);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("ConfirmButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Confirm);
	for (const TCHAR* Name : {TEXT("CancelButton"), TEXT("CloseButton")})
		if (auto* Button = Cast<UButton>(GetWidgetFromName(Name))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Cancel);
}

void ULxConfirmDialogWidget::OpenDialog(FText Title, FText Message, FText ConfirmLabel)
{
	if (auto* TitleBar = Cast<ULxUITitleBarWidget>(GetWidgetFromName(TEXT("窗口标题栏"))))
		TitleBar->SetTitlePresentation(Title, bRequiredResponse ? FText::GetEmpty() : TitleBar->GetWindowSubtitle());
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("TitleText")))) Text->SetText(Title);
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("MessageText")))) Text->SetText(Message);
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("ConfirmButton文字")))) Text->SetText(ConfirmLabel);
	SetVisibility(ESlateVisibility::Visible); ReceiveDialogOpened();
	if (GetOwningLocalPlayer()) SetKeyboardFocus();
}

void ULxConfirmDialogWidget::OpenRequiredDialog(FText Title, FText Message, FText ConfirmLabel)
{
	bRequiredResponse = true;
	for (const TCHAR* Name : {TEXT("CancelButton"), TEXT("CloseButton")})
	{
		if (UWidget* Button = GetWidgetFromName(Name)) Button->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (auto* TitleBar = Cast<ULxUITitleBarWidget>(GetWidgetFromName(TEXT("窗口标题栏"))))
	{
		TitleBar->SetTitleCloseButtonVisible(false);
		TitleBar->SetTitleDragEnabled(false);
	}
	if (UWidget* Window = GetWidgetFromName(TEXT("窗口缩放")))
	{
		if (auto* WindowSlot = Cast<UCanvasPanelSlot>(Window->Slot))
		{
			// 以整个视口为居中范围，保留蓝图缩放盒在窄视口中的适配。
			WindowSlot->SetAnchors(FAnchors(0.00f, 0.00f, 1.00f, 1.00f));
			WindowSlot->SetAlignment(FVector2D::ZeroVector);
			WindowSlot->SetOffsets(FMargin(0.00f));
		}
	}
	if (UWidget* Button = GetWidgetFromName(TEXT("ConfirmButton")))
	{
		if (auto* ButtonSlot = Cast<UCanvasPanelSlot>(Button->Slot))
		{
			ButtonSlot->SetAnchors(FAnchors(0.50f, ButtonSlot->GetAnchors().Minimum.Y));
			ButtonSlot->SetAlignment(FVector2D(0.50f, ButtonSlot->GetAlignment().Y));
			ButtonSlot->SetPosition(FVector2D(0.00f, ButtonSlot->GetPosition().Y));
		}
	}
	OpenDialog(Title, Message, ConfirmLabel);
	SetDialogStatus(Message, true);
}

void ULxConfirmDialogWidget::SetDialogStatus(const FText& Message, bool bConfirmEnabled)
{
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("MessageText")))) Text->SetText(Message);
	if (UWidget* Button = GetWidgetFromName(TEXT("ConfirmButton")))
	{
		Button->SetIsEnabled(bConfirmEnabled);
		if (bConfirmEnabled && IsVisible() && GetOwningLocalPlayer()) Button->SetKeyboardFocus();
	}
}

void ULxConfirmDialogWidget::Confirm()
{
	if (GetVisibility() == ESlateVisibility::Collapsed) return;
	if (!bRequiredResponse) SetVisibility(ESlateVisibility::Collapsed);
	OnResponse.Broadcast(true);
}

void ULxConfirmDialogWidget::Cancel()
{
	if (bRequiredResponse || GetVisibility() == ESlateVisibility::Collapsed) return;
	SetVisibility(ESlateVisibility::Collapsed); OnResponse.Broadcast(false);
}

FReply ULxConfirmDialogWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape) { Cancel(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(Geometry, Event);
}
