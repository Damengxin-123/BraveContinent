#include "LxPlayerController.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/Input/Logic/LxInputComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"

namespace
{
	/** 通过本地玩家获取当前世界的 UI 管理器。 */
	ULxUIManager* FindRespawnUI(const ALxPlayerController& Controller)
	{
		const ULxLocalPlayerSubsystem* Local = ULxLocalPlayerSubsystem::GetFromLocalPlayer(Controller.GetLocalPlayer());
		return Local ? Local->GetUIManager() : nullptr;
	}
}

void ALxPlayerController::BeginPlayerRespawn(ALxPlayerCharacter* DeadCharacter)
{
	if (!HasAuthority() || !DeadCharacter || DeadCharacter != GetPawn() || PendingRespawnCharacter == DeadCharacter) return;
	PendingRespawnCharacter = DeadCharacter;
	RespawnSequence = RespawnSequence == MAX_int32 ? 1 : RespawnSequence + 1;
	ClientShowDeathNotice(RespawnSequence);
}

void ALxPlayerController::CancelRespawnForPawnChange(APawn* NewPawn)
{
	if (HasAuthority() && PendingRespawnCharacter.IsValid() && PendingRespawnCharacter.Get() != NewPawn)
	{
		PendingRespawnCharacter.Reset();
		ClientFinishRespawn(RespawnSequence, true);
	}
}

void ALxPlayerController::ClientShowDeathNotice_Implementation(int32 DeathId)
{
	if (LocalRespawnId == DeathId) return;
	ResumeFromPauseMenu();
	if (m_pInputComponent) m_pInputComponent->ReleaseHeldInputActions();
	LocalRespawnId = DeathId;
	bRespawnRequestPending = false;
	RefreshDeathNotice();
}

void ALxPlayerController::RefreshDeathNotice()
{
	if (IsAwaitingRespawn())
	{
		if (ULxUIManager* UI = FindRespawnUI(*this)) UI->ShowDeathNotice();
	}
}

void ALxPlayerController::RequestRespawn()
{
	if (!IsLocalController() || !IsAwaitingRespawn() || bRespawnRequestPending) return;
	bRespawnRequestPending = true;
	if (ULxUIManager* UI = FindRespawnUI(*this)) UI->UpdateDeathNotice(true);
	ServerRequestRespawn(LocalRespawnId);
}

void ALxPlayerController::ServerRequestRespawn_Implementation(int32 DeathId)
{
	ALxPlayerCharacter* DeadCharacter = PendingRespawnCharacter.Get();
	if (DeathId != RespawnSequence || !DeadCharacter || DeadCharacter != GetPawn()) return;
	auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>();
	const ULxCharacterDataTransactionComponent* Attributes = DeadCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const bool bSucceeded = (Attributes && Attributes->IsCharacterAlive()) || (Mode && Mode->TryRespawnPlayer(DeadCharacter));
	if (bSucceeded) PendingRespawnCharacter.Reset();
	ClientFinishRespawn(DeathId, bSucceeded);
}

void ALxPlayerController::ClientFinishRespawn_Implementation(int32 DeathId, bool bSucceeded)
{
	if (LocalRespawnId != DeathId) return;
	bRespawnRequestPending = false;
	if (bSucceeded) LocalRespawnId = 0;
	if (ULxUIManager* UI = FindRespawnUI(*this))
	{
		if (bSucceeded) UI->HideDeathNotice();
		else UI->UpdateDeathNotice(false);
	}
}
