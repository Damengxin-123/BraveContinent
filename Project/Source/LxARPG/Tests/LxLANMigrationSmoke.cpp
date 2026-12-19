#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxGroundLootSmoke.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANPlayerComponent.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfileStore.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/Manager/LxTogglePanelUIManager.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "LxARPG/LxSource/UI/Profession/LxProfessionWidget.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"

/** 仅显式命令行启用的双进程简要验收；强制随机测试目录，避免触碰玩家进度。 */
namespace LxLANSmoke
{
    /** 使用真实局域网发现、角色恢复和踢出确认验证完整链路。 */
    struct FRun
    {
        /** 本进程承担主机还是访客。 */
        FString Role;
        /** 两个进程分别持有的隔离存档前缀。 */
        FString Prefix;
        /** 显式启用时通过同一双进程启动流程执行掉落验收。 */
        bool bLootSmoke = false;
        /** 第二次启动主机时跳过开房，直接确认回读的世界状态。 */
        bool bLootReload = false;
        /** 使用真实账号列表替代广播发现的验收开关。 */
        bool bFriendSmoke = false;
        /** 已提交本次验收账号的登录请求。 */
        bool bLoginStarted = false;
        /** 独立的掉落验收阶段和双进程同步。 */
        FLxGroundLootSmoke LootSmoke;
        /** 当前验收阶段。 */
        int32 Phase = 0;
        /** 真实超时起点。 */
        double Started = FPlatformTime::Seconds();
        /** 最近一个阶段开始时间。 */
        double PhaseAt = Started;
        /** 访客在连接前固定的角色身份。 */
        FGuid GuestID;
        /** 访客本机地图快照槽位，返回后必须保持不变。 */
        FString LocalWorldSlot;
        /** 本机地图原始内容，用于确认联机不会覆盖本机世界。 */
        TArray<uint8> LocalWorldBytes;
        /** 客户端首次完成接入时观察到的主机历法秒数。 */
        double InitialClientTime = 0.00;
        /** 确认接入后仍按主机流速推进，而非仅复制了一次静态值。 */
        bool bClientTimeAdvanced = false;
        /** 客户端阅读职业书后，职业和消耗都同步回来。 */
        bool bClientProfessionSynced = false;
        /** 验收期间服务端仅给访客准备一次职业书。 */
        bool bGuestBookProvided = false;
        /** 访客通过实际背包槽位发过阅读请求。 */
        bool bGuestBookRead = false;
        /** 在服务器收到学习请求后留出复制与客户端显示的验收时间。 */
        double GuestProfessionConfirmedAt = 0.00;
        /** 输出简要结果后退出本工具创建的进程。 */
        bool Finish(bool bSuccess, const FString& Detail)
        {
            auto Result = MakeShared<FJsonObject>(); Result->SetBoolField(TEXT("success"), bSuccess);
            Result->SetStringField(TEXT("role"), Role); Result->SetStringField(TEXT("detail"), Detail);
            Result->SetNumberField(TEXT("phase"), Phase);
            FString Json; FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Json));
            const FString Directory = FPaths::ProjectSavedDir() / TEXT("LAN/双进程验收"); IFileManager::Get().MakeDirectory(*Directory, true);
            FFileHelper::SaveStringToFile(Json, *(Directory / (Role + TEXT(".json"))), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
            UE_LOG(LogTemp, Display, TEXT("LAN_SMOKE_%s %s"), bSuccess ? TEXT("PASS") : TEXT("FAIL"), *Detail);
            FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1); return false;
        }
        /** 推进一次非阻塞验收，完整执行一次加入和安全踢出。 */
        bool Tick(float DeltaTime)
        {
            if (!GEngine) return true;
            const double Now = FPlatformTime::Seconds();
            if (Now - Started > 150.00) return Finish(false, TEXT("双进程验收超时。"));
            UWorld* World = nullptr;
            for (const auto& Context : GEngine->GetWorldContexts())
                if (Context.World() && Context.World()->IsGameWorld() && Context.World()->GetGameInstance()) { World = Context.World(); break; }
            if (!World || !World->HasBegunPlay()) return true;
            auto* GI = World->GetGameInstance(); auto* Menu = GI->GetSubsystem<ULxMainMenuSubsystem>(); auto* LAN = GI->GetSubsystem<ULxLANSubsystem>();
            if (!Menu || !LAN) return true;
            auto* Account = GI->GetSubsystem<ULxAccountSyncSubsystem>();
            if (bFriendSmoke && (!Account || !Account->IsLoggedIn()))
            {
                if (!Account || !ULxAccountSyncSubsystem::IsLoginRequired()) return Finish(false, TEXT("好友验收必须通过账号服务登录。"));
                if (!bLoginStarted)
                {
                    bLoginStarted = true;
                    Account->Login(Role == TEXT("Host") ? TEXT("friend-smoke-host") : TEXT("friend-smoke-guest"),
                        TEXT("FriendLocalSmokeOnly2026"));
                }
                else if (!Account->IsLoggingIn()) return Finish(false, Account->GetLoginStatus().ToString());
                return true;
            }
            const FString StorePrefix = bFriendSmoke ? Prefix + TEXT("_Account_") + Account->GetAccountID() : Prefix;
            auto* PC = Cast<ALxPlayerController>(GI->GetFirstLocalPlayerController());
            auto* Global = GI->GetSubsystem<ULxGameInstanceSubsystem>();
            auto* Time = Global ? Global->GetWorldInfoManager() : nullptr;
            if (!Time) return Finish(false, TEXT("世界时间管理器不可用。"));
            if (auto* Character = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr) Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            if (Role == TEXT("Host"))
            {
                if (Phase == 0 && Menu->CanEnterGame()) { Menu->EnterGame(); Phase = 1; PhaseAt = Now; }
                if (Phase == 1 && Menu->HasSession() && !Menu->IsEnteringGame())
                {
                    if (bLootReload && PC && PC->GetPawn())
                    {
                        FString Detail;
                        const TOptional<bool> Result = LootSmoke.TickHost(*World, *PC, *Menu, Detail);
                        return !Result.IsSet() || Finish(Result.GetValue(), Detail);
                    }
                    Time->SetTotalGameSeconds(123456.78); Time->SetTimeScale(7.50);
                    LAN->SetHostingEnabled(true); Phase = 2; PhaseAt = Now;
                }
                if (bLootSmoke && Phase == 2)
                {
                    if (!PC || !PC->GetPawn()) return true;
                    FString Detail;
                    const TOptional<bool> Result = LootSmoke.TickHost(*World, *PC, *Menu, Detail);
                    return !Result.IsSet() || Finish(Result.GetValue(), Detail);
                }
                if (Phase == 2 && LAN->GetPlayers().Num() == 1)
                {
                    for (auto It = World->GetPlayerControllerIterator(); It; ++It)
                        if (auto* Guest = It->Get(); Guest && !Guest->IsLocalController() && Guest->GetPawn() && Now - PhaseAt > 15.00)
                        {
                            auto* Connection = Guest->FindComponentByClass<ULxLANPlayerComponent>();
                            auto* Save = Guest->GetPawn()->FindComponentByClass<ULxCharacterSaveComponent>();
                            TStrongObjectPtr<ULxGameSaveData> Data(NewObject<ULxGameSaveData>());
                            if (!Save || !Connection || !Save->CaptureSaveData(Data.Get())) return Finish(false, TEXT("无法采集远端角色。"));
                            auto& Record = Data->Players.FindChecked(Save->GetSaveID());
                            const FGameplayTag Profession=FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.魔法师.见习魔法师"));
                            if (!Record.Professions.ContainsByPredicate([&](const FLxProfessionSaveRecord& Entry){return Entry.ProfessionIDTag==Profession;}))
                            {
                                if (!bGuestBookProvided)
                                {
                                    auto* Pawn = Cast<ALxPlayerCharacter>(Guest->GetPawn());
                                    const FGameplayTag Book = FGameplayTag::RequestGameplayTag(TEXT("物品.消耗品.职业书.实习魔法师"));
                                    if (!Pawn || !Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>()->AddItemList({FLxItemQuote(Book, 1)}))
                                        return Finish(false, TEXT("无法为访客准备职业书。"));
                                    bGuestBookProvided = true;
                                }
                                return true;
                            }
                            if (GuestProfessionConfirmedAt<=0.00) { GuestProfessionConfirmedAt=Now; return true; }
                            if (Now-GuestProfessionConfirmedAt<2.00) return true;
                            GuestID = Record.CharacterIndex; Record.BackpackSlotCount = 137;
                            if (!Save->RestoreSaveData(Data.Get())) return Finish(false, TEXT("无法写入验收用角色进度。"));
                            LAN->KickPlayer(GuestID); Phase = 3; PhaseAt = Now; break;
                        }
                }
                if (Phase == 3 && LAN->GetPlayers().IsEmpty() && Now - PhaseAt > 2.00)
                { LAN->SetHostingEnabled(false); Phase = 4; }
                if (Phase == 4 && !LAN->IsHosting()) return Finish(true, TEXT("已发现访客、恢复其独立角色、修改个人进度并在保存确认后踢出，随后关闭房间。"));
            }
            else
            {
                if (Phase == 0 && !Menu->IsBusy() && Menu->GetSelectedCharacter())
                {
                    GuestID = Menu->GetSelectedCharacter()->ID;
                    TStrongObjectPtr<ULxSaveProfileStore> Store(NewObject<ULxSaveProfileStore>());
                    if (!Store->Initialize(StorePrefix, 0, FString()) || Store->GetCatalog()->Worlds.IsEmpty())
                        return Finish(false, TEXT("无法读取访客隔离目录。"));
                    LocalWorldSlot = Store->GetCatalog()->Worlds[0].Slot;
                    UGameplayStatics::LoadDataFromSlot(LocalWorldBytes, LocalWorldSlot, 0);
                    if (bFriendSmoke) Account->RefreshFriends();
                    else LAN->RefreshHosts();
                    Phase = 1; PhaseAt = Now;
                }
                if (bFriendSmoke && Phase == 1)
                {
                    const auto* Friend = Account->GetFriends().FindByPredicate([](const FLxAccountFriend& Row)
                    { return Row.Name == TEXT("friend-smoke-host") && Row.bOnline && !Row.Endpoint.IsEmpty(); });
                    if (Friend && LAN->JoinFriend(Friend->ID)) { Phase = 2; PhaseAt = Now; }
                    else if (Now - PhaseAt > 3.00) { Account->RefreshFriends(); PhaseAt = Now; }
                }
                if (!bFriendSmoke && Phase == 1 && !LAN->IsSearching())
                {
                    const FString ExpectedHost = Prefix.LeftChop(6) + TEXT("_Host");
                    const auto* Host = LAN->GetHosts().FindByPredicate([&](const FLxLANHost& Entry) { return Entry.Name == ExpectedHost; });
                    if (Host)
                    {
                        // 后台刷新尚未完成时也能点击缓存的主机，覆盖真实窗口的连续刷新场景。
                        const FString HostID = Host->ID; LAN->RefreshHosts(); LAN->JoinHost(HostID); Phase = 2; PhaseAt=Now;
                    }
                    else if (Now - PhaseAt > 5.00) { LAN->RefreshHosts(); PhaseAt = Now; }
                }
                if (Phase == 2 && LAN->IsRemoteSession() && !LAN->IsBusy() && PC && PC->GetPawn())
                {
                    if (bLootSmoke)
                    {
                        FString Detail;
                        const TOptional<bool> Result = LootSmoke.TickGuest(*World, *PC, Detail);
                        return !Result.IsSet() || Finish(Result.GetValue(), Detail);
                    }
                    auto* Local = ULxLocalPlayerSubsystem::GetFromLocalPlayer(PC->GetLocalPlayer());
                    auto* UI = Local ? Local->GetUIManager() : nullptr;
                    auto* Panels = UI ? UI->GetTogglePanelUIManager() : nullptr;
                    int32 PlayerCount = 0;
                    for (TActorIterator<ALxPlayerCharacter> It(World); It; ++It) ++PlayerCount;
                    if (PC->HasAuthority() || PC->GetSessionCharacterIndex() != GuestID || PlayerCount != 2)
                    {
                        // 会话就绪与 Actor/身份复制不是同一帧，等待这三个事实到齐再检查 UI。
                        if (Now-PhaseAt<30.00) return true;
                        return Finish(false, TEXT("客户端未正确接管独立角色或未收到双方角色。"));
                    }
                    if (!Local || !Local->IsCharacterFeatureAvailable() || !UI || !UI->IsInViewport()
                        || UI->GetOwningPlayer() != PC || !Panels)
                        return Finish(false, FString::Printf(TEXT("客户端界面绑定失效：本地玩家=%d，功能状态=%d，UI=%d，视口=%d，拥有者=%d，面板=%d。"),
                            Local != nullptr, Local && Local->IsCharacterFeatureAvailable(), UI != nullptr,
                            UI && UI->IsInViewport(), UI && UI->GetOwningPlayer() == PC, Panels != nullptr));
                    if (!Panels->ShowPanelForInput(ELxInputActionID::Backpack)) return Finish(false, TEXT("客户端背包面板未注册或无法打开。"));
                    if (!PC->TogglePauseMenu()) return Finish(false, TEXT("客户端暂停界面无法打开。"));
                    PC->ResumeFromPauseMenu();
                    // 职业面板用于查看，稍后通过本角色的实际背包槽读取职业书。
                    if (!Panels->ShowPanelForInput(ELxInputActionID::Profession)) return Finish(false,TEXT("客户端职业面板未注册。"));
                    TArray<UUserWidget*> ProfessionWidgets;
                    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World,ProfessionWidgets,ULxProfessionWidget::StaticClass(),false);
                    ULxProfessionWidget* ProfessionUI=nullptr;
                    for (UUserWidget* Widget : ProfessionWidgets)
                        if (auto* Candidate=Cast<ULxProfessionWidget>(Widget); Candidate && Candidate->GetOwningPlayer()==PC && Candidate->GetOwningUIManager()==UI && Candidate->IsVisible()) ProfessionUI=Candidate;
                    if (!ProfessionUI) return Finish(false,TEXT("客户端职业窗口未构建。"));
                    const FGameplayTag Mage=FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.魔法师.见习魔法师"));
                    ProfessionUI->SelectProfession(Mage);
                    auto* Data=ProfessionUI->CharacterTransaction.Get();
                    if (!Data || Data->GetOwner()!=PC->GetPawn() || ProfessionUI->GetSelectedProfessionIDTag()!=Mage)
                        return Finish(false,TEXT("客户端职业UI未绑定当前角色或可学习定义。"));
                    InitialClientTime = Time->GetWorldTime().TotalGameSeconds;
                    if (InitialClientTime < 123456.78 || InitialClientTime > 125000.00 || Time->GetWorldTime().TimeScale != 7.50
                        || Time->SetTotalGameSeconds(1.00)) return Finish(false, TEXT("客户端时间未跟随主机或错误取得改时权限。"));
                    Phase = 3; PhaseAt = Now;
                }
                if (Phase == 3 && LAN->IsRemoteSession() && Now - PhaseAt > 1.00)
                {
                    bClientTimeAdvanced |= Time->GetWorldTime().TotalGameSeconds > InitialClientTime + 1.00;
                    if (const auto* Player=PC ? Cast<ALxPlayerCharacter>(PC->GetPawn()) : nullptr)
                    {
                        auto* Data = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
                        const FGameplayTag Book = FGameplayTag::RequestGameplayTag(TEXT("物品.消耗品.职业书.实习魔法师"));
                        if (!bGuestBookRead)
                        {
                            TArray<ULxItemSlotData*> Slots;
                            Data->GetAllBackpackItems(Slots);
                            for (ULxItemSlotData* Slot : Slots)
                                if (Slot && Slot->GetItem() && Slot->GetItem()->ItemIDTag() == Book)
                                {
                                    Slot->ItemUse();
                                    bGuestBookRead = true;
                                    break;
                                }
                        }
                        FLxProfessionRuntimeData Runtime;
                        bClientProfessionSynced |= bGuestBookRead && Data->GetProfessionRuntimeData(
                            FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.魔法师.见习魔法师")),Runtime) && Runtime.Level==1
                            && !Data->CheckHaveItemList({FLxItemQuote(Book, 1)});
                    }
                }
                if (Phase == 3 && !LAN->IsRemoteSession())
                {
                    TStrongObjectPtr<ULxSaveProfileStore> Store(NewObject<ULxSaveProfileStore>());
                    if (!Store->Initialize(StorePrefix, 0, FString())) return Finish(false, TEXT("断开后无法重读角色目录。"));
                    TStrongObjectPtr<ULxCharacterProfileSave> Character(Store->ReadCharacter(GuestID)); TArray<uint8> WorldBytes;
                    UGameplayStatics::LoadDataFromSlot(WorldBytes, LocalWorldSlot, 0);
                    if (!bClientTimeAdvanced || !bClientProfessionSynced || !Character || Character->Record.CharacterIndex != GuestID || Character->Record.BackpackSlotCount != 137
                        || Store->GetCatalog()->Worlds[0].Slot != LocalWorldSlot || WorldBytes != LocalWorldBytes)
                        return Finish(false, TEXT("角色最终进度未保存或本机地图被改写。"));
                    return Finish(true, TEXT("双方角色复制正常；客户端职业书经服务器学习并扣除；背包与暂停可用；时间同步推进；踢出前保存个人进度，本机地图未改写。"));
                }
            }
            return true;
        }
        /** 只接受受控角色和隔离前缀，并安装真实时间轮询。 */
        FRun()
        {
            if (!FParse::Value(FCommandLine::Get(), TEXT("LxLANSmokeRole="), Role)) return;
            FParse::Value(FCommandLine::Get(), TEXT("LxMenuSavePrefix="), Prefix);
            if ((Role != TEXT("Host") && Role != TEXT("Guest")) || !Prefix.StartsWith(TEXT("LxLANSmoke_"))
                || !FParse::Param(FCommandLine::Get(), TEXT("LxMenuIgnoreLegacy"))) { Role.Reset(); return; }
            bLootSmoke = FParse::Param(FCommandLine::Get(), TEXT("LxLootSmoke"));
            bFriendSmoke = FParse::Param(FCommandLine::Get(), TEXT("LxFriendSmoke"));
            bLootReload = bLootSmoke && FParse::Param(FCommandLine::Get(), TEXT("LxLootSmokeReload"));
            if (bLootSmoke && !LootSmoke.Initialize()) return;
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FRun::Tick), bLootSmoke ? .02f : .50f);
        }
    };
    /** 由游戏模块在命令行就绪后启动验收，避免独立程序在全局静态初始化时读取命令行。 */
    void Initialize()
    {
        static FRun Run;
    }
}
#endif
