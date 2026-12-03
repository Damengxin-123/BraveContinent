#include "LxPlayerMoveInputModule.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterLocomotionComponent.h"

#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestComponent.h"

namespace
{
	bool IsMoveModuleControlledByLocalPlayer(const ALxBaseCharacter* InCharacter)
	{
		const APlayerController* PlayerController = InCharacter
			? Cast<APlayerController>(InCharacter->GetController())
			: nullptr;
		return PlayerController && PlayerController->GetLocalPlayer();
	}
}

void ULxPlayerMoveInputModule::InitializeModule(ULxPlayerControlComponent* InOwnerComponent)
{
	Super::InitializeModule(InOwnerComponent);
	if (!m_pOwnerCharacter)
	{
		m_pOwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
	}
	if (!m_pBehaviorControlComponent && m_pOwnerCharacter)
	{
		m_pBehaviorControlComponent = m_pOwnerCharacter->GetCharacterBehaviorControlComponent();
	}
	if (!IsMoveModuleControlledByLocalPlayer(m_pOwnerCharacter))
	{
		UnregisterAllInputActionReceives();
		return;
	}

	RegisterInputActionReceive(m_MoveWInputActionID);
	RegisterInputActionReceive(m_MoveSInputActionID);
	RegisterInputActionReceive(m_MoveAInputActionID);
	RegisterInputActionReceive(m_MoveDInputActionID);
	RegisterInputActionReceive(m_LookXInputActionID);
	RegisterInputActionReceive(m_LookYInputActionID);
	RegisterInputActionReceive(m_JumpInputActionID);
	RegisterInputActionReceive(ELxInputActionID::Sprint);
	RegisterInputActionReceive(ELxInputActionID::Dodge);
}

void ULxPlayerMoveInputModule::ShutdownModule()
{
	if (m_pOwnerCharacter && m_pOwnerCharacter->GetCharacterLocomotionComponent())
		m_pOwnerCharacter->GetCharacterLocomotionComponent()->SetSprintRequested(false);
	m_pBehaviorControlComponent = nullptr;
	m_pOwnerCharacter = nullptr;
	Super::ShutdownModule();
}

void ULxPlayerMoveInputModule::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	if (!m_pBehaviorControlComponent)
	{
		m_pOwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
		m_pBehaviorControlComponent = m_pOwnerCharacter
			? m_pOwnerCharacter->GetCharacterBehaviorControlComponent()
			: nullptr;
	}
	if (!m_pBehaviorControlComponent)
	{
		return;
	}
	if (!IsMoveModuleControlledByLocalPlayer(m_pOwnerCharacter))
	{
		return;
	}

	const auto* Player = Cast<ALxPlayerCharacter>(m_pOwnerCharacter);
	const bool bDriving = Player && Player->GetCompanionComponent()->IsDriving();
	if (Player && Player->GetRestComponent()->IsResting())
	{
		if (InInputActionID == m_JumpInputActionID && InValue.m_blValue) Player->GetRestComponent()->StopRest();
		if (InInputActionID != m_LookXInputActionID && InInputActionID != m_LookYInputActionID) return;
	}

	if (InInputActionID == m_MoveWInputActionID || InInputActionID == m_MoveAInputActionID
		|| InInputActionID == m_MoveDInputActionID || InInputActionID == m_MoveSInputActionID)
	{
		// 交互入口不占用鼠标，打开背包或菜单后则停止给载具发送方向。
		if (bDriving && CastChecked<APlayerController>(Player->GetController())->bShowMouseCursor) return;
		m_pBehaviorControlComponent->HandleMoveInput(InValue.m_sVector2D);
	}
	else if (InInputActionID == ELxInputActionID::Sprint)
	{
		if (auto* Locomotion = m_pOwnerCharacter->GetCharacterLocomotionComponent())
			Locomotion->SetSprintRequested(InValue.m_blValue && !bDriving);
	}
	else if (InInputActionID == ELxInputActionID::Dodge && InValue.m_blValue && !bDriving)
	{
		if (auto* Actions = m_pOwnerCharacter->FindComponentByClass<ULxEquipmentVisualComponent>()) Actions->Dodge();
	}
	else if (InInputActionID == m_JumpInputActionID)
	{
		m_pBehaviorControlComponent->HandleJumpInput(InValue.m_blValue);
	}
	else if (InInputActionID == m_LookXInputActionID || InInputActionID == m_LookYInputActionID)
	{
		m_pBehaviorControlComponent->HandleLookInput(InValue.m_sVector2D);
	}
}
