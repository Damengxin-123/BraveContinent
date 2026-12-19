// Fill out your copyright notice in the Description page of Project Settings.


#include "LxARPGGameMode.h"
#if !UE_BUILD_SHIPPING
#include "LxARPG/Development/LxSceneTest.h"
#endif
#include "LxARPG/LxSource/Systems/DedicatedAccounts/LxDedicatedAccounts.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSettings.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANPlayerComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "UObject/StrongObjectPtr.h"

#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/GameSession.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxWorldSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterPresentation.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"

ALxARPGGameMode::ALxARPGGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	bAllowTickBeforeBeginPlay = true;
}

void ALxARPGGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (GetNetMode() == NM_DedicatedServer && ErrorMessage.IsEmpty())
	{
		const auto* Settings = GetDefault<ULxMainMenuSettings>();
		FString Database = Settings->DedicatedAccountDatabase;
		FParse::Value(FCommandLine::Get(), TEXT("LxAccountDatabase="), Database);
		if (Database.IsEmpty()) Database = FPaths::ProjectSavedDir() / TEXT("LoginServer/accounts.db");
		if (!LxDedicatedAccounts::Start(Settings->DedicatedAccountHttpPort, FPaths::ConvertRelativePathToFull(Database)))
		{
			ErrorMessage = TEXT("专用服账号服务启动失败，请检查数据库和 HTTP 端口。");
			UE_LOG(LogTemp, Error, TEXT("%s"), *ErrorMessage);
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return;
		}
	}
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	const bool bFreshStart = Menu && !Menu->HasSession();
#if !UE_BUILD_SHIPPING
	bSceneTest = bFreshStart && GetNetMode() == NM_Standalone && LxSceneTest::IsEnabled(GetWorld());
#endif
	bShowingMainMenu = GetNetMode() != NM_DedicatedServer && bFreshStart && !bSceneTest;
	if (bShowingMainMenu || bSceneTest)
	{
		if (ULxGameInstanceSubsystem* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
		{
			if (ULxSaveManager* Saves = Global->GetSaveManager()) Saves->SetReadOnly(true);
		}
	}
}

bool ALxARPGGameMode::BeginMenuSession()
{
	UWorld* World = GetWorld();
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (!bShowingMainMenu || !World || !Menu || !Menu->IsEnteringGame()) return false;
	bShowingMainMenu = false;
	bWaitingForMenuSession = true;
	bSessionSpawnAllowed = false;
	Menu->PrepareGameplayWorld(World);
	return true;
}

void ALxARPGGameMode::ReturnToMainMenu()
{
	bShowingMainMenu = true;
	bWaitingForMenuSession = false;
	bSessionSpawnAllowed = false;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (auto* Player = Cast<ALxPlayerController>(It->Get())) Player->FinishMapSpawnRegion();
	APlayerController* Controller = LxWorldSave::GetHostController(GetWorld());
	if (ALxPlayerController* Player = Cast<ALxPlayerController>(Controller)) Player->ResumeFromPauseMenu();
	if (Controller)
	{
		Controller->SetPause(false);
		APawn* Pawn = Controller->GetPawn();
		Controller->UnPossess();
		if (Pawn) Pawn->Destroy();
	}
	for (TActorIterator<ALxAIController> It(GetWorld()); It; ++It) It->SuspendForMainMenu();
	if (ULxMainMenuSubsystem* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>()) Menu->ShowMenu(GetWorld());
}

void ALxARPGGameMode::StartPlay()
{
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (bShowingMainMenu)
	{
		if (Menu) Menu->ShowMenu(GetWorld());
		// 水体、地形和动态材质需要正常初始化，菜单只隔离玩家和玩法决策。
		Super::StartPlay();
		return;
	}
	if (Menu && Menu->IsEnteringGame())
	{
		bWaitingForMenuSession = true;
		Menu->PrepareGameplayWorld(GetWorld());
		return;
	}
	Super::StartPlay();
#if !UE_BUILD_SHIPPING
	if (bSceneTest)
	{
		// 等控制器完成输入初始化后，统一从重生入口启动离线角色。
		bSessionSpawnAllowed = true;
		if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
			RestartPlayer(Controller);
	}
#endif
}

void ALxARPGGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() == NM_DedicatedServer && GetWorld()->HasBegunPlay())
	{
		DedicatedWorldSaveElapsed += DeltaSeconds;
		if (DedicatedWorldSaveElapsed >= 30.00f)
		{
			DedicatedWorldSaveElapsed = 0.00f;
			if (auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
				if (!Global->RequestSaveGame()) UE_LOG(LogTemp, Warning, TEXT("专用服世界存档未能提交。"));
		}
	}
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (bShowingMainMenu)
	{
		if (Menu) Menu->TickPreview(DeltaSeconds);
		return;
	}
	LandCheckElapsed += DeltaSeconds;
	if (LandCheckElapsed >= 0.50f)
	{
		LandCheckElapsed = 0.00f;
		if (GetDefaultRespawnPoint())
			for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
				if (auto* Player = Cast<ALxPlayerCharacter>(It->Get()->GetPawn()); Player
					&& Player->GetCurrentState() != ELxCharacterState::Dead && IsOutsidePlayableLand(Player->GetActorLocation()))
					RecoverPlayer(Player);
	}
	// 客户端的旧位置可能远离主机，必须等待该区域加载，不能直接回退到出生点。
	if (!bWaitingForMenuSession)
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* Player = Cast<ALxPlayerController>(It->Get()); Player && Player->IsWaitingForMapSpawn() && !Player->GetPawn()) RestartPlayer(Player);
	}
	if (!bWaitingForMenuSession || !Menu || !Menu->IsGameplayWorldReady()) return;
	bWaitingForMenuSession = false;
	bSessionSpawnAllowed = true;
	if (!GetWorld()->HasBegunPlay()) Super::StartPlay();
	APlayerController* Controller = LxWorldSave::GetHostController(GetWorld());
	if (Controller && !Controller->GetPawn()) RestartPlayer(Controller);
	Menu->CompleteGameplayStart(Controller);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (APlayerController* Guest = It->Get(); Guest && Guest != Controller && !Guest->GetPawn()) RestartPlayer(Guest);
}

void ALxARPGGameMode::BeginPlay()
{
	Super::BeginPlay();
}

void ALxARPGGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
    Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
    if (!ErrorMessage.IsEmpty()) return;
    auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>();
    const bool bDedicated = ULxLANSubsystem::AllowsDedicatedClient(GetNetMode(), Address);
    if ((!bDedicated && (!LAN || !LAN->IsAcceptingPlayers())) || bShowingMainMenu)
    { ErrorMessage = TEXT("主机尚未开放或正在关闭房间。"); return; }
    int32 Count = 0;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (IsValid(It->Get())) ++Count;
    if (Count >= 4) ErrorMessage = TEXT("房间人数已满。");
}

void ALxARPGGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    // 多个连接可能同时通过预登录，角色上传之前再次检查最终人数。
    if (!NewPlayer || NewPlayer->IsLocalController()) return;
    int32 Count = 0;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (IsValid(It->Get())) ++Count;
    if (Count > 4 && GameSession) GameSession->KickPlayer(NewPlayer, FText::FromString(TEXT("房间人数已满，角色存档未被修改。")));
}

void ALxARPGGameMode::Logout(AController* Exiting)
{
	if (auto* Player = Cast<ALxPlayerController>(Exiting))
	{
		Player->FinishMapSpawnRegion();
	}
	if (auto* Controller = Cast<APlayerController>(Exiting); Controller && Controller->GetPawn())
		if (auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()); Global && Global->GetSaveManager() && !Global->GetSaveManager()->IsReadOnly())
			if (Global->GetSaveManager()->CachePlayerLocation(Controller) && !Global->RequestSaveGame())
				UE_LOG(LogTemp, Warning, TEXT("玩家下线位置已缓存，地图保存暂未成功，将在下一次保存时重试。"));
	Super::Logout(Exiting);
}

void ALxARPGGameMode::RestartPlayer(AController* NewPlayer)
{
	if (bShowingMainMenu) return;
	const auto* Player = Cast<ALxPlayerController>(NewPlayer);
    if (const auto* Connection = Player ? Player->FindComponentByClass<ULxLANPlayerComponent>() : nullptr; Connection && Connection->IsDeparting()) return;
	if (Player && !LxWorldSave::IsHostController(NewPlayer) && !Player->GetSessionCharacterIndex().IsValid()) return;
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (bSceneTest || (Menu && Menu->HasSession()) || (Player && Player->GetSessionCharacterIndex().IsValid()))
	{
		if (!NewPlayer || (Menu && Menu->IsEnteringGame() && !bSessionSpawnAllowed) || NewPlayer->GetPawn()) return;
		if (APawn* Pawn = SpawnPlayerCharacter(NewPlayer))
		{
			NewPlayer->Possess(Pawn);
#if !UE_BUILD_SHIPPING
			if (bSceneTest) LxSceneTest::StartControl(CastChecked<ALxPlayerController>(NewPlayer), Pawn);
#endif
		}
		return;
	}
	Super::RestartPlayer(NewPlayer);
}


APawn* ALxARPGGameMode::SpawnPlayerCharacter(AController* NewPlayer)
{
	if (bShowingMainMenu || !NewPlayer)
	{
		return nullptr;
	}

	UClass* SpawnClass = DefaultPlayerPawnClass ? *DefaultPlayerPawnClass : GetDefaultPawnClassForController(NewPlayer);
	ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	const bool bHost = LxWorldSave::IsHostController(NewPlayer); auto* PlayerController = Cast<ALxPlayerController>(NewPlayer);
    auto* Connection = PlayerController ? PlayerController->FindComponentByClass<ULxLANPlayerComponent>() : nullptr;
    if (Connection && Connection->IsDeparting()) return nullptr;
    if (GetNetMode() == NM_DedicatedServer && (!Connection || !Connection->GetUploadedRecord())) return nullptr;
	FLxCharacterSaveRecord TemporaryRecord; FString Error;
	const FLxCharacterSaveRecord* Session = bHost && Menu ? Menu->GetSessionRecord() : nullptr;
#if !UE_BUILD_SHIPPING
	if (bSceneTest)
	{
		if (!bSessionSpawnAllowed || !LxSceneTest::PrepareCharacter(PlayerController, Menu, SpawnClass, TemporaryRecord))
			return nullptr;
		Session = &TemporaryRecord;
	}
	else
#endif
	if (!bHost && PlayerController)
	{
        const auto* Uploaded = Connection ? Connection->GetUploadedRecord() : nullptr;
        if (const auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); LAN && LAN->IsHosting() && !Uploaded) return nullptr;
        if (Uploaded) TemporaryRecord = *Uploaded;
        else
        {
            if (!PlayerController->GetSessionCharacterIndex().IsValid()
                || !LxCharacterRace::CreateCharacterRecord(PlayerController->GetSessionCharacterConfigID(), TemporaryRecord, Error)) return nullptr;
            TemporaryRecord.CharacterIndex = PlayerController->GetSessionCharacterIndex();
        }
        Session = &TemporaryRecord;
	}
	if (Session)
	{
		if (Menu && Menu->IsEnteringGame() && !bSessionSpawnAllowed) return nullptr;
		if (NewPlayer->GetPawn()) return NewPlayer->GetPawn();
		SpawnClass = Session->CharacterClass.LoadSynchronous();
	}
	if (!SpawnClass)
	{
		return nullptr;
	}
	if (GetNetMode() != NM_DedicatedServer && !bHost && Session && Menu && PlayerController
		&& !PlayerController->PrepareMapSpawnRegion(Menu->GetPlayerMapTransform(GetWorld(), NewPlayer))) return nullptr;

	APlayerStart* FirstPlayerStart = nullptr;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		FirstPlayerStart = *It;
		break;
	}

	FTransform SpawnTransform = FirstPlayerStart
		? FirstPlayerStart->GetActorTransform()
		: FTransform::Identity;
	if (GetNetMode() == NM_DedicatedServer)
	{
		if (const AActor* Start = FindPlayerStart(NewPlayer)) SpawnTransform = Start->GetActorTransform();
		if (Connection && Menu && Connection->GetDedicatedLogoutLocation().IsValid()
			&& LxCharacterPresentation::IsInLevel(Connection->GetDedicatedLogoutLocation().LevelPath, GetWorld()))
		{
			const FTransform Saved = Connection->GetDedicatedLogoutLocation().ToEngineTransform();
			SpawnTransform = Menu->GetSafeSpawnTransform(GetWorld(), SpawnClass, NewPlayer, &Saved);
		}
	}
	else if (Session && Menu) SpawnTransform = Menu->GetSafeSpawnTransform(GetWorld(), SpawnClass, NewPlayer);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = NewPlayer;
	SpawnParams.Instigator = NewPlayer->GetPawn();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	SpawnParams.bDeferConstruction = Session != nullptr;

	APawn* NewPawn = GetWorld()->SpawnActor<APawn>(SpawnClass, SpawnTransform, SpawnParams);
	if (!NewPawn)
	{
		return nullptr;
	}
	if (Session)
	{
		NewPawn->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		if (ALxPlayerCharacter* Player = Cast<ALxPlayerCharacter>(NewPawn))
		{
			Player->SetCharacterRaceForSession(Session->CharacterRace);
			Player->SetCharacterConfigIDForSession(Session->CharacterConfigID);
		}
		if (ULxCharacterSaveComponent* Save = NewPawn->FindComponentByClass<ULxCharacterSaveComponent>())
			Save->SetSessionIdentity(Session->SaveID, Session->CharacterIndex, bHost);
		UGameplayStatics::FinishSpawningActor(NewPawn, SpawnTransform);
        if (!bHost && Connection && Connection->GetUploadedRecord())
        {
            if (auto* Player = Cast<ALxPlayerCharacter>(NewPawn)) Player->InitialCharacterInformation();
            TStrongObjectPtr<ULxGameSaveData> Personal(NewObject<ULxGameSaveData>());
            Personal->Players.Add(Session->SaveID, *Session);
            auto* Save = NewPawn->FindComponentByClass<ULxCharacterSaveComponent>();
            if (!Save || !Save->RestoreSaveData(Personal.Get()))
            {
                NewPawn->Destroy(); PlayerController->FinishMapSpawnRegion();
                Connection->RejectJoin(TEXT("角色背包、装备或进度无法完整恢复，原存档已保留。")); return nullptr;
            }
        }
	}
	if (PlayerController) PlayerController->FinishMapSpawnRegion();

	return NewPawn;
}
