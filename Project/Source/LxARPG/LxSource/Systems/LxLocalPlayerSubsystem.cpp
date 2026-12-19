#include "LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Blueprint/UserWidget.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "LxARPG/LxSource/UI/Interaction/LxInteractionUIManager.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"

void ULxLocalPlayerSubsystem::Deinitialize()
{
	if (m_pUIManager)
	{
		m_pUIManager->RemoveFromParent();
	}

	m_pUIManager = nullptr;
	m_pControlledCharacter = nullptr;
	QuestSyncModule.SetSource(nullptr);
	m_pPlayerController = nullptr;

	Super::Deinitialize();
}

ULxLocalPlayerSubsystem* ULxLocalPlayerSubsystem::GetFromLocalPlayer(const ULocalPlayer* LocalPlayer)
{
	if (!LocalPlayer)
	{
		return nullptr;
	}

	return LocalPlayer->GetSubsystem<ULxLocalPlayerSubsystem>();
}

ULxInteractionUIManager* ULxLocalPlayerSubsystem::GetInteractionUIManager() const
{
	return m_pUIManager ? m_pUIManager->GetInteractionUIManager() : nullptr;
}

void ULxLocalPlayerSubsystem::SetGameState(const ELxGameState InGameState)
{
	if (m_GameState == InGameState)
	{
		return;
	}

	const ELxGameState PreviousState = m_GameState;
	m_GameState = InGameState;
	OnGameStateChanged.Broadcast(PreviousState, m_GameState);
}

bool ULxLocalPlayerSubsystem::IsCharacterFeatureAvailable() const
{
	return (m_GameState == ELxGameState::InGame || m_GameState == ELxGameState::InOnlineGame)
		&& (!m_pPlayerController || (!m_pPlayerController->IsPauseMenuOpen() && !m_pPlayerController->IsAwaitingRespawn()));
}

void ULxLocalPlayerSubsystem::SetPlayerControllerQuote(ALxPlayerController* InPlayerController)
{
	// 游戏实例和本地玩家跨地图保留，旧控件的 GetWorld 也可能重新解析到新世界。
	// 控制器变化时重建界面，不能复用旅行时已从视口移除、仍绑定旧输入的实例。
	if (m_pPlayerController != InPlayerController)
	{
		if (m_pUIManager) m_pUIManager->RemoveFromParent();
		m_pUIManager = nullptr;
		m_pControlledCharacter = nullptr;
		QuestSyncModule.SetSource(nullptr);
	}
	m_pPlayerController = InPlayerController;

	if (!m_pPlayerController)
	{
		return;
	}

	const ULxGameSettings* GameSettings = GetDefault<ULxGameSettings>();
	if (m_pUIManager && m_pUIManager->GetWorld() != InPlayerController->GetWorld())
	{
		m_pUIManager->RemoveFromParent();
		m_pUIManager = nullptr;
	}

	if (!m_pUIManager && GameSettings && !GameSettings->UIManagerClass.IsNull())
	{
		// 玩家控制器就绪后再加载界面蓝图，避免配置读取触发过早的资产加载。
		if (UClass* ManagerClass = GameSettings->UIManagerClass.LoadSynchronous())
		{
			m_pUIManager = CreateWidget<ULxUIManager>(m_pPlayerController, ManagerClass);
		}
		if (m_pUIManager)
		{
			m_pUIManager->RefreshUI();
			m_pUIManager->AddToPlayerScreen(10);
		}
	}

	if (m_pUIManager)
	{
		m_pUIManager->SetPlayerController(InPlayerController);
		m_pUIManager->SetControlledCharacter(m_pControlledCharacter);
	}
}

void ULxLocalPlayerSubsystem::SetControlledCharacter(ALxBaseCharacter* InCharacter)
{
	if (m_pControlledCharacter == InCharacter)
	{
		return;
	}

	m_pControlledCharacter = InCharacter;
	QuestSyncModule.SetSource(InCharacter ? InCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr);

	if (m_pUIManager)
	{
		m_pUIManager->SetControlledCharacter(InCharacter);
	}
}
