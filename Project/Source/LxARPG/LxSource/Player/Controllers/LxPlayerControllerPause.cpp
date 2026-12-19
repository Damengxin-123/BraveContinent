#include "LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "Engine/GameInstance.h"

#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SViewport.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSettings.h"
#include "LxARPG/LxSource/UI/MainMenu/LxPauseMenuWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Model/Input/Logic/LxInputComponent.h"
#include "LxARPG/LxSource/World/Travel/LxRegionTravelComponent.h"

namespace
{
	/** 仅在游戏视口或本地游戏界面拥有焦点时截获 Esc，避免编辑器快捷键抢先结束 PIE。 */
	class FLxPauseMenuInputProcessor : public IInputProcessor
	{
	public:
		/** 以弱引用记录所属控制器，不延长关卡生命周期。 */
		explicit FLxPauseMenuInputProcessor(ALxPlayerController* InController) : Controller(InController) {}
		/** 暂停快捷键不需要逐帧工作。 */
		virtual void Tick(float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
		/** 长按只消费重复事件，避免菜单反复开关。 */
		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			ALxPlayerController* Player = Controller.Get();
			const FKey Key = Event.GetKey();
            if ((Key != EKeys::Escape && Key != EKeys::M && Key != EKeys::Enter)
				|| !Player || !Player->IsLocalController() || !Player->GetPawn()) return false;
			ULxLocalPlayerSubsystem* Local = ULxLocalPlayerSubsystem::GetFromLocalPlayer(Player->GetLocalPlayer());
			UGameViewportClient* Viewport = Player->GetWorld() ? Player->GetWorld()->GetGameViewport() : nullptr;
			// 只认可本视口及其游戏控件的焦点，不拦截编辑器其他窗口中的 Esc。
			const auto HasFocus = [&SlateApp, &Event](const TSharedPtr<SWidget>& Widget)
			{
				return Widget.IsValid() && (SlateApp.GetUserFocusedWidget(Event.GetUserIndex()) == Widget
					|| SlateApp.HasUserFocusedDescendants(Widget.ToSharedRef(), Event.GetUserIndex()));
			};
            const bool bViewportFocused = Viewport && HasFocus(Viewport->GetGameViewportWidget());
			if (Key == EKeys::Enter)
			{
				ULxUIManager* UI = Local ? Local->GetUIManager() : nullptr;
				// 文本输入及数字输入框自己处理回车提交。
				const TSharedPtr<SWidget> FocusedWidget = SlateApp.GetUserFocusedWidget(Event.GetUserIndex());
				if (FocusedWidget && FocusedWidget->GetTypeAsString().Contains(TEXT("EditableText"))) return false;
				return !Event.IsRepeat() && UI && (bViewportFocused || HasFocus(UI->GetCachedWidget()))
					&& Local->IsCharacterFeatureAvailable() && !Player->IsPauseMenuOpen()
					&& !Player->IsAwaitingRespawn() && !UGameplayStatics::IsGamePaused(Player) && UI->BeginChatInput();
			}
            if (Key == EKeys::M)
            {
                ULxUIManager* UI = Local ? Local->GetUIManager() : nullptr;
                if (!UI || !Local->IsCharacterFeatureAvailable() || Player->IsPauseMenuOpen()
                    || Player->IsAwaitingRespawn() || UGameplayStatics::IsGamePaused(Player)) return false;
                // 聊天框及其他角色界面正在接收键盘输入时，保留原按键行为。
                if (!bViewportFocused && (!UI->IsWorldMapOpen() || !HasFocus(UI->GetCachedWidget()))) return false;
                return Event.IsRepeat() || UI->ToggleWorldMap();
            }
            const bool bInGame = bViewportFocused
				|| (Player->GetPauseMenuWidget() && HasFocus(Player->GetPauseMenuWidget()->GetCachedWidget()))
				|| (Local && Local->GetUIManager() && HasFocus(Local->GetUIManager()->GetCachedWidget()));
			if (!bInGame) return false;
			if (Event.IsRepeat()) return true;
            // 联机窗口位于暂停菜单上方，Esc 优先关闭或等待其保存。
            if (auto* LAN = Player->GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); LAN && LAN->IsPanelOpen())
            { LAN->ClosePanel(); return true; }
			if (ULxPauseMenuWidget* Pause = Player->GetPauseMenuWidget(); Pause && Pause->CloseTopPausePage()) return true;
			if (!Player->IsPauseMenuOpen() && !Player->IsAwaitingRespawn() && Local)
			{
				if (ULxUIManager* UI = Local->GetUIManager(); UI && UI->CloseTopGameplayWindow()) return true;
			}
			return Player->TogglePauseMenu();
		}
	private:
		/** 当前游戏的控制器，销毁后不再响应。 */
		TWeakObjectPtr<ALxPlayerController> Controller;
	};
}

void ALxPlayerController::InitializePauseMenuInput()
{
	if (!IsLocalController() || !FSlateApplication::IsInitialized() || PauseInputProcessor.IsValid()) return;
	PauseInputProcessor = MakeShared<FLxPauseMenuInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(PauseInputProcessor, 0);
}

bool ALxPlayerController::TogglePauseMenu()
{
	if (IsAwaitingRespawn() || GetRegionTravelComponent()->IsTravelling()) return true;
	if (IsPauseMenuOpen())
	{
		ResumeFromPauseMenu();
		return true;
	}
	ULxLocalPlayerSubsystem* Local = GET_LOCAL_PLAYER_SYSTEM();
	if (!IsLocalController() || !GetPawn() || !Local || !Local->IsCharacterFeatureAvailable()
		|| UGameplayStatics::IsGamePaused(this)) return false;
	UClass* WidgetClass = GetDefault<ULxMainMenuSettings>()->PauseMenuWidgetClass.LoadSynchronous();
	ULxPauseMenuWidget* NewMenu = WidgetClass ? CreateWidget<ULxPauseMenuWidget>(this, WidgetClass) : nullptr;
	if (!NewMenu) return false;
	// 暂停前先派发按键释放，避免疾跑、蓄力或鼠标显示键在恢复后卡住。
	if (m_pInputComponent) m_pInputComponent->ReleaseHeldInputActions();
	if (PlayerInput) PlayerInput->FlushPressedKeys();
	// 联机菜单仅屏蔽本地输入，不暂停主机世界或其他玩家。
	if (GetNetMode() == NM_Standalone && !SetPause(true)) return false;
	PauseMenuWidget = NewMenu;
	bCursorBeforePause = bShowMouseCursor;
	if (FSlateApplication::IsInitialized()) FocusBeforePause = FSlateApplication::Get().GetKeyboardFocusedWidget();
	PausedGameplayUI = Local->GetUIManager();
	if (PausedGameplayUI.IsValid())
	{
		PreviousGameplayVisibility = PausedGameplayUI->GetVisibility();
		PausedGameplayUI->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
	NewMenu->AddToViewport(1000);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(NewMenu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);
	bShowMouseCursor = true;
	return true;
}

void ALxPlayerController::ResumeFromPauseMenu()
{
	if (!PauseMenuWidget) return;
	if (GetNetMode() == NM_Standalone && !SetPause(false)) return;
	PauseMenuWidget->RemoveFromParent();
	PauseMenuWidget = nullptr;
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
	if (PausedGameplayUI.IsValid()) PausedGameplayUI->SetVisibility(PreviousGameplayVisibility);
	if (PlayerInput) PlayerInput->FlushPressedKeys();
	if (bCursorBeforePause) ShowCursorFun();
	else HideCursorFun();
	if (FSlateApplication::IsInitialized())
	{
		if (TSharedPtr<SWidget> PreviousFocus = FocusBeforePause.Pin())
			FSlateApplication::Get().SetKeyboardFocus(PreviousFocus, EFocusCause::SetDirectly);
	}
	PausedGameplayUI.Reset();
	FocusBeforePause.Reset();
}

void ALxPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (WeatherViewActor.IsValid()) WeatherViewActor->Destroy();
	if (PauseInputProcessor.IsValid() && FSlateApplication::IsInitialized())
		FSlateApplication::Get().UnregisterInputPreProcessor(PauseInputProcessor);
	PauseInputProcessor.Reset();
	if (PauseMenuWidget)
	{
		SetPause(false);
		PauseMenuWidget->RemoveFromParent();
		PauseMenuWidget = nullptr;
	}
	PausedGameplayUI.Reset();
	FocusBeforePause.Reset();
	Super::EndPlay(EndPlayReason);
}
