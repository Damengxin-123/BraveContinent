#include "LxLANSubsystem.h"
#include "LxARPG/LxSource/Systems/DedicatedAccounts/LxDedicatedAccounts.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Misc/CommandLine.h"
#include "LxLANPlayerComponent.h"
#include "LxLANTransfer.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSettings.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreferences.h"
#include "LxARPG/LxSource/UI/MainMenu/LxLANPanelWidget.h"

void ULxLANSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    bHostingRequested = GetDefault<ULxMenuPreferences>()->bLANHostingEnabled;
    if (GEngine)
    {
        GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
        GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);
    }
    TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::Tick), 0.50f);
}

void ULxLANSubsystem::Deinitialize()
{
    FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
    if (GEngine) { GEngine->OnNetworkFailure().RemoveAll(this); GEngine->OnTravelFailure().RemoveAll(this); }
    if (Panel) Panel->RemoveFromParent(); Panel = nullptr;
    if (BoundSessions)
    {
        BoundSessions->ClearOnCreateSessionCompleteDelegate_Handle(CreatedHandle);
        BoundSessions->ClearOnFindSessionsCompleteDelegate_Handle(FoundHandle);
        BoundSessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinedHandle);
        if (bSearching) BoundSessions->CancelFindSessions();
        if (BoundSessions->GetNamedSession(NAME_GameSession)) BoundSessions->DestroySession(NAME_GameSession);
    }
    BoundSessions.Reset(); Search.Reset(); OnChanged.Clear();
    Super::Deinitialize();
}

IOnlineSessionPtr ULxLANSubsystem::Sessions() const
{
    IOnlineSubsystem* Subsystem = Online::GetSubsystem(GetWorld(), FName(TEXT("NULL")));
    return Subsystem ? Subsystem->GetSessionInterface() : nullptr;
}

bool ULxLANSubsystem::BindSessions()
{
    IOnlineSessionPtr Current = Sessions();
    if (!Current) { SetStatus(TEXT("局域网会话模块不可用，请检查空在线子系统插件。")); return false; }
    if (BoundSessions == Current) return true;
    if (BoundSessions)
    {
        BoundSessions->ClearOnCreateSessionCompleteDelegate_Handle(CreatedHandle);
        BoundSessions->ClearOnFindSessionsCompleteDelegate_Handle(FoundHandle);
        BoundSessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinedHandle);
    }
    BoundSessions = Current;
    CreatedHandle = Current->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleCreated));
    FoundHandle = Current->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::HandleFound));
    JoinedHandle = Current->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleJoined));
    return true;
}

void ULxLANSubsystem::SetStatus(const FString& Message)
{
    Status = Message; OnChanged.Broadcast();
    UE_LOG(LogTemp, Display, TEXT("局域网：%s"), *Message);
}

void ULxLANSubsystem::OpenPanel(APlayerController* Owner)
{
    if (!Owner || !Owner->IsLocalController()) return;
    if (!Panel)
    {
        UClass* Class = GetDefault<ULxMainMenuSettings>()->LANPanelWidgetClass.LoadSynchronous();
        if (!Class) { SetStatus(TEXT("未配置局域网窗口蓝图，请运行局域网界面制作工具。")); return; }
        Panel = CreateWidget<ULxLANPanelWidget>(Owner, Class);
    }
    if (!Panel) return;
    bPreviousCursor = Owner->bShowMouseCursor;
    if (FSlateApplication::IsInitialized()) PreviousFocus = FSlateApplication::Get().GetKeyboardFocusedWidget();
    Panel->AddToViewport(1200); Owner->bShowMouseCursor = true;
    FInputModeUIOnly Input; Input.SetWidgetToFocus(Panel->TakeWidget()); Owner->SetInputMode(Input);
    Panel->RefreshPanel();
    if (!bHosting && !bRemote) RefreshHosts();
}

void ULxLANSubsystem::ClosePanel()
{
    if (!Panel || IsBusy()) return;
    APlayerController* Owner = Panel->GetOwningPlayer();
    Panel->RemoveFromParent(); Panel = nullptr;
    if (!Owner) return;
    Owner->bShowMouseCursor = bPreviousCursor;
    const auto* PC = Cast<ALxPlayerController>(Owner);
    if (Owner->GetPawn() && (!PC || !PC->IsPauseMenuOpen())) Owner->SetInputMode(FInputModeGameOnly());
    else Owner->SetInputMode(FInputModeUIOnly());
    if (FSlateApplication::IsInitialized())
        if (auto Focus = PreviousFocus.Pin()) FSlateApplication::Get().SetKeyboardFocus(Focus);
    PreviousFocus.Reset();
}

void ULxLANSubsystem::RefreshHosts()
{
    if (IsBusy() || bSearching || bHosting || bRemote || !BindSessions()) return;
    if (const auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>(); Menu && Menu->HasSession())
    { Hosts.Reset(); SetStatus(TEXT("如需加入朋友的世界，请先保存并返回主菜单选择角色。")); return; }
    Search = MakeShared<FOnlineSessionSearch>(); Search->bIsLanQuery = true; Search->MaxSearchResults = 100;
    Search->TimeoutInSeconds = 3.00;
    bSearching = true; LastSearchAt = FPlatformTime::Seconds();
    SetStatus(TEXT("正在查找局域网内已开放的主机…"));
    if (!BoundSessions->FindSessions(0, Search.ToSharedRef())) { bSearching = false; SetStatus(TEXT("主机发现未能启动，请稍后刷新。")); }
}

void ULxLANSubsystem::HandleFound(bool bSuccess)
{
    bSearching = false;
    // 取消后台搜索并开始加入时，不让稍晚到达的发现回调覆盖连接提示或缓存。
    if (bJoining || bRemote || bHosting) return;
    if (!bSuccess) { SetStatus(TEXT("主机列表刷新失败，已保留上次结果，可以重试刷新。")); return; }
    Hosts.Reset(); DiscoveredSessions.Reset();
    if (bSuccess && Search)
    {
        TSet<FString> Seen;
        for (const auto& Result : Search->SearchResults)
        {
            FString Protocol, Room, Map; bool bOpen = false;
            const auto& Settings = Result.Session.SessionSettings;
            if (!Result.IsValid() || !Settings.Get(FName(TEXT("LX_PROTOCOL")), Protocol) || Protocol != LxLANTransfer::Protocol
                || !Settings.Get(FName(TEXT("LX_OPEN")), bOpen) || !bOpen) continue;
            const FString ID = Result.GetSessionIdStr(); if (ID.IsEmpty() || Seen.Contains(ID)) continue;
            Seen.Add(ID); Settings.Get(FName(TEXT("LX_ROOM")), Room); Settings.Get(FName(TEXT("LX_WORLD")), Map);
            FLxLANHost Host; Host.ID = ID; Host.Name = Room; Host.World = Map; Host.Capacity = Settings.NumPublicConnections;
            Host.Players = Host.Capacity - Result.Session.NumOpenPublicConnections;
            DiscoveredSessions.Add(ID, Result); Hosts.Add(MoveTemp(Host));
        }
        Hosts.Sort([](const FLxLANHost& A, const FLxLANHost& B) { return A.Name < B.Name; });
    }
    SetStatus(bSuccess ? (Hosts.IsEmpty() ? TEXT("未发现可加入的主机。请让同一局域网内的朋友在设置中开放联机。") : TEXT("选择主机，即可使用当前角色加入。"))
        : TEXT("局域网发现失败，请检查网络后刷新。"));
}

void ULxLANSubsystem::JoinHost(const FString& HostID)
{
    if (IsBusy() || bHosting || bRemote || !BindSessions()) return;
    const auto* Host = Hosts.FindByPredicate([&](const FLxLANHost& Entry) { return Entry.ID == HostID; });
    const auto* Result = DiscoveredSessions.Find(HostID);
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    if (Host && Host->Players >= Host->Capacity) { SetStatus(TEXT("房间人数已满，请选择其他主机。")); return; }
    if (!Host || !Result || !Menu || !Menu->BeginRemoteSession()) { SetStatus(TEXT("所选主机或角色已失效，请刷新后重试。")); return; }
    const FOnlineSessionSearchResult Choice = *Result;
    bRemote = true; bJoining = true; bLeaving = false; JoinStartedAt = FPlatformTime::Seconds();
    if (bSearching) { bSearching = false; BoundSessions->CancelFindSessions(); }
    SetStatus(TEXT("正在连接主机并上传当前角色…"));
    if (!BoundSessions->JoinSession(0, NAME_GameSession, Choice)) ReturnToLocalMenu(TEXT("加入失败，请刷新主机列表后重试。"));
}

bool ULxLANSubsystem::JoinFriend(const FString& FriendID)
{
    if (bHosting || bRemote || IsBusy()) return false;
    const auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>();
    const auto* Friend = Account ? Account->GetFriends().FindByPredicate([&FriendID](const FLxAccountFriend& Row)
    { return Row.ID == FriendID && Row.State == TEXT("accepted") && Row.bOnline && !Row.Endpoint.IsEmpty(); }) : nullptr;
    if (!Friend) return false;
    const FString Endpoint = Friend->Endpoint;
    const FString Name = Friend->Name;
    for (const TCHAR Ch : Endpoint)
        if (!FChar::IsAlnum(Ch) && Ch != '.' && Ch != '-' && Ch != ':') return false;
    const FURL Destination(nullptr, *Endpoint, TRAVEL_Absolute);
    if (!Destination.Valid || Destination.Host.IsEmpty() || Destination.Port < 1 || Destination.Port > 65535) return false;
    auto* PC = GetGameInstance()->GetFirstLocalPlayerController();
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    if (!PC || !Menu || !Menu->BeginRemoteSession())
    {
        SetStatus(TEXT("请先保存并返回主菜单，选择要带入好友地图的角色。"));
        return false;
    }
    bRemote = true;
    bDedicated = false;
    bDedicatedSaveConfirmed = false;
    bJoining = true;
    bLeaving = false;
    JoinStartedAt = FPlatformTime::Seconds();
    if (bSearching && BoundSessions) { bSearching = false; BoundSessions->CancelFindSessions(); }
    if (Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    SetStatus(TEXT("正在直连好友：") + Name);
    PC->ClientTravel(Endpoint, TRAVEL_Absolute);
    return true;
}

void ULxLANSubsystem::GetFriendPresence(FString& OutEndpoint, FString& OutMap) const
{
    OutEndpoint.Reset();
    OutMap.Reset();
    auto* Driver = GetWorld() ? GetWorld()->GetNetDriver() : nullptr;
    if (!IsAcceptingPlayers() || !Driver || GetWorld()->GetNetMode() != NM_ListenServer) return;
    const auto BoundAddress = Driver->GetLocalAddr();
    if (!BoundAddress || BoundAddress->GetPort() < 1) return;
    FString Endpoint = GetDefault<ULxMainMenuSettings>()->FriendHostEndpoint.TrimStartAndEnd();
    FString Override;
    if (FParse::Value(FCommandLine::Get(), TEXT("LxFriendHostEndpoint="), Override)) Endpoint = Override;
    if (Endpoint.IsEmpty())
    {
        auto* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
        if (!Sockets) return;
        bool bCanBindAll = false;
        const auto Local = Sockets->GetLocalHostAddr(*GLog, bCanBindAll);
        const FString Host = Local->ToString(false);
        if (!Local->IsValid() || Host == TEXT("0.0.0.0") || Host.Contains(TEXT(":"))) return;
        Endpoint = FString::Printf(TEXT("%s:%d"), *Host, BoundAddress->GetPort());
    }
    FString Host, Port;
    if (Endpoint.Len() > 260 || !Endpoint.Split(TEXT(":"), &Host, &Port) || Host.IsEmpty() ||
        Port.IsEmpty() || Port.Len() > 5 || FCString::Atoi(*Port) < 1 || FCString::Atoi(*Port) > 65535 ||
        Host == TEXT("0.0.0.0") || Host.StartsWith(TEXT(".")) || Host.EndsWith(TEXT("."))) return;
    for (TCHAR Ch : Host)
        if (Ch > 127 || (!FChar::IsAlnum(Ch) && Ch != '.' && Ch != '-')) return;
    for (TCHAR Ch : Port)
        if (Ch < '0' || Ch > '9') return;
    OutEndpoint = MoveTemp(Endpoint);
    const auto* Room = BoundSessions ? BoundSessions->GetNamedSession(NAME_GameSession) : nullptr;
    if (Room) Room->SessionSettings.Get(FName(TEXT("LX_WORLD")), OutMap);
    if (OutMap.IsEmpty()) OutMap = TEXT("好友的地图");
    FTCHARToUTF8 MapUtf8(*OutMap);
    if (MapUtf8.Length() > 256) OutMap = OutMap.Left(60);
}

bool ULxLANSubsystem::AllowsDedicatedClient(ENetMode Mode, const FString& RemoteAddress)
{
    if (Mode != NM_DedicatedServer || !LxDedicatedAccounts::IsRunning()) return false;
    return !FParse::Param(FCommandLine::Get(), TEXT("LxLocalDedicated"))
        || RemoteAddress == TEXT("127.0.0.1") || RemoteAddress.StartsWith(TEXT("127.0.0.1:"));
}

bool ULxLANSubsystem::JoinLocalDedicatedServer(int32 Port)
{
    return Port > 0 && Port <= 65535 && JoinDedicatedServer(FString::Printf(TEXT("127.0.0.1:%d"), Port));
}

bool ULxLANSubsystem::JoinDedicatedServer(const FString& Address)
{
    const FString Server = Address.TrimStartAndEnd();
    if (Server.IsEmpty() || Server.Len() > 260 || IsBusy() || bHosting || bRemote) return false;
    for (const TCHAR Ch : Server)
        if (!FChar::IsAlnum(Ch) && Ch != '.' && Ch != '-' && Ch != ':' && Ch != '[' && Ch != ']') return false;
    const FURL Destination(nullptr, *Server, TRAVEL_Absolute);
    if (!Destination.Valid || Destination.Host.IsEmpty() || Destination.Port < 1 || Destination.Port > 65535) return false;
    auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>();
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    auto* PC = GetGameInstance()->GetFirstLocalPlayerController();
    if (!PC || !Account || !Account->IsLoggedIn() || !Menu || !Menu->BeginRemoteSession()) return false;
    bDedicated = true;
    bDedicatedSaveConfirmed = false;
    bRemote = true;
    bJoining = true;
    JoinStartedAt = FPlatformTime::Seconds();
    if (Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    SetStatus(TEXT("正在连接专用服务器…"));
    PC->ClientTravel(Server, TRAVEL_Absolute);
    return true;
}

void ULxLANSubsystem::HandleJoined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
    if (Name != NAME_GameSession || !bJoining || !bRemote) return;
    FString Address;
    if (Result != EOnJoinSessionCompleteResult::Success || !BoundSessions || !BoundSessions->GetResolvedConnectString(Name, Address))
    { ReturnToLocalMenu(TEXT("主机已关闭、人数已满或连接失败，请重新选择。")); return; }
    if (Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    if (auto* PC = GetGameInstance()->GetFirstLocalPlayerController()) PC->ClientTravel(Address, TRAVEL_Absolute);
    else ReturnToLocalMenu(TEXT("本地玩家控制器不可用。"));
}

void ULxLANSubsystem::SetHostingEnabled(bool bEnabled)
{
    if (bRemote || IsBusy()) { SetStatus(TEXT("当前连接操作完成后才能修改主机设置。")); return; }
    bHostingRequested = bEnabled;
    auto* Preferences = GetMutableDefault<ULxMenuPreferences>(); Preferences->bLANHostingEnabled = bEnabled;
    FString SmokeRole;
    if (!FParse::Value(FCommandLine::Get(), TEXT("LxLANSmokeRole="), SmokeRole)) Preferences->SaveConfig();
    if (!bEnabled && bHosting) { BeginHostExit(false, false); return; }
    if (bEnabled) OnLocalGameplayReady();
    else SetStatus(TEXT("局域网联机已关闭。"));
}

void ULxLANSubsystem::OnLocalGameplayReady()
{
    if (!bHostingRequested || bRemote || bHosting || bCreating) return;
    const auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALxARPGGameMode>() : nullptr;
    if (!Menu || !Menu->HasSession() || Menu->IsEnteringGame() || !Mode || Mode->IsShowingMainMenu())
    { SetStatus(TEXT("已启用局域网联机，进入所选地图后自动开放主机。")); return; }
    StartHosting();
}

void ULxLANSubsystem::StartHosting()
{
    if (!BindSessions() || !GetWorld()) return;
    if (bSearching) { BoundSessions->CancelFindSessions(); bSearching = false; }
    if (BoundSessions->GetNamedSession(NAME_GameSession)) { SetStatus(TEXT("上一次会话尚未结束，请稍后重试。")); return; }
    FURL URL = GetWorld()->URL;
    if (!GetWorld()->GetNetDriver() && !GetWorld()->Listen(URL)) { SetStatus(TEXT("主机监听失败，游戏端口可能已被其他进程占用。")); return; }
    if (auto* PC = GetGameInstance()->GetFirstLocalPlayerController()) PC->SetPause(false);
    FOnlineSessionSettings Settings;
    Settings.bIsLANMatch = true; Settings.bShouldAdvertise = true; Settings.bAllowJoinInProgress = true;
    Settings.NumPublicConnections = 4; Settings.NumPrivateConnections = 0;
    Settings.Set(FName(TEXT("LX_PROTOCOL")), LxLANTransfer::Protocol, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(FName(TEXT("LX_OPEN")), true, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    const auto* Character = Menu ? Menu->GetSelectedCharacter() : nullptr;
    FString WorldName = TEXT("新的旅程");
    if (Menu) for (const auto& World : Menu->GetWorlds()) if (World.ID == Menu->GetSelectedWorldID()) WorldName = World.Name;
    FString RoomName = (Character ? Character->Name : TEXT("旅人")) + TEXT("的世界");
#if WITH_DEV_AUTOMATION_TESTS
    // 验收进程用随机目录标识房间，访客不会误入局域网内的真实玩家房间。
    FString SmokeRole, SmokePrefix;
    if (FParse::Value(FCommandLine::Get(), TEXT("LxLANSmokeRole="), SmokeRole)
        && FParse::Value(FCommandLine::Get(), TEXT("LxMenuSavePrefix="), SmokePrefix) && SmokePrefix.StartsWith(TEXT("LxLANSmoke_"))) RoomName = SmokePrefix;
#endif
    Settings.Set(FName(TEXT("LX_ROOM")), RoomName, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(FName(TEXT("LX_WORLD")), WorldName, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    bCreating = true;
    if (!BoundSessions->CreateSession(0, NAME_GameSession, Settings)) HandleCreated(NAME_GameSession, false);
}

void ULxLANSubsystem::HandleCreated(FName Name, bool bSuccess)
{
    if (Name != NAME_GameSession || !bCreating) return;
    bCreating = false; bHosting = bSuccess;
    if (bSuccess)
    {
        BoundSessions->StartSession(Name);
        UpdateAdvertisement();
        if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>()) Account->UpdateFriendPresence();
        SetStatus(TEXT("主机已开放，好友和局域网玩家可以查找并加入。"));
    }
    else
    {
        if (GEngine && GetWorld()) GEngine->ShutdownWorldNetDriver(GetWorld());
        if (auto* PC = Cast<ALxPlayerController>(GetGameInstance()->GetFirstLocalPlayerController()); PC && PC->IsPauseMenuOpen()) PC->SetPause(true);
        SetStatus(TEXT("局域网房间创建失败，当前单人游戏可以继续。"));
    }
}

TArray<FLxLANPlayer> ULxLANSubsystem::GetPlayers() const
{
    TArray<FLxLANPlayer> Players;
    if (!bHosting || !GetWorld()) return Players;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* PC = Cast<ALxPlayerController>(It->Get());
        auto* Connection = PC ? PC->FindComponentByClass<ULxLANPlayerComponent>() : nullptr;
        if (!PC || PC->IsLocalController() || !Connection || !PC->GetSessionCharacterIndex().IsValid()) continue;
        FLxLANPlayer Player; Player.ID = PC->GetSessionCharacterIndex(); Player.Name = Connection->GetPlayerName();
        Player.bLeaving = Connection->IsDeparting(); Players.Add(MoveTemp(Player));
    }
    return Players;
}

void ULxLANSubsystem::KickPlayer(const FGuid& CharacterID)
{
    if (!bHosting || bClosingHost || !CharacterID.IsValid()) return;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* PC = Cast<ALxPlayerController>(It->Get()); PC && !PC->IsLocalController() && PC->GetSessionCharacterIndex() == CharacterID)
            if (auto* Connection = PC->FindComponentByClass<ULxLANPlayerComponent>())
            {
                SetStatus(Connection->BeginDeparture(TEXT("主机已将你移出房间，角色进度已保存。"))
                    ? TEXT("正在回传角色存档，确认保存后将移出玩家…") : TEXT("当前正在同步或保存失败，请稍候重试。"));
                return;
            }
}

void ULxLANSubsystem::RequestLeave(bool bQuit)
{
    if (!bRemote || bLeaving || bJoining) return;
    auto* PC = GetGameInstance()->GetFirstLocalPlayerController();
    auto* Connection = PC ? PC->FindComponentByClass<ULxLANPlayerComponent>() : nullptr;
    if (!Connection) { SetStatus(TEXT("连接组件不可用，请稍后重试。")); return; }
    if (!Panel) OpenPanel(PC);
    bLeaving = true; bQuitAfterLeave = bQuit; SetStatus(TEXT("正在请求主机保存角色…")); Connection->ServerRequestLeave();
}

bool ULxLANSubsystem::BeginHostExit(bool bReturnToMenu, bool bQuit)
{
    if (!bHosting || bClosingHost) return false;
    if (!Panel) OpenPanel(GetGameInstance()->GetFirstLocalPlayerController());
    bClosingHost = true; bMenuAfterHostExit = bReturnToMenu; bQuitAfterHostExit = bQuit;
    if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>()) Account->UpdateFriendPresence();
    UpdateAdvertisement(); SetStatus(TEXT("正在保存所有访客的角色，完成后关闭房间…"));
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* PC = Cast<ALxPlayerController>(It->Get()); PC && !PC->IsLocalController())
            if (auto* Connection = PC->FindComponentByClass<ULxLANPlayerComponent>(); Connection && !Connection->IsDeparting())
                if (!Connection->BeginDeparture(TEXT("主机已关闭房间，角色进度已保存。")))
                { CancelHostExit(TEXT("访客存档正在同步或保存失败，请稍后重试关闭房间。")); return false; }
    return true;
}

void ULxLANSubsystem::CancelHostExit(const FString& Message)
{
    bClosingHost = false; bLeaving = false; bQuitAfterLeave = false; bMenuAfterHostExit = false; bQuitAfterHostExit = false;
    if (bHosting)
    {
        bHostingRequested = true;
        auto* Preferences = GetMutableDefault<ULxMenuPreferences>(); Preferences->bLANHostingEnabled = true;
        FString SmokeRole;
        if (!FParse::Value(FCommandLine::Get(), TEXT("LxLANSmokeRole="), SmokeRole)) Preferences->SaveConfig();
        UpdateAdvertisement();
        if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>()) Account->UpdateFriendPresence();
    }
    SetStatus(Message);
}

void ULxLANSubsystem::FinishHostExit()
{
    const bool bMenu = bMenuAfterHostExit, bQuit = bQuitAfterHostExit;
    bHosting = false; bClosingHost = false; bMenuAfterHostExit = false; bQuitAfterHostExit = false;
    if (BoundSessions && BoundSessions->GetNamedSession(NAME_GameSession)) BoundSessions->DestroySession(NAME_GameSession);
    if (GEngine && GetWorld()) GEngine->ShutdownWorldNetDriver(GetWorld());
    // 房间关闭后恢复原有单人暂停语义，避免暂停菜单仍在时世界继续运行。
    if (auto* PC = Cast<ALxPlayerController>(GetGameInstance()->GetFirstLocalPlayerController()); PC && PC->IsPauseMenuOpen()) PC->SetPause(true);
    SetStatus(TEXT("访客角色已保存，局域网房间已关闭。"));
    if ((bMenu || bQuit) && Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    if (Menu && bQuit) Menu->QuitGame();
    else if (Menu && bMenu && !Menu->ReturnToMenu())
    { SetStatus(Menu->GetStatus()); OpenPanel(GetGameInstance()->GetFirstLocalPlayerController()); }
}

void ULxLANSubsystem::UpdateAdvertisement()
{
    if (!bHosting || !BoundSessions) return;
    if (auto* Session = BoundSessions->GetNamedSession(NAME_GameSession))
    {
        int32 Count = 0;
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (IsValid(It->Get())) ++Count;
        Session->NumOpenPublicConnections = FMath::Max(0, Session->SessionSettings.NumPublicConnections - Count);
        Session->SessionSettings.bShouldAdvertise = !bClosingHost;
        Session->SessionSettings.Set(FName(TEXT("LX_OPEN")), !bClosingHost, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
        BoundSessions->UpdateSession(NAME_GameSession, Session->SessionSettings, true);
    }
}

void ULxLANSubsystem::OnRemoteGameplayReady()
{
    if (!bRemote) return;
    bJoining = false;
    if (Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    if (auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>()) Menu->CompleteRemoteGameplayStart(GetGameInstance()->GetFirstLocalPlayerController());
    SetStatus(bDedicated ? TEXT("已进入专用服务器，角色进度由服务器保存。") : TEXT("已进入主机世界，个人角色进度将定期回传保存。"));
}

void ULxLANSubsystem::OnRemoteDepartureStarted()
{
    if (!bRemote) return;
    if (!Panel) OpenPanel(GetGameInstance()->GetFirstLocalPlayerController());
    bLeaving = true; SetStatus(TEXT("正在保存角色，完成后离开主机…"));
}

void ULxLANSubsystem::ReturnToLocalMenu(const FString& Message)
{
    if (!bRemote) return;
    const bool bQuit = bQuitAfterLeave;
    const bool bWasDedicated = bDedicated;
    bDedicated = false;
    bRemote = false; bJoining = false; bLeaving = false; bQuitAfterLeave = false;
    Hosts.Reset(); DiscoveredSessions.Reset();
    if (Panel) { Panel->RemoveFromParent(); Panel = nullptr; }
    if (BoundSessions && BoundSessions->GetNamedSession(NAME_GameSession)) BoundSessions->DestroySession(NAME_GameSession);
    if (auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>())
    {
        Menu->ResetAfterRemoteSession(Message);
        if (bWasDedicated) Menu->RequireAccountReloadAfterDedicated();
    }
    SetStatus(Message);
    if (bQuit) { UKismetSystemLibrary::QuitGame(GetWorld(), GetGameInstance()->GetFirstLocalPlayerController(), EQuitPreference::Quit, false); return; }
    const FString Map = GetDefault<ULxMainMenuSettings>()->DefaultLevel.ToSoftObjectPath().GetLongPackageName();
    UGameplayStatics::OpenLevel(GetWorld(), FName(*Map), true);
}

void ULxLANSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || !bRemote) return;
    ReturnToLocalMenu(TEXT("与主机的连接已中断，已保留最近成功同步的角色进度。") + Error.Left(160));
}

void ULxLANSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
    if (!World || World->GetGameInstance() != GetGameInstance() || !bRemote) return;
    ReturnToLocalMenu(TEXT("连接场景加载失败，原角色存档已保留。") + Error.Left(160));
}

bool ULxLANSubsystem::Tick(float DeltaTime)
{
    if (!GetWorld() || !GetWorld()->IsGameWorld()) return true;
    const double Now = FPlatformTime::Seconds();
    if (bJoining && Now - JoinStartedAt > 60.00) { ReturnToLocalMenu(TEXT("连接或角色恢复超时，原角色存档已保留。")); return true; }
    if (bClosingHost)
    {
        bool bHasGuest = false;
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
            if (auto* PC = It->Get(); PC && !PC->IsLocalController()) { bHasGuest = true; break; }
        if (!bHasGuest) FinishHostExit();
    }
    if (bHosting && Now - LastRosterAt >= 1.00) { LastRosterAt = Now; UpdateAdvertisement(); OnChanged.Broadcast(); }
    const auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    if (Panel && !bRemote && !bHosting && !IsBusy() && !bSearching && Menu && !Menu->HasSession() && Now - LastSearchAt >= 6.00) RefreshHosts();
    return true;
}
