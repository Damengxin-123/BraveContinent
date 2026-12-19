#include "LxPauseMenuWidget.h"

#include "Components/Button.h"
#include "Engine/GameInstance.h"
#include "InputCoreTypes.h"
#include "LxSettingsWidget.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"

void ULxPauseMenuWidget::NativeConstruct()
{
	SetIsFocusable(true);
	bUseKeyboardMenuSelection = false;
	Super::NativeConstruct();
	if (UButton* Button = Cast<UButton>(GetWidgetFromName(TEXT("脱离卡死"))))
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::UnstuckCharacter);
	ReceivePanelChanged();
}

void ULxPauseMenuWidget::NativeDestruct()
{
	if (UButton* Button = Cast<UButton>(GetWidgetFromName(TEXT("脱离卡死"))))
		Button->OnClicked.RemoveDynamic(this, &ThisClass::UnstuckCharacter);
	RegisterSettingsWidget(nullptr);
	bSettingsOpen = false;
	Super::NativeDestruct();
}

void ULxPauseMenuWidget::RegisterSettingsWidget(ULxSettingsWidget* InSettingsWidget)
{
	if (SettingsWidget == InSettingsWidget) return;
	if (SettingsWidget)
	{
		SettingsWidget->OnCloseRequested.RemoveDynamic(this, &ThisClass::HandleSettingsClosed);
		if (SettingsWidget->IsEditing()) SettingsWidget->CancelSettings();
	}
	SettingsWidget = InSettingsWidget;
	if (SettingsWidget)
	{
		SettingsWidget->OnCloseRequested.AddUniqueDynamic(this, &ThisClass::HandleSettingsClosed);
		if (bSettingsOpen) SettingsWidget->BeginEditing();
	}
}

void ULxPauseMenuWidget::OpenSettings()
{
	if (!SettingsWidget) { SetStatus(TEXT("游戏设置界面不可用。")); return; }
	bSettingsOpen = true;
	SettingsWidget->BeginEditing();
	ReceivePanelChanged();
	SettingsWidget->FocusSettings();
}

void ULxPauseMenuWidget::HandleSettingsClosed(bool bApplied)
{
	bSettingsOpen = false;
	ReceivePanelChanged();
	SetKeyboardFocus();
}

bool ULxPauseMenuWidget::CancelInputKeyCaptureIfActive()
{
	if (!bSettingsOpen || !SettingsWidget || !SettingsWidget->IsCapturingInputKey()) return false;
	SettingsWidget->CancelInputKeyCapture();
	return true;
}

bool ULxPauseMenuWidget::CloseTopPausePage()
{
	if (CancelInputKeyCaptureIfActive()) return true;
	if (!bSettingsOpen || !SettingsWidget) return false;
	SettingsWidget->CancelSettings();
	return true;
}

void ULxPauseMenuWidget::ResumeGame()
{
	if (ALxPlayerController* Controller = Cast<ALxPlayerController>(GetOwningPlayer())) Controller->ResumeFromPauseMenu();
}

void ULxPauseMenuWidget::UnstuckCharacter()
{
	if (bSettingsOpen) return;
	SetStatus(TEXT("正在查找附近的安全落脚点…"));
	if (UButton* Button = Cast<UButton>(GetWidgetFromName(TEXT("脱离卡死")))) Button->SetIsEnabled(false);
	ALxPlayerController* Controller = Cast<ALxPlayerController>(GetOwningPlayer());
	if (!Controller || !Controller->RequestUnstuck()) HandleUnstuckResult(false);
}

void ULxPauseMenuWidget::HandleUnstuckResult(bool bSucceeded)
{
	if (UButton* Button = Cast<UButton>(GetWidgetFromName(TEXT("脱离卡死")))) Button->SetIsEnabled(true);
	if (bSucceeded) ResumeGame();
	else SetStatus(TEXT("附近没有可安全站立的落脚点，角色仍在原地。"));
}

void ULxPauseMenuWidget::ReturnToMainMenu()
{
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	// 主菜单流程负责先关闭暂停再设置新界面的输入焦点，不能随后再次恢复游戏输入。
	if (!Menu || !Menu->ReturnToMenu())
		SetStatus(Menu && !Menu->GetStatus().IsEmpty() ? Menu->GetStatus() : TEXT("当前无法保存并返回主菜单，请重试。"));
}

void ULxPauseMenuWidget::QuitGame()
{
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (!Menu) { SetStatus(TEXT("存档流程不可用，尚未退出游戏。")); return; }
	Menu->QuitGame();
	SetStatus(Menu->GetStatus());
}

void ULxPauseMenuWidget::SetStatus(const FString& Message)
{
	StatusText = FText::FromString(Message);
	ReceiveStatusChanged(StatusText);
}

FReply ULxPauseMenuWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (KeyEvent.GetKey() == EKeys::Escape)
	{
		if (!KeyEvent.IsRepeat() && !CloseTopPausePage()) ResumeGame();
		return FReply::Handled();
	}
	bUseKeyboardMenuSelection = true;
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

FReply ULxPauseMenuWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!MouseEvent.GetCursorDelta().IsNearlyZero()) bUseKeyboardMenuSelection = false;
	return Super::NativeOnMouseMove(Geometry, MouseEvent);
}

ESlateVisibility ULxPauseMenuWidget::GetMenuSelectionVisibility(FName ButtonName) const
{
	if (bSettingsOpen) return ESlateVisibility::Hidden;
	const FName Names[] = {TEXT("游戏设置"), TEXT("返回主菜单"), TEXT("继续游戏"), TEXT("脱离卡死"), TEXT("退出游戏")};
	// 优先采用最近输入方式的状态，再查另一种状态；无操作时指向默认的继续游戏。
	for (bool bCheckFocus : {bUseKeyboardMenuSelection, !bUseKeyboardMenuSelection})
	{
		for (FName Name : Names)
		{
			const auto* Button = Cast<UButton>(GetWidgetFromName(Name));
			if (Button && Button->GetIsEnabled() && (bCheckFocus ? Button->HasAnyUserFocus() : Button->IsHovered()))
				return ButtonName == Name ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
		}
	}
	return ButtonName == TEXT("继续游戏") ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
}
