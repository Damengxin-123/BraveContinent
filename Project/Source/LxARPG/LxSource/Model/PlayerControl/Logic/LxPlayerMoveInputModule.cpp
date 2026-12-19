#include "LxPlayerMoveInputModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"

#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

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
	if (!IsValid(CharacterTransaction) && m_pOwnerCharacter)
	{
		CharacterTransaction = m_pOwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>();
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
	if (IsValid(CharacterTransaction)) CharacterTransaction->SetSprintRequested(false);
	CharacterTransaction = nullptr;
	m_pOwnerCharacter = nullptr;
	Super::ShutdownModule();
}

void ULxPlayerMoveInputModule::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	if (!IsValid(CharacterTransaction))
	{
		m_pOwnerCharacter = Cast<ALxBaseCharacter>(GetOwner());
		CharacterTransaction = m_pOwnerCharacter
			? m_pOwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>()
			: nullptr;
	}
	if (!IsValid(CharacterTransaction))
	{
		return;
	}
	if (!IsMoveModuleControlledByLocalPlayer(m_pOwnerCharacter))
	{
		return;
	}

	const auto* Player = Cast<ALxPlayerCharacter>(m_pOwnerCharacter);
	const bool bDriving = Player && Player->GetCompanionComponent()->IsDriving();
	if (Player && CharacterTransaction->IsResting())
	{
		if (InInputActionID == m_JumpInputActionID && InValue.m_blValue) CharacterTransaction->StopRest();
		if (InInputActionID != m_LookXInputActionID && InInputActionID != m_LookYInputActionID) return;
	}

	if (InInputActionID == m_MoveWInputActionID || InInputActionID == m_MoveAInputActionID
		|| InInputActionID == m_MoveDInputActionID || InInputActionID == m_MoveSInputActionID)
	{
		// 交互入口不占用鼠标，打开背包或菜单后则停止给载具发送方向。
		if (bDriving && CastChecked<APlayerController>(Player->GetController())->bShowMouseCursor) return;
		CharacterTransaction->HandleMoveInput(InValue.m_sVector2D);
	}
	else if (InInputActionID == ELxInputActionID::Sprint)
	{
		CharacterTransaction->SetSprintRequested(InValue.m_blValue && !bDriving);
	}
	else if (InInputActionID == ELxInputActionID::Dodge && InValue.m_blValue && !bDriving)
	{
		CharacterTransaction->Dodge();
	}
	else if (InInputActionID == m_JumpInputActionID)
	{
		CharacterTransaction->HandleJumpInput(InValue.m_blValue);
	}
	else if (InInputActionID == m_LookXInputActionID || InInputActionID == m_LookYInputActionID)
	{
		CharacterTransaction->HandleLookInput(InValue.m_sVector2D);
	}
}
