#include "LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "LxMainMenuSettings.h"
#include "LxAccountSyncSubsystem.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxMenuPreviewActor.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterPresentation.h"
#include "LxMenuPreferences.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxAttributeEnumType.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfileStore.h"
#include "LxARPG/LxSource/UI/MainMenu/LxMainMenuWidget.h"
#include "LxARPG/LxSource/UI/MainMenu/LxAccountLoginWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"

void ULxMainMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (ULxAccountSyncSubsystem* Account = Collection.InitializeDependency<ULxAccountSyncSubsystem>())
		Account->OnLoginChanged.AddUObject(this, &ThisClass::HandleAccountLoginChanged);
	if (GEngine) GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);
}

void ULxMainMenuSubsystem::Deinitialize()
{
	if (GEngine) GEngine->OnTravelFailure().RemoveAll(this);
	if (ULxAccountSyncSubsystem* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>())
		Account->OnLoginChanged.RemoveAll(this);
	ClearPresentation(); Character = nullptr; PreviewWorldData = nullptr; Store = nullptr;
	OnMenuStateChanged.Clear();
	Super::Deinitialize();
}

void ULxMainMenuSubsystem::NotifyMenuStateChanged()
{
	OnMenuStateChanged.Broadcast();
}

void ULxMainMenuSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); LAN && LAN->IsRemoteSession()) return;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	bBusy = false; bEnteringGame = false; bPlaying = false;
	PendingError = TEXT("场景加载失败：") + Error;
	Status = PendingError;
	if (ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>())
		if (Global->GetSaveManager()) Global->GetSaveManager()->SetReadOnly(true);
	MenuWorld = World;
	CreateMenuWidget(World);
}

const TArray<FLxSaveProfile>& ULxMainMenuSubsystem::GetCharacters() const
{
	static const TArray<FLxSaveProfile> Empty;
	return Store && Store->GetCatalog() ? Store->GetCatalog()->Characters : Empty;
}

const TArray<FLxSaveProfile>& ULxMainMenuSubsystem::GetWorlds() const
{
	static const TArray<FLxSaveProfile> Empty;
	return Store && Store->GetCatalog() ? Store->GetCatalog()->Worlds : Empty;
}

const FLxSaveProfile* ULxMainMenuSubsystem::GetSelectedCharacter() const
{
	return GetCharacters().FindByPredicate([this](const FLxSaveProfile& Entry) { return Entry.ID == SelectedCharacterID; });
}

bool ULxMainMenuSubsystem::EnsureStore()
{
	const bool bRequireLogin = ULxAccountSyncSubsystem::IsLoginRequired();
	ULxAccountSyncSubsystem* Account = bRequireLogin ? GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>() : nullptr;
	if (bRequireLogin && (!Account || !Account->IsLoggedIn())) return false;
	if (Store && Store->GetCatalog()) return true;
	if (!Store) Store = NewObject<ULxSaveProfileStore>(this);
	const ULxGameSettings* Game = GetDefault<ULxGameSettings>();
	FString Prefix = GetDefault<ULxMainMenuSettings>()->SavePrefix;
	FParse::Value(FCommandLine::Get(), TEXT("LxMenuSavePrefix="), Prefix);
	if (Account) Prefix += TEXT("_Account_") + Account->GetAccountID();
	const FString Legacy = Account || FParse::Param(FCommandLine::Get(), TEXT("LxMenuIgnoreLegacy")) ? FString() : Game->SaveSlotName;
	if (!Store->Initialize(Prefix, Game->SaveUserIndex, Legacy)) { Status = Store->GetLastError(); Store = nullptr; return false; }
	if (GetWorlds().IsEmpty() && Store->GetCatalog()->Revision == 1) Store->CreateWorld(TEXT("新的旅程"));
	if (Account)
	{
		if (!Store->ImportCharacterArchive(Account->GetDownloadedArchive()))
		{
			Status = Store->GetLastError();
			Store = nullptr;
			return false;
		}
		Store->SetCharacterArchiveWriter(FLxWriteAccountCharacterArchive::CreateUObject(Account, &ULxAccountSyncSubsystem::UploadCharacterArchive));
	}
	if (GetCharacters().IsEmpty() && (Account ? Account->IsNewAccount() : Store->GetCatalog()->Revision <= 2))
	{
		FLxCharacterSaveRecord Record;
		Record.CharacterConfigID = GetDefault<ULxMainMenuSettings>()->DefaultCharacterConfigID;
		if (!LxCharacterRace::ResolveCharacterRecord(Record, Status)
			|| !LxCharacterRace::CreateCharacterRecord(Record.CharacterConfigID, Record, Status)) { Store = nullptr; return false; }
		if (!Store->CreateCharacter(TEXT("旅人"), Record).IsValid())
		{ Status = Store->GetLastError(); Store = nullptr; return false; }
	}
	SelectedCharacterID = Store->GetCatalog()->LastCharacterID;
	if (!GetSelectedCharacter() && !GetCharacters().IsEmpty()) SelectedCharacterID = GetCharacters()[0].ID;
	SelectedWorldID = Store->GetCatalog()->LastWorldID;
	if (!GetWorlds().ContainsByPredicate([this](const FLxSaveProfile& E) { return E.ID == SelectedWorldID; }) && !GetWorlds().IsEmpty())
		SelectedWorldID = GetWorlds()[0].ID;
	return true;
}

bool ULxMainMenuSubsystem::ResolvePresentation(FLxCharacterSaveRecord& Record)
{
	Record.ClearLegacyLocation();
	return LxCharacterRace::ResolveCharacterRecord(Record, Status);
}

bool ULxMainMenuSubsystem::GetLocalCharacterIdentity(FGuid& CharacterIndex, FGameplayTag& ConfigID)
{
	CharacterIndex.Invalidate(); ConfigID = FGameplayTag();
	if (!EnsureStore()) return false;
	TStrongObjectPtr<ULxCharacterProfileSave> Selected(Store->ReadCharacter(SelectedCharacterID));
	if (!Selected || !LxCharacterRace::ResolveCharacterRecord(Selected->Record, Status)) return false;
	CharacterIndex = SelectedCharacterID; ConfigID = Selected->Record.CharacterConfigID; return true;
}

bool ULxMainMenuSubsystem::BeginRemoteSession()
{
    if (bBusy || HasSession() || !EnsureStore()) return false;
    auto* Selected = Store->ReadCharacter(SelectedCharacterID);
    if (!Selected || !ResolvePresentation(Selected->Record)) return false;
    Character = Selected; ActiveCharacterID = SelectedCharacterID; ActiveWorldID.Invalidate();
    if (auto* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>())
        if (Global->GetSaveManager()) Global->GetSaveManager()->SetReadOnly(true);
    bBusy = true; bEnteringGame = true; bPlaying = false; PendingError.Reset();
    Status = TEXT("正在连接局域网主机…");
    // 旅行前解除预览对象与菜单对旧世界的强引用。
    ClearPresentation(); PreviewWorldData = nullptr; LoadedWorldID.Invalidate();
    NotifyMenuStateChanged(); return true;
}

bool ULxMainMenuSubsystem::SaveRemoteCharacter(const FLxCharacterSaveRecord& Record)
{
    if (!Store || !Character || !HasSession() || ActiveCharacterID != Record.CharacterIndex
        || !Store->SaveCharacterOnly(ActiveCharacterID, Record)) return false;
    Character->Record = Record; return true;
}

void ULxMainMenuSubsystem::CompleteRemoteGameplayStart(APlayerController* Controller)
{
    if (!Controller || !Controller->GetPawn()) return;
    bBusy = false; bEnteringGame = false; bPlaying = true;
    if (Widget) Widget->RemoveFromParent(); Widget = nullptr;
    Controller->bAutoManageActiveCameraTarget = true;
    Controller->SetViewTarget(Controller->GetPawn()); Controller->SetInputMode(FInputModeGameOnly());
    Controller->bShowMouseCursor = false; Controller->ResetIgnoreMoveInput(); Controller->ResetIgnoreLookInput();
    if (auto* Local = ULocalPlayer::GetSubsystem<ULxLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
    {
        Local->SetGameState(ELxGameState::InGame);
        if (Local->GetUIManager()) Local->GetUIManager()->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    NotifyMenuStateChanged();
}

void ULxMainMenuSubsystem::ResetAfterRemoteSession(const FString& Message)
{
    ClearPresentation(); PreviewWorldData = nullptr; LoadedWorldID.Invalidate();
    bBusy = false; bEnteringGame = false; bPlaying = false;
    SelectedCharacterID = ActiveCharacterID; ActiveCharacterID.Invalidate(); ActiveWorldID.Invalidate();
    PendingError = Message; Status = Message;
    if (auto* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>())
        if (Global->GetSaveManager()) Global->GetSaveManager()->SetReadOnly(true);
    NotifyMenuStateChanged();
}

void ULxMainMenuSubsystem::RequireAccountReloadAfterDedicated()
{
    Store = nullptr;
    Character = nullptr;
    if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>())
        Account->RejectArchive(TEXT("已离开专用服务器，请重新登录以刷新角色档。"));
}

FTransform ULxMainMenuSubsystem::FindFallbackTransform(UWorld* World) const
{
	for (TActorIterator<APlayerStart> It(World); It; ++It) return It->GetActorTransform();
	return FTransform(FVector(0, 0, 200));
}

void ULxMainMenuSubsystem::CreateMenuWidget(UWorld* World)
{
	if (!World) return;
	APlayerController* Controller = World->GetFirstPlayerController();
	if (!Controller || !Controller->IsLocalController()) return;
	if (ULxAccountSyncSubsystem::IsLoginRequired() && !Store)
	{
		CreateLoginWidget(Controller);
		return;
	}
	if (LoginWidget) LoginWidget->RemoveFromParent();
	LoginWidget = nullptr;
	if (!Widget)
	{
		UClass* WidgetClass = GetDefault<ULxMainMenuSettings>()->MenuWidgetClass.LoadSynchronous();
		if (!WidgetClass || !WidgetClass->IsChildOf(ULxMainMenuWidget::StaticClass()) || !Cast<UWidgetBlueprintGeneratedClass>(WidgetClass))
		{
			UE_LOG(LogTemp, Error, TEXT("主菜单界面类型必须配置为主菜单界面的控件蓝图子类，请运行主菜单布局迁移或检查项目设置。"));
			return;
		}
		Widget = CreateWidget<ULxMainMenuWidget>(Controller, WidgetClass);
		if (!Widget) return;
		bAutomaticCameraBeforeMenu = Controller->bAutoManageActiveCameraTarget;
		Widget->AddToViewport(1000);
	}
	// 读档失败时控件仍在视口，但角色接管可能已经改变了焦点、鼠标捕获和相机。
	Controller->bAutoManageActiveCameraTarget = false;
	Controller->bShowMouseCursor = true;
	FInputModeUIOnly Input;
	Widget->SetIsFocusable(true);
	Input.SetWidgetToFocus(Widget->TakeWidget());
	Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Controller->SetInputMode(Input);
	if (!Controller->IsMoveInputIgnored()) Controller->SetIgnoreMoveInput(true);
	if (!Controller->IsLookInputIgnored()) Controller->SetIgnoreLookInput(true);
	if (Preview.IsValid()) Controller->SetViewTarget(Preview.Get());
	if (ULocalPlayer* Player = Controller->GetLocalPlayer())
	{
		if (ULxLocalPlayerSubsystem* Local = Player->GetSubsystem<ULxLocalPlayerSubsystem>())
		{
			Local->SetGameState(ELxGameState::MainMenu);
			if (Local->GetUIManager()) Local->GetUIManager()->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

void ULxMainMenuSubsystem::CreateLoginWidget(APlayerController* Controller)
{
	if (LoginWidget || !Controller) return;
	const TSubclassOf<ULxAccountLoginWidget> Class = GetDefault<ULxMainMenuSettings>()->LoginWidgetClass.LoadSynchronous();
	if (!Class) return;
	LoginWidget = CreateWidget<ULxAccountLoginWidget>(Controller, Class);
	if (!LoginWidget) return;
	LoginWidget->AddToViewport(1000);
	Controller->bShowMouseCursor = true;
	FInputModeUIOnly Input;
	LoginWidget->SetIsFocusable(true);
	Input.SetWidgetToFocus(LoginWidget->TakeWidget());
	Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Controller->SetInputMode(Input);
	if (ULxLocalPlayerSubsystem* Local = ULocalPlayer::GetSubsystem<ULxLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
	{
		Local->SetGameState(ELxGameState::MainMenu);
		if (Local->GetUIManager()) Local->GetUIManager()->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ULxMainMenuSubsystem::HandleAccountLoginChanged()
{
	const ULxAccountSyncSubsystem* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>();
	if (Account && Account->IsLoggedIn() && !Store && MenuWorld.IsValid())
		ShowMenu(MenuWorld.Get());
}

void ULxMainMenuSubsystem::ClearPresentation()
{
	if (LoginWidget) LoginWidget->RemoveFromParent();
	LoginWidget = nullptr;
	if (Widget) Widget->RemoveFromParent();
	Widget = nullptr;
	if (Preview.IsValid()) Preview->Destroy();
	Preview.Reset(); MenuWorld.Reset();
}

void ULxMainMenuSubsystem::ShowMenu(UWorld* World)
{
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	PreviewWorldData = nullptr;
	if (ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>())
		if (Global->GetSaveManager()) Global->GetSaveManager()->SetReadOnly(true);
	if (!LoadedWorldID.IsValid())
	{
		ActivatePreviewEnvironment(World);
		GetMutableDefault<ULxMenuPreferences>()->Apply(World);
	}
	MenuWorld = World;
	bEnteringGame = false; bPlaying = false; bBusy = false;
	if (ULxAccountSyncSubsystem::IsLoginRequired() && !EnsureStore())
	{
		if (ULxAccountSyncSubsystem* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>(); Account && Account->IsLoggedIn())
			Account->RejectArchive(Status.IsEmpty() ? TEXT("角色存档导入失败。") : Status);
		if (World && World->HasBegunPlay()) CreateMenuWidget(World);
		return;
	}
	// 等待控制器的开始运行事件完成，避免其默认输入初始化覆盖菜单焦点和鼠标。
	if (World && World->HasBegunPlay()) CreateMenuWidget(World);
	if (!EnsureStore() || !InitializeBackgroundSession()) return;
	RefreshPreview();
}

bool ULxMainMenuSubsystem::InitializeBackgroundSession()
{
	if (LoadedWorldID.IsValid()) return true;
	// 玩家可以删除全部地图档；此时用空地图状态展示菜单，仍允许随后新建存档。
	TStrongObjectPtr<ULxGameSaveData> Data(GetWorlds().IsEmpty() ? NewObject<ULxGameSaveData>(this)
		: SelectedCharacterID.IsValid() ? Store->ReadSession(SelectedCharacterID, SelectedWorldID) : Store->ReadWorld(SelectedWorldID));
	ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	if (!Data || !Global) { Status = Store->GetLastError(); return false; }
	ULxSaveManager* Manager = NewObject<ULxSaveManager>(Global);
	if (!Manager->InitializeSession(Data.Get(), FLxPersistSaveSession::CreateUObject(this, &ThisClass::PersistSession))) return false;
	Manager->SetReadOnly(true);
	Global->SetSessionSaveManager(Manager);
	LoadedWorldID = SelectedWorldID;
	return true;
}

void ULxMainMenuSubsystem::ActivatePreviewEnvironment(UWorld* World) const
{
	if (UDataLayerManager* Layers = UDataLayerManager::GetDataLayerManager(World))
	{
		for (const TSoftObjectPtr<UDataLayerAsset>& Reference : GetDefault<ULxMainMenuSettings>()->PreviewDataLayers)
		{
			if (UDataLayerAsset* Asset = Reference.LoadSynchronous()) Layers->SetDataLayerRuntimeState(Asset, EDataLayerRuntimeState::Activated, true);
		}
	}
}

FString ULxMainMenuSubsystem::GetCharacterDescription() const
{
	if (!Character) return TEXT("");
	int32 Level = 1;
	for (const FLxProfessionSaveRecord& Profession : Character->Record.Professions) Level = FMath::Max(Level, Profession.Level);
	const FString MapName = MenuWorld.IsValid() ? LxCharacterPresentation::GetLevelPath(MenuWorld.Get()).GetAssetName()
		: GetDefault<ULxMainMenuSettings>()->DefaultLevel.ToSoftObjectPath().GetAssetName();
	return FString::Printf(TEXT("职业等级 %d  ·  %s"), Level, *MapName);
}

TArray<FLxCharacterRaceConfig> ULxMainMenuSubsystem::GetAvailableCharacterRaces() const
{
	TArray<FLxCharacterRaceConfig> Configs;
	FString Error;
	if (const ULxGameDataTablesManager* Manager = LxCharacterRace::GetConfiguredManager()) Manager->GetCharacterRaceConfigs(Configs, Error);
	// 只向创建界面公开正式男女配置，避免测试行误入创建列表。
	Configs.RemoveAll([](const FLxCharacterRaceConfig& Row)
	{
		const FName ID = Row.CharacterConfigID.GetTagName();
		return ID != TEXT("角色配置.人类.男性.冒险者") && ID != TEXT("角色配置.人类.女性.冒险者");
	});
	return Configs;
}

FString ULxMainMenuSubsystem::GetCharacterRaceName() const
{
	if (!Character) return TEXT("未知");
	const ULxGameDataTablesManager* Manager = LxCharacterRace::GetConfiguredManager();
	FLxCharacterRaceConfig Config;
	FString Error;
	return Manager && Manager->GetCharacterRaceConfig(Character->Record.CharacterConfigID, Config, Error) ? Config.RaceName.ToString() : TEXT("未知");
}

void ULxMainMenuSubsystem::RefreshPreview()
{
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	if (!PreviewWorldData || PreviewWorldData->WorldState.WorldID != SelectedWorldID)
		PreviewWorldData = Store && SelectedWorldID.IsValid() ? Store->ReadWorld(SelectedWorldID) : nullptr;
	Character = Store ? Store->ReadCharacter(SelectedCharacterID) : nullptr;
	if (!Character) { Status = Store ? Store->GetLastError() : TEXT("尚无角色存档，请新建角色。"); bBusy = false; return; }
	if (!ResolvePresentation(Character->Record)) { Character = nullptr; bBusy = false; return; }
	UWorld* World = MenuWorld.Get();
	if (!World) return;
	bBusy = true; Status = TEXT("正在前往角色所在位置…"); LoadStartedAt = FPlatformTime::Seconds();
	if (!Preview.IsValid()) Preview = World->SpawnActor<ALxMenuPreviewActor>();
	if (!Preview.IsValid() || !Preview->Configure(Character->Record, GetMapPreviewTransform(World)))
	{
		Status = TEXT("角色外观资源无法加载，请检查角色类型或存档资源。"); bBusy = false; return;
	}
	Preview->SetActorHiddenInGame(false);
	if (APlayerController* Controller = World->GetFirstPlayerController()) Controller->SetViewTarget(Preview.Get());
	TickPreview(0.f);
}

void ULxMainMenuSubsystem::TickPreview(float DeltaSeconds)
{
	if (!bEnteringGame && !Widget && !LoginWidget && MenuWorld.IsValid() && MenuWorld->HasBegunPlay()) CreateMenuWidget(MenuWorld.Get());
	if (!bBusy || bEnteringGame || !Preview.IsValid()) return;
	if (Preview->IsPresentationReady())
	{
		bBusy = false; Status = PendingError;
		NotifyMenuStateChanged();
	}
	else if (FPlatformTime::Seconds() - LoadStartedAt > GetDefault<ULxMainMenuSettings>()->StreamingTimeout)
	{
		bBusy = false; Status = TEXT("场景加载超时，可以切换角色后重试。");
		NotifyMenuStateChanged();
	}
}

void ULxMainMenuSubsystem::SwitchCharacter(int32 Direction)
{
	if (bBusy || HasSession() || GetCharacters().Num() < 2) return;
	PendingError.Reset();
	const int32 Current = GetCharacters().IndexOfByPredicate([this](const FLxSaveProfile& E) { return E.ID == SelectedCharacterID; });
	const int32 Index = (FMath::Max(0, Current) + (Direction < 0 ? -1 : 1) + GetCharacters().Num()) % GetCharacters().Num();
	SelectedCharacterID = GetCharacters()[Index].ID;
	RefreshPreview();
}

bool ULxMainMenuSubsystem::SelectCharacter(const FGuid& CharacterID)
{
	if (bBusy || HasSession() || !GetCharacters().ContainsByPredicate([&CharacterID](const FLxSaveProfile& E) { return E.ID == CharacterID; })) return false;
	if (SelectedCharacterID != CharacterID) { SelectedCharacterID = CharacterID; PendingError.Reset(); RefreshPreview(); }
	return true;
}

bool ULxMainMenuSubsystem::DeleteCharacter(const FGuid& CharacterID)
{
	if (bBusy || HasSession() || !Store) return false;
	if (!Store->DeleteCharacter(CharacterID)) { Status = Store->GetLastError(); NotifyMenuStateChanged(); return false; }
	if (SelectedCharacterID == CharacterID)
	{
		SelectedCharacterID = GetCharacters().IsEmpty() ? FGuid() : GetCharacters()[0].ID;
		if (!SelectedCharacterID.IsValid())
		{
			Character = nullptr; if (Preview.IsValid()) Preview->SetActorHiddenInGame(true);
			Status = TEXT("暂无角色，请新建角色。"); NotifyMenuStateChanged(); return true;
		}
		RefreshPreview();
	}
	else { Status.Reset(); NotifyMenuStateChanged(); }
	return true;
}

FString ULxMainMenuSubsystem::GetCharacterRaceNameByID(const FGuid& CharacterID) const
{
	TStrongObjectPtr<ULxCharacterProfileSave> Saved(Store ? Store->ReadCharacter(CharacterID) : nullptr);
	const auto* Manager = LxCharacterRace::GetConfiguredManager(); FLxCharacterRaceConfig Config; FString Error;
	if (Saved && LxCharacterRace::ResolveCharacterRecord(Saved->Record, Error) && Manager
		&& Manager->GetCharacterRaceConfig(Saved->Record.CharacterConfigID, Config, Error)) return Config.RaceName.ToString();
	return TEXT("未知种族");
}

void ULxMainMenuSubsystem::SelectWorld(const FGuid& WorldID)
{
	if (!bBusy && !HasSession() && SelectedWorldID != WorldID
		&& GetWorlds().ContainsByPredicate([&WorldID](const FLxSaveProfile& E) { return E.ID == WorldID; }))
	{
		SelectedWorldID = WorldID;
		RefreshPreview();
	}
}

void ULxMainMenuSubsystem::CreateCharacter(const FString& Name, FGameplayTag CharacterConfigID)
{
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	if (bBusy || HasSession() || !EnsureStore()) return;
	FLxCharacterSaveRecord Record;
	if (!GetAvailableCharacterRaces().ContainsByPredicate([CharacterConfigID](const FLxCharacterRaceConfig& Row)
		{ return Row.CharacterConfigID == CharacterConfigID; }))
	{
		Status = TEXT("请选择人类男性或人类女性。");
		return;
	}
	if (!LxCharacterRace::CreateCharacterRecord(CharacterConfigID, Record, Status)) return;
	const FGuid ID = Store->CreateCharacter(Name, Record);
	if (!ID.IsValid()) { Status = TEXT("新建角色失败，请检查角色名称和存档目录。"); return; }
	SelectedCharacterID = ID;
	RefreshPreview();
}

void ULxMainMenuSubsystem::CreateWorld(const FString& Name)
{
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	if (bBusy || HasSession() || !EnsureStore()) return;
	const FGuid ID = Store->CreateWorld(Name);
	if (ID.IsValid()) { SelectedWorldID = ID; Status.Reset(); RefreshPreview(); }
	else Status = TEXT("新建地图存档失败，请检查名称和磁盘空间。");
}

bool ULxMainMenuSubsystem::CanEnterGame() const
{
	return !bBusy && !HasSession() && Character && GetSelectedCharacter()
		&& (!GetDefault<ULxMainMenuSettings>()->DedicatedServerAddress.IsEmpty()
			|| GetWorlds().ContainsByPredicate([this](const FLxSaveProfile& E) { return E.ID == SelectedWorldID; }));
}

void ULxMainMenuSubsystem::DeleteSelectedWorld()
{
	if (bBusy || HasSession() || !Store || !Store->GetCatalog()) return;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	const int32 PreviousIndex = GetWorlds().IndexOfByPredicate([this](const FLxSaveProfile& Entry) { return Entry.ID == SelectedWorldID; });
	if (!Store->DeleteWorld(SelectedWorldID)) { Status = Store->GetLastError(); return; }
	SelectedWorldID = GetWorlds().IsEmpty() ? FGuid() : GetWorlds()[FMath::Clamp(PreviousIndex, 0, GetWorlds().Num() - 1)].ID;
	Status.Reset();
	RefreshPreview();
}

bool ULxMainMenuSubsystem::CanContinueGame() const
{
	if (!GetDefault<ULxMainMenuSettings>()->DedicatedServerAddress.IsEmpty()) return CanEnterGame();
	const ULxSaveCatalog* Catalog = Store ? Store->GetCatalog() : nullptr;
	return !bBusy && !HasSession() && Catalog && Catalog->LastCharacterID.IsValid() && Catalog->LastWorldID.IsValid()
		&& GetCharacters().ContainsByPredicate([Catalog](const FLxSaveProfile& Entry) { return Entry.ID == Catalog->LastCharacterID; })
		&& GetWorlds().ContainsByPredicate([Catalog](const FLxSaveProfile& Entry) { return Entry.ID == Catalog->LastWorldID; });
}

void ULxMainMenuSubsystem::ContinueGame()
{
	if (bBusy || HasSession()) return;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	if (!EnsureStore()) return;
	if (!CanContinueGame()) { Status = TEXT("暂无可继续的游戏，请先从存档开始新的旅程。"); return; }
	if (!GetDefault<ULxMainMenuSettings>()->DedicatedServerAddress.IsEmpty()) { EnterGame(); return; }
	const ULxSaveCatalog* Catalog = Store->GetCatalog();
	TStrongObjectPtr<ULxCharacterProfileSave> Saved(Store->ReadCharacter(Catalog->LastCharacterID));
	if (!Saved) { Status = Store->GetLastError(); return; }
	if (!ResolvePresentation(Saved->Record)) return;
	SelectedCharacterID = Catalog->LastCharacterID;
	SelectedWorldID = Catalog->LastWorldID;
	Character = Saved.Get();
	EnterGame();
}

const FLxCharacterSaveRecord* ULxMainMenuSubsystem::GetSessionRecord() const
{
	return HasSession() && Character ? &Character->Record : nullptr;
}

void ULxMainMenuSubsystem::EnterGame()
{
	if (!CanEnterGame()) return;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	PendingError.Reset();
	const FString& Server = GetDefault<ULxMainMenuSettings>()->DedicatedServerAddress;
	if (!Server.IsEmpty())
	{
		if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>(); !LAN || !LAN->JoinDedicatedServer(Server))
			Status = TEXT("无法连接专用服务器，请检查登录和服务器地址。");
		return;
	}
	UClass* PawnClass = Character->Record.CharacterClass.LoadSynchronous();
	UWorld* World = GetWorld();
	ALxARPGGameMode* Mode = World ? World->GetAuthGameMode<ALxARPGGameMode>() : nullptr;
	if (!PawnClass || !PawnClass->IsChildOf(ALxPlayerCharacter::StaticClass()) || !Mode || !Mode->IsShowingMainMenu())
	{
		Status = TEXT("角色、关卡或正式游戏模式配置无效，无法进入。"); return;
	}
	TStrongObjectPtr<ULxGameSaveData> Session(Store->ReadSession(SelectedCharacterID, SelectedWorldID));
	ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	if (!Session || !Global) { Status = Store->GetLastError(); return; }
	if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>(); Account && Account->IsLoggedIn())
	{
		if (!Account->OpenWorldEnvironment(SelectedWorldID, *Session))
		{
			Status = TEXT("无法读取服务端世界时间与天气，请检查存档服务并重试。");
			return;
		}
	}
	FLxCharacterSaveRecord* SessionRecord = Session->Players.Find(Character->Record.SaveID);
	if (!SessionRecord || !ResolvePresentation(*SessionRecord)) return;
	Character->Record = *SessionRecord;
	PreviewWorldData = Session.Get();
	if (auto* Host = Cast<ALxPlayerController>(LxWorldSave::GetHostController(World)))
		if (!Host->SetSessionCharacterIdentity(SelectedCharacterID, Character->Record.CharacterConfigID))
		{ Status = TEXT("主机角色身份无法绑定，未进入游戏。"); return; }
	// 继续游戏可以从另一浏览角色直接启动，流送源必须先定位到本次读档的位置。
	if (!Preview.IsValid()) Preview = World->SpawnActor<ALxMenuPreviewActor>();
	if (!Preview.IsValid() || !Preview->Configure(Character->Record, GetMapPreviewTransform(World)))
	{
		Status = TEXT("角色外观资源无法加载，无法继续恢复游戏。"); return;
	}
	Preview->SetActorHiddenInGame(false);
	if (APlayerController* Controller = World->GetFirstPlayerController()) Controller->SetViewTarget(Preview.Get());
	ULxSaveManager* Manager = Global->GetSaveManager();
	bBusy = true;
	if (!Manager || !Manager->ReplaceSession(Session.Get(), LoadedWorldID != SelectedWorldID || Manager->HasRestoreFailures()))
	{
		bBusy = false;
		Status = TEXT("地图单位恢复失败，请重新选择存档后重试。原存档未被修改。");
		return;
	}
	LoadedWorldID = SelectedWorldID;
	ActiveCharacterID = SelectedCharacterID; ActiveWorldID = SelectedWorldID;
	Manager->SetReadOnly(false);
	bBusy = true; bEnteringGame = true; Status = TEXT("正在恢复地图与角色…");
	// 单位和角色数据已经就绪后，只切换当前世界的玩法阶段。
	NotifyMenuStateChanged();
	if (!Mode->BeginMenuSession()) FailGameplayStart(TEXT("无法从主菜单启动当前会话，请重试。"));
}

bool ULxMainMenuSubsystem::PersistSession(const ULxGameSaveData* Data)
{
	const double NowSeconds = FMath::RoundToDouble(FPlatformTime::Seconds() * 100.00) / 100.00;
	const double ElapsedSeconds = bPlaying && PlaytimeCheckpointSeconds > 0.00 ? FMath::Max(0.00, NowSeconds - PlaytimeCheckpointSeconds) : 0.00;
	if (!Store) return false;
	auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>();
	const bool bSyncWorld = Account && Account->IsLoggedIn();
	if (bSyncWorld && !Account->SubmitWorldEnvironment(ActiveWorldID, Data->WorldTime, true)) return false;
	if (bSyncWorld && !Account->PrepareHostWorldSave(ActiveWorldID, ActiveCharacterID, Data)) return false;
	const bool bSaved = Store->SaveSession(ActiveCharacterID, ActiveWorldID, Data, ElapsedSeconds);
	if (bSyncWorld) Account->ClearHostWorldSave();
	if (!bSaved) return false;
	// 同步已提交的元数据，后续采集和界面读取看到同一份累计时间。
	if (ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>())
		if (ULxSaveManager* Manager = Global->GetSaveManager(); Manager && Manager->GetSaveData())
			if (const FLxSaveProfile* Profile = GetWorlds().FindByPredicate([this](const FLxSaveProfile& Entry) { return Entry.ID == ActiveWorldID; }))
			{
				Manager->GetSaveData()->WorldState.CreatedAt = Profile->CreatedAt;
				Manager->GetSaveData()->WorldState.LastOpenedAt = Profile->LastOpenedAt;
				Manager->GetSaveData()->WorldState.TotalPlaySeconds = Profile->TotalPlaySeconds;
			}
	if (bPlaying) PlaytimeCheckpointSeconds = NowSeconds;
	return true;
}

void ULxMainMenuSubsystem::PrepareGameplayWorld(UWorld* World)
{
	MenuWorld = World; LoadStartedAt = FPlatformTime::Seconds();
	CreateMenuWidget(World);
	if (!Preview.IsValid())
	{
		Preview = World->SpawnActor<ALxMenuPreviewActor>();
		if (Preview.IsValid() && Character)
		{
			Preview->Configure(Character->Record, GetMapPreviewTransform(World));
			if (APlayerController* Controller = World->GetFirstPlayerController()) Controller->SetViewTarget(Preview.Get());
		}
	}
}

bool ULxMainMenuSubsystem::IsGameplayWorldReady()
{
	if (!bEnteringGame || !Preview.IsValid()) return false;
	if (Preview->IsSceneReady()) return true;
	if (FPlatformTime::Seconds() - LoadStartedAt > GetDefault<ULxMainMenuSettings>()->StreamingTimeout) FailGameplayStart(TEXT("目标区域加载超时，已返回主菜单。"));
	return false;
}

FTransform ULxMainMenuSubsystem::GetMapPreviewTransform(UWorld* World) const
{
	const FLxPlayerLogoutLocation* Location = PreviewWorldData ? PreviewWorldData->WorldState.FindPlayerLocation(FGuid(), true) : nullptr;
	return Location && LxCharacterPresentation::IsInLevel(Location->LevelPath, World) ? Location->ToEngineTransform() : FindFallbackTransform(World);
}

FTransform ULxMainMenuSubsystem::GetPlayerMapTransform(UWorld* World, AController* ForController) const
{
	const FTransform Fallback = FindFallbackTransform(World);
	const auto* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	const ULxGameSaveData* Data = (HasSession() || ForController) && Global && Global->GetSaveManager() ? Global->GetSaveManager()->GetSaveData() : PreviewWorldData.Get();
	const auto* Player = Cast<ALxPlayerController>(ForController); const bool bHost = !ForController || LxWorldSave::IsHostController(ForController);
	const FGuid Index = Player ? Player->GetSessionCharacterIndex() : FGuid();
	const FLxPlayerLogoutLocation* OwnLocation = !bHost && Data ? Data->WorldState.ClientLocations.Find(Index) : nullptr;
	const bool bHasOwnLocation = OwnLocation && OwnLocation->IsValid() && LxCharacterPresentation::IsInLevel(OwnLocation->LevelPath, World);
	const FLxPlayerLogoutLocation* Location = bHasOwnLocation ? OwnLocation : Data ? Data->WorldState.FindPlayerLocation(FGuid(), true) : nullptr;
	FTransform Desired = Location && LxCharacterPresentation::IsInLevel(Location->LevelPath, World) ? Location->ToEngineTransform() : Fallback;
	if (!bHost && !bHasOwnLocation)
		if (const APlayerController* Host = LxWorldSave::GetHostController(World); Host && Host->GetPawn()) Desired = Host->GetPawn()->GetActorTransform();
	if (const auto* Mode = World->GetAuthGameMode<ALxARPGGameMode>(); Mode && Mode->GetDefaultRespawnPoint() && Mode->IsOutsidePlayableLand(Desired.GetLocation()))
		return Mode->GetRespawnTransform(nullptr);
	return Desired;
}

FTransform ULxMainMenuSubsystem::GetSafeSpawnTransform(UWorld* World, UClass* PawnClass, AController* ForController,
	const FTransform* RequestedTransform) const
{
	const FTransform Fallback = FindFallbackTransform(World);
	FTransform Desired = RequestedTransform ? *RequestedTransform : GetPlayerMapTransform(World, ForController);
	const ACharacter* Default = PawnClass ? Cast<ACharacter>(PawnClass->GetDefaultObject()) : nullptr;
	if (!Default || !Default->GetCapsuleComponent()) return Fallback;
	const auto* Mode = World->GetAuthGameMode<ALxARPGGameMode>();
	const FTransform SafeFallback = Mode && Mode->GetDefaultRespawnPoint() ? Mode->GetRespawnTransform(Default) : Fallback;
	if (Mode && Mode->GetDefaultRespawnPoint() && Mode->IsOutsidePlayableLand(Desired.GetLocation())) return SafeFallback;
	const float HalfHeight = Default->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FHitResult Ground;
	const FVector Position = Desired.GetLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MenuSpawn), false);
	// 只检测场景地面，排除目标位置处的在线玩家胶囊。
	if (World) for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		if (const APlayerController* Controller = It->Get(); Controller && Controller->GetPawn()) Params.AddIgnoredActor(Controller->GetPawn());
	if (!World->LineTraceSingleByChannel(Ground, Position + FVector(0, 0, 50), Position - FVector(0, 0, HalfHeight + 500), ECC_WorldStatic, Params)) return SafeFallback;
	Desired.SetLocation(Ground.ImpactPoint + FVector(0, 0, HalfHeight + 3));
	// 主机位置可能正被主机胶囊占据，最终碰撞调整交给 SpawnActor，避免把新客户端送回远处出生点。
	return Desired;
}

void ULxMainMenuSubsystem::CompleteGameplayStart(APlayerController* Controller)
{
	ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	if (!Controller || !Controller->GetPawn() || !Global || Global->GetSaveManager()->HasRestoreFailures())
	{
		FailGameplayStart(TEXT("角色或地图对象恢复失败，已保留原存档并返回主菜单。")); return;
	}
	bEnteringGame = false; bPlaying = true; bBusy = false;
	PlaytimeCheckpointSeconds = FMath::RoundToDouble(FPlatformTime::Seconds() * 100.00) / 100.00;
	// 先保留在会话中，即使单独更新时间失败，之后保存仍能补交真实打开时间。
	if (ULxGameSaveData* Session = Global->GetSaveManager()->GetSaveData()) Session->WorldState.LastOpenedAt = FDateTime::UtcNow();
	if (Store && !Store->RecordWorldVisit(ActiveWorldID, ActiveCharacterID))
		UE_LOG(LogTemp, Warning, TEXT("最后打开时间暂未写入，将在下一次成功保存时更新：%s"), *Store->GetLastError());
	if (Widget) Widget->RemoveFromParent();
	Widget = nullptr;
	// 保留展示对象与流送源，返回当前位置时不重建区域或等待固定遮罩时间。
	if (Preview.IsValid()) Preview->SetActorHiddenInGame(true);
	Controller->bAutoManageActiveCameraTarget = bAutomaticCameraBeforeMenu;
	Controller->SetViewTarget(Controller->GetPawn());
	Controller->SetInputMode(FInputModeGameOnly()); Controller->bShowMouseCursor = false;
	Controller->ResetIgnoreMoveInput();
	Controller->ResetIgnoreLookInput();
	if (ULocalPlayer* Player = Controller->GetLocalPlayer())
	{
		if (ULxLocalPlayerSubsystem* Local = Player->GetSubsystem<ULxLocalPlayerSubsystem>())
		{
			Local->SetGameState(ELxGameState::InGame);
			if (Local->GetUIManager()) Local->GetUIManager()->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}
	if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>()) LAN->OnLocalGameplayReady();
	// 最近游玩组合由成功保存时提交；仅进入另一角色不会抢占继续游戏的已保存目标。
}

void ULxMainMenuSubsystem::FailGameplayStart(const FString& Reason)
{
	if (ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>()) Global->GetSaveManager()->SetReadOnly(true);
	bEnteringGame = false; bPlaying = false; bBusy = false; PendingError = Reason; Status = Reason;
	if (ALxARPGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALxARPGGameMode>() : nullptr) Mode->ReturnToMainMenu();
	NotifyMenuStateChanged();
}

bool ULxMainMenuSubsystem::ReturnToMenu()
{
    if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>())
    {
        if (LAN->IsRemoteSession()) { LAN->RequestLeave(); return true; }
        if (LAN->IsHosting()) return LAN->BeginHostExit(true, false);
    }
	if (bEnteringGame || !bPlaying) return false;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	ALxARPGGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALxARPGGameMode>() : nullptr;
	if (!Mode) { Status = TEXT("当前游戏模式不支持原地返回主菜单。"); return false; }
	ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
	if (!Global || !Global->RequestSaveGame())
	{
		Status = Global && Global->GetSaveManager() && Global->GetSaveManager()->HasRestoreFailures()
			? TEXT("保存已保护：以下对象尚未恢复，当前游戏已保留。") + Global->GetSaveManager()->GetRestoreFailureDescription()
			: TEXT("保存失败，当前游戏已保留，请重试。");
		return false;
	}
	Global->GetSaveManager()->SetReadOnly(true);
	bPlaying = false;
	SelectedCharacterID = ActiveCharacterID;
	SelectedWorldID = ActiveWorldID;
	Mode->ReturnToMainMenu();
	return true;
}

void ULxMainMenuSubsystem::QuitGame()
{
    if (auto* LAN = GetGameInstance()->GetSubsystem<ULxLANSubsystem>())
    {
        if (LAN->IsRemoteSession()) { LAN->RequestLeave(true); return; }
        if (LAN->IsHosting()) { LAN->BeginHostExit(false, true); return; }
    }
	if (bBusy) return;
	ON_SCOPE_EXIT { NotifyMenuStateChanged(); };
	if (bPlaying)
	{
		ULxGameInstanceSubsystem* Global = GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
		if (!Global || !Global->RequestSaveGame())
		{
			Status = Global && Global->GetSaveManager() && Global->GetSaveManager()->HasRestoreFailures()
				? TEXT("保存已保护：以下对象尚未恢复，尚未退出游戏。") + Global->GetSaveManager()->GetRestoreFailureDescription()
				: TEXT("保存失败，尚未退出游戏。");
			return;
		}
		Global->GetSaveManager()->SetReadOnly(true);
	}
	UKismetSystemLibrary::QuitGame(GetWorld(), GetWorld()->GetFirstPlayerController(), EQuitPreference::Quit, false);
}
