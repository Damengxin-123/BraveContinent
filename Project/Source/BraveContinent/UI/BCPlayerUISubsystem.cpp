#include "UI/BCPlayerUISubsystem.h"
#include "UI/BCStatusWidget.h"
#include "UI/BCCharacterPanelWidget.h"
#include "Character/BCCharacter.h"
#include "GameFramework/PlayerController.h"

void UBCPlayerUISubsystem::AttachPlayer(APlayerController* Controller, ABCCharacter* Character)
{
	if (!Controller || !Controller->IsLocalController()) return;
	if (StatusWidget && StatusWidget->GetOwningPlayer() != Controller) ReleasePlayer();
	BoundController = Controller;
	BoundCharacter = Character;
	if (!StatusWidget)
	{
		UClass* WidgetClass = LoadClass<UBCStatusWidget>(nullptr, TEXT("/Game/开发测试/早期原型/基础框架/界面/角色数据.角色数据_C"));
		if (!WidgetClass) { UE_LOG(LogTemp, Error, TEXT("缺少角色数据界面蓝图，请生成基础框架资产。")); return; }
		StatusWidget = CreateWidget<UBCStatusWidget>(Controller, WidgetClass);
		if (!StatusWidget) return;
		StatusWidget->AddToPlayerScreen();
		StatusWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	StatusWidget->BindCharacter(Character);
	if (CharacterPanel) CharacterPanel->BindCharacter(Character);
}

void UBCPlayerUISubsystem::ReleasePlayer()
{
	if (CharacterPanel)
	{
		CharacterPanel->BindCharacter(nullptr);
		CharacterPanel->RemoveFromParent();
		CharacterPanel = nullptr;
	}
	if (StatusWidget)
	{
		StatusWidget->BindCharacter(nullptr);
		StatusWidget->RemoveFromParent();
		StatusWidget = nullptr;
	}
	BoundController.Reset();
	BoundCharacter.Reset();
}

void UBCPlayerUISubsystem::SetDetailsVisible(bool bVisible)
{
	if (StatusWidget)
	{
		StatusWidget->SetDetailsVisible(bVisible);
		StatusWidget->SetVisibility(bVisible ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (bVisible && !CharacterPanel && BoundController.IsValid())
	{
		UClass* PanelClass = LoadClass<UBCCharacterPanelWidget>(nullptr, TEXT("/Game/开发测试/早期原型/角色系统/界面/角色面板.角色面板_C"));
		if (PanelClass)
		{
			CharacterPanel = CreateWidget<UBCCharacterPanelWidget>(BoundController.Get(), PanelClass);
			if (CharacterPanel)
			{
				CharacterPanel->BindCharacter(BoundCharacter.Get());
				CharacterPanel->AddToPlayerScreen(30);
			}
		}
	}
	if (CharacterPanel) CharacterPanel->SetPanelOpen(bVisible);
}

void UBCPlayerUISubsystem::FocusCharacterPanel()
{
	if (CharacterPanel && CharacterPanel->IsVisible()) CharacterPanel->SetKeyboardFocus();
}

void UBCPlayerUISubsystem::Deinitialize()
{
	ReleasePlayer();
	Super::Deinitialize();
}
