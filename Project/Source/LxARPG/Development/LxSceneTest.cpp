#include "LxSceneTest.h"

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "Engine/LocalPlayer.h"
#include "LxARPG/LxSource/Systems/GameMode/LxLevelSettings.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSettings.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"

bool LxSceneTest::IsEnabled(UWorld* World)
{
	if (!World) return false;
	for (TActorIterator<ALxLevelSettings> It(World); It; ++It) return It->bSceneTest;
	return false;
}

bool LxSceneTest::PrepareCharacter(ALxPlayerController* Controller, ULxMainMenuSubsystem* Menu,
	UClass* SpawnClass, FLxCharacterSaveRecord& Record)
{
	if (!Controller || !Menu || Controller->GetPawn()) return false;
	// 首次请求先登记流送源，下一帧再判断出生区域是否就绪。
	const bool bWaiting = Controller->IsWaitingForMapSpawn();
	if (!Controller->PrepareMapSpawnRegion(Menu->GetPlayerMapTransform(Controller->GetWorld(), Controller)) || !bWaiting)
		return false;

	FString Error;
	if (!LxCharacterRace::CreateCharacterRecord(GetDefault<ULxMainMenuSettings>()->DefaultCharacterConfigID, Record, Error))
	{
		Controller->FinishMapSpawnRegion();
		UE_LOG(LogTemp, Error, TEXT("场景测试角色创建失败：%s"), *Error);
		return false;
	}
	UClass* BaseClass = Record.CharacterClass.LoadSynchronous();
	if (BaseClass && SpawnClass && SpawnClass->IsChildOf(BaseClass)) Record.CharacterClass = SpawnClass;
	return true;
}

void LxSceneTest::StartControl(ALxPlayerController* Controller, APawn* Pawn)
{
	Controller->SetViewTarget(Pawn);
	Controller->SetInputMode(FInputModeGameOnly());
	Controller->bShowMouseCursor = false;
	if (auto* Local = ULocalPlayer::GetSubsystem<ULxLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
		Local->SetGameState(ELxGameState::InGame);
}
#endif
