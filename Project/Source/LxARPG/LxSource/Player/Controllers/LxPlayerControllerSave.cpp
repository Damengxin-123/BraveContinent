#include "LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANPlayerComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"

void ALxPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ALxPlayerController, SessionCharacterIndex, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ALxPlayerController, SessionCharacterConfigID, COND_OwnerOnly);
}

void ALxPlayerController::Destroyed()
{
	// Super 会先销毁或解除角色，再调用游戏模式 Logout，必须在此时采集最后位置。
	if (HasAuthority() && GetNetMode() == NM_DedicatedServer)
		if (auto* Connection = FindComponentByClass<ULxLANPlayerComponent>()) Connection->SaveDedicatedOnDisconnect();
	if (HasAuthority() && GetPawn())
		if (auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()); Global && Global->GetSaveManager() && !Global->GetSaveManager()->IsReadOnly())
			if (Global->GetSaveManager()->CachePlayerLocation(this) && !Global->RequestSaveGame())
				UE_LOG(LogTemp, Warning, TEXT("玩家退出位置已缓存，地图保存暂未成功，将在下一次保存时重试。"));
	FinishMapSpawnRegion();
	Super::Destroyed();
}

bool ALxPlayerController::SetSessionCharacterIdentity(const FGuid& CharacterIndex, FGameplayTag ConfigID)
{
	if (!HasAuthority() || GetPawn() || !CharacterIndex.IsValid() || !ConfigID.IsValid()) return false;
	FLxCharacterSaveRecord Record; Record.CharacterConfigID = ConfigID; FString Error;
	if (!LxCharacterRace::ResolveCharacterRecord(Record, Error)) return false;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (const auto* Other = Cast<ALxPlayerController>(It->Get()); Other && Other != this && Other->GetSessionCharacterIndex() == CharacterIndex) return false;
	SessionCharacterIndex = CharacterIndex; SessionCharacterConfigID = ConfigID; ForceNetUpdate(); return true;
}

void ALxPlayerController::SubmitLocalCharacterIdentity()
{
	if (GetNetMode() != NM_Client || HasAuthority() || !IsLocalController() || !GetNetConnection() || !GetGameInstance()) return;
	if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); LAN && LAN->IsRemoteSession()) return;
	auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>(); FGuid Index; FGameplayTag Config;
	if (Menu && Menu->GetLocalCharacterIdentity(Index, Config)) ServerSubmitCharacterIdentity(Index, Config);
}

void ALxPlayerController::ServerSubmitCharacterIdentity_Implementation(const FGuid& CharacterIndex, FGameplayTag ConfigID)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); LAN && LAN->IsHosting()) return;
	if (!SetSessionCharacterIdentity(CharacterIndex, ConfigID)) return;
	if (auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>()) Mode->RestartPlayer(this);
}

bool ALxPlayerController::PrepareMapSpawnRegion(const FTransform& TargetTransform)
{
	if (!HasAuthority() || GetPawn() || TargetTransform.ContainsNaN()) return false;
	PendingMapSpawnTransform = TargetTransform; bWaitingForMapSpawn = true;
	const UWorld* World = GetWorld();
	const auto* Partition = World ? World->GetSubsystem<UWorldPartitionSubsystem>() : nullptr;
	return !World || !World->GetWorldPartition() || !Partition || Partition->IsStreamingCompleted(this);
}

void ALxPlayerController::GetStreamingSourceLocationAndRotation(FVector& OutLocation, FRotator& OutRotation) const
{
	if (HasAuthority() && bWaitingForMapSpawn)
	{
		OutLocation = PendingMapSpawnTransform.GetLocation(); OutRotation = PendingMapSpawnTransform.Rotator(); return;
	}
	Super::GetStreamingSourceLocationAndRotation(OutLocation, OutRotation);
}
