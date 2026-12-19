#include "LxLANPlayerComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Systems/DedicatedAccounts/LxDedicatedAccounts.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "Interfaces/IHttpResponse.h"
#include "JsonObjectConverter.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "Engine/NetDriver.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "UObject/StrongObjectPtr.h"
#include "LxLANSubsystem.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterPresentation.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveManager.h"

ULxLANPlayerComponent::ULxLANPlayerComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.10f;
}

ALxPlayerController* ULxLANPlayerComponent::Controller() const
{
    return Cast<ALxPlayerController>(GetOwner());
}

void ULxLANPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ULxLANPlayerComponent, ReplicatedWorldTime, COND_OwnerOnly);
}

void ULxLANPlayerComponent::OnRep_WorldTime()
{
    if (auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
        if (auto* Info = Global->GetWorldInfoManager()) Info->ApplyNetworkTime(ReplicatedWorldTime);
}

void ULxLANPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (DedicatedRequest && !bUploaded)
    {
        DedicatedRequest->OnProcessRequestComplete().Unbind();
        DedicatedRequest->CancelRequest();
        DedicatedRequest.Reset();
    }
    if (GetOwner() && GetOwner()->HasAuthority() && IsValid(DepartingPawn)) DepartingPawn->Destroy();
    DepartingPawn = nullptr;
    Super::EndPlay(EndPlayReason);
}

void ULxLANPlayerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* PC = Controller();
    auto* GI = PC ? PC->GetGameInstance() : nullptr;
    auto* LAN = GI ? GI->GetSubsystem<ULxLANSubsystem>() : nullptr;
    auto* Menu = GI ? GI->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
    if (!PC || !LAN || !Menu) return;
    const double Now = FPlatformTime::Seconds();
    if (PC->GetNetMode() == NM_Client && PC->IsLocalController() && LAN->IsRemoteSession())
    {
        // PendingNetGame 会让旧菜单世界提前报告 NM_Client；必须等服务器创建的控制器真正绑定连接。
        const auto* Driver = GetWorld()->GetNetDriver();
        if (PC->HasAuthority() || !Driver || !Driver->ServerConnection
            || Driver->ServerConnection->PlayerController != PC || PC->GetNetConnection() != Driver->ServerConnection) return;
        if (!bUploadStarted)
        {
            const auto* Record = Menu->GetSessionRecord();
            if (!Record || (!LAN->IsDedicatedSession() && !LxLANTransfer::Encode(*Record, Outgoing)))
            { LAN->ReturnToLocalMenu(TEXT("所选角色无法读取，原角色存档已保留。")); return; }
            InitialShortcuts = Record->ShortcutSlots;
            bUploadStarted = true; OutgoingID = FGuid::NewGuid(); TransferAt = Now;
            if (LAN->IsDedicatedSession())
            {
                const auto* Account = GI->GetSubsystem<ULxAccountSyncSubsystem>();
                if (!Account || !Account->IsLoggedIn())
                { LAN->ReturnToLocalMenu(TEXT("账号未登录，无法加入专用服务器。")); return; }
                DedicatedRequest = Account->CreateDedicatedTicketRequest();
                if (!DedicatedRequest) { LAN->ReturnToLocalMenu(TEXT("登录服务配置无效。")); return; }
                DedicatedRequest->OnProcessRequestComplete().BindUObject(this, &ThisClass::OnDedicatedTicketIssued, Record->CharacterIndex);
                const FHttpRequestPtr Request = DedicatedRequest;
                if (!Request->ProcessRequest()) OnDedicatedTicketIssued(Request, nullptr, false, Record->CharacterIndex);
                return;
            }
            LAN->OpenPanel(PC);
            const auto* Profile = Menu->GetSelectedCharacter();
            UE_LOG(LogTemp, Display, TEXT("局域网角色：正式客户端开始上传，角色=%s"), *Record->CharacterIndex.ToString());
            ServerBeginUpload(OutgoingID, Outgoing.Num(), FCrc::MemCrc32(Outgoing.GetData(), Outgoing.Num()), Profile ? Profile->Name : TEXT("旅人"));
        }
        if (APawn* Pawn = PC->GetPawn())
        {
            if (auto* Save = Pawn->FindComponentByClass<ULxCharacterSaveComponent>())
            {
                if (!bClientReady)
                {
                    // 内容对象可能晚于Pawn到达，短暂等待快捷栏来源，期间不开放游戏输入。
                    if (Save->RestoreLANShortcuts(InitialShortcuts) || Now - TransferAt > 10.00)
                    { bClientReady = true; LAN->OnRemoteGameplayReady(); }
                }
                if (bClientReady) Save->CaptureLANShortcuts(InitialShortcuts);
            }
        }
        return;
    }
    const bool bDedicated = PC->GetNetMode() == NM_DedicatedServer;
    if (!PC->HasAuthority() || (!bDedicated && !LAN->IsHosting()) || PC->IsLocalController()) return;
    if (Now - LastTimeSyncAt >= 0.50)
    {
        if (auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
            if (auto* Info = Global->GetWorldInfoManager())
            {
                ReplicatedWorldTime = Info->CaptureNetworkTime();
                LastTimeSyncAt = Now;
                PC->ForceNetUpdate();
            }
    }
    if (bDedicated)
    {
        if (bUploaded && !bDeparting) TickDedicatedHeartbeat(Now);
        if (!bDedicatedWorkPending && bDepartureQueued)
        {
            bDepartureQueued = false;
            if (!BeginDeparture(DepartureReason)) CancelDeparture(TEXT("无法完成专用服角色保存，请重试。"));
        }
        if (!bDedicatedWorkPending && !bDeparting && bUploaded && PC->GetPawn() && Now - LastSnapshotAt >= 30.00)
        {
            LastSnapshotAt = Now;
            SaveDedicatedCharacter(false);
        }
        return;
    }
    if ((Incoming.ID.IsValid() || OutgoingID.IsValid()) && Now - TransferAt > 30.00)
    {
        Incoming.Reset(); Outgoing.Reset(); OutgoingID.Invalidate();
        if (bDeparting) CancelDeparture(TEXT("角色保存确认超时，已保留连接，请检查客户端后重试。"));
        else if (!bUploaded) RejectJoin(TEXT("角色上传超时，请重新连接。"));
        else LAN->SetStatus(TEXT("一位访客的定期存档同步超时，将自动重试。"));
    }
    if (bFinalConfirmed)
    {
        // 最终通知是可靠消息；客户端通常会立即旅行，备用清理仅发生在已确认落盘之后。
        if (Now - TransferAt > 5.00)
            if (auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>(); Mode && Mode->GameSession)
                Mode->GameSession->KickPlayer(PC, FText::FromString(DepartureReason));
        return;
    }
    if (bDepartureQueued && !OutgoingID.IsValid())
    {
        bDepartureQueued = false;
        if (!BeginDeparture(DepartureReason)) CancelDeparture(TEXT("无法保存角色，已取消断开，请重试。"));
        return;
    }
    if (bUploaded && PC->GetPawn() && !bDeparting && !OutgoingID.IsValid() && Now - LastSnapshotAt >= 30.00)
    { LastSnapshotAt = Now; SendSnapshot(false); }
}

void ULxLANPlayerComponent::OnDedicatedTicketIssued(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected, FGuid CharacterID)
{
    if (Request != DedicatedRequest) return;
    DedicatedRequest.Reset();
    if (bConnected && Response && Response->GetResponseCode() == 200
        && ULxAccountSyncSubsystem::IsDedicatedCredential(Response->GetContentAsString()))
    {
        ServerLoadDedicatedCharacter(Response->GetContentAsString(), CharacterID);
        return;
    }
    if (auto* PC = Controller())
        if (auto* LAN = PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>())
            LAN->ReturnToLocalMenu(TEXT("无法取得进场许可，请检查登录服务或等待上一场保存完成。"));
}

void ULxLANPlayerComponent::TickDedicatedHeartbeat(double Now)
{
    if (bDedicatedHeartbeatPending || Now - LastDedicatedHeartbeatAt < 10.00) return;
    LastDedicatedHeartbeatAt = Now;
    const TWeakObjectPtr<ULxLANPlayerComponent> Weak(this);
    const auto Complete = [Weak](FLxAccountReply&& Reply)
    {
        auto* Self = Weak.Get();
        if (!Self || Self->bDedicatedDisconnecting) return;
        Self->bDedicatedHeartbeatPending = false;
        if (Reply.Code == 204) { Self->MissedDedicatedHeartbeats = 0; return; }
        if (++Self->MissedDedicatedHeartbeats >= 3 && !Self->bDeparting)
            if (auto* PC = Self->Controller(); PC && Self->GetWorld())
                if (auto* Mode = Self->GetWorld()->GetAuthGameMode<ALxARPGGameMode>(); Mode && Mode->GameSession)
                    Mode->GameSession->KickPlayer(PC, FText::FromString(TEXT("账号服务心跳超时，角色已离线。")));
    };
    bDedicatedHeartbeatPending = LxDedicatedAccounts::Renew(DedicatedSession, Complete);
    if (!bDedicatedHeartbeatPending) Complete(FLxAccountReply{503});
}

void ULxLANPlayerComponent::ServerLoadDedicatedCharacter_Implementation(const FString& Ticket, const FGuid& CharacterID)
{
    auto* PC = Controller();
    UNetConnection* Connection = PC ? PC->GetNetConnection() : nullptr;
    if (!Connection || !ULxLANSubsystem::AllowsDedicatedClient(PC->GetNetMode(), Connection->LowLevelGetRemoteAddress(true)))
        return;
    if (bDedicatedJoinRequested || bUploaded || !CharacterID.IsValid() || !ULxAccountSyncSubsystem::IsDedicatedCredential(Ticket)) return;
    bDedicatedJoinRequested = true;
    const TWeakObjectPtr<ULxLANPlayerComponent> Weak(this);
    bDedicatedWorkPending = LxDedicatedAccounts::Redeem(Ticket, [Weak, CharacterID](FLxAccountReply&& Reply)
    {
        if (auto* Self = Weak.Get(); Self && !Self->bDedicatedDisconnecting)
            Self->OnDedicatedArchiveLoaded(MoveTemp(Reply), CharacterID);
        else LxDedicatedAccounts::Release(MoveTemp(Reply.Session));
    });
    if (!bDedicatedWorkPending) RejectJoin(TEXT("专用服账号模块暂不可用，请稍候重试。"));
}

void ULxLANPlayerComponent::OnDedicatedArchiveLoaded(FLxAccountReply&& Reply, FGuid CharacterID)
{
    bDedicatedWorkPending = false;
    DedicatedSession = MoveTemp(Reply.Session);
    auto* PC = Controller();
    auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ALxARPGGameMode>() : nullptr;
    if (!PC || !Mode || Reply.Code != 200 || Reply.Archive.IsEmpty() || Reply.Archive.Num() > 8 * 1024 * 1024
        || !ULxAccountSyncSubsystem::IsDedicatedCredential(DedicatedSession))
    { RejectJoin(TEXT("无法从账号模块读取角色档，请重新登录。")); return; }
    const FUTF8ToTCHAR ArchiveText(reinterpret_cast<const ANSICHAR*>(Reply.Archive.GetData()), Reply.Archive.Num());
    if (!FJsonObjectConverter::JsonObjectStringToUStruct(FString(ArchiveText.Length(), ArchiveText.Get()), &DedicatedArchive, 0, CPF_Transient)
        || DedicatedArchive.Version != 1)
    { RejectJoin(TEXT("角色档格式无效，请重新登录。")); return; }
    DedicatedRevision = Reply.Revision;
    DedicatedAccount = MoveTemp(Reply.Account);
    const auto* Entry = DedicatedArchive.Characters.FindByPredicate([CharacterID](const FLxAccountCharacterRecord& Candidate)
        { return Candidate.ID == CharacterID && Candidate.Record.CharacterIndex == CharacterID; });
    FString Error;
    TArray<uint8> ValidatedBytes;
    if (!Entry || DedicatedRevision < 0 || DedicatedAccount.IsEmpty()
        || !LxLANTransfer::Encode(Entry->Record, ValidatedBytes)
        || !LxLANTransfer::Decode(ValidatedBytes, UploadedRecord, Error))
    { RejectJoin(TEXT("账号内所选角色不存在，或角色存档无法恢复。")); return; }

    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* Other = It->Get();
        const auto* OtherConnection = Other && Other != PC ? Other->FindComponentByClass<ULxLANPlayerComponent>() : nullptr;
        if (OtherConnection && OtherConnection->bUploaded && OtherConnection->DedicatedAccount == DedicatedAccount)
        { RejectJoin(TEXT("这个账号已经在专用服务器中。")); return; }
    }
    if (!PC->SetSessionCharacterIdentity(UploadedRecord.CharacterIndex, UploadedRecord.CharacterConfigID))
    { RejectJoin(TEXT("无法绑定专用服务器角色。")); return; }

    PlayerName = Entry->Name.Left(32);
    DedicatedLogoutLocation = Entry->DedicatedLocation;
    bUploaded = true;
    LastSnapshotAt = FPlatformTime::Seconds();
    Mode->RestartPlayer(PC);
    if (PC->GetPawn()) UE_LOG(LogTemp, Display, TEXT("LX_DEDICATED_JOIN %s"), *CharacterID.ToString());
}

bool ULxLANPlayerComponent::SaveDedicatedCharacter(bool bFinal, bool bDisconnect)
{
    auto* PC = Controller();
    APawn* Pawn = DepartingPawn.Get();
    if (!Pawn && PC) Pawn = PC->GetPawn();
    auto* Save = Pawn ? Pawn->FindComponentByClass<ULxCharacterSaveComponent>() : nullptr;
    if (!PC || !bUploaded || bDedicatedWorkPending || !Save) return false;

    TStrongObjectPtr<ULxGameSaveData> Data(NewObject<ULxGameSaveData>());
    if (!Save->CaptureSaveData(Data.Get())) return false;
    const auto* Record = Data->Players.Find(Save->GetSaveID());
    auto* Entry = DedicatedArchive.Characters.FindByPredicate([PC](const FLxAccountCharacterRecord& Candidate)
        { return Candidate.ID == PC->GetSessionCharacterIndex(); });
    if (!Entry || !Record || Record->CharacterIndex != Entry->ID) return false;

    Entry->Record = *Record;
    Entry->Record.ShortcutSlots = UploadedRecord.ShortcutSlots;
    Entry->Record.ClearLegacyLocation();
    const auto* Rest = Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    const FTransform Transform = Rest ? Rest->GetStandingTransformForSave() : Pawn->GetActorTransform();
    if (!Entry->DedicatedLocation.Capture(Transform, LxCharacterPresentation::GetLevelPath(GetWorld()))) return false;
    FString Json;
    if (!FJsonObjectConverter::UStructToJsonObjectString(DedicatedArchive, Json, 0, CPF_Transient, 0, nullptr, false)) return false;
    const TWeakObjectPtr<ULxLANPlayerComponent> Weak(this);
    const FString Session = DedicatedSession;
    bDedicatedWorkPending = LxDedicatedAccounts::Save(Session, DedicatedRevision, MoveTemp(Json), bFinal || bDisconnect,
        [Weak, Session, bFinal, bDisconnect](FLxAccountReply&& Reply)
        {
            if (auto* Self = Weak.Get(); Self && !Self->bDedicatedDisconnecting && !bDisconnect)
            {
                Self->OnDedicatedArchiveSaved(Reply, bFinal);
                return;
            }
            if (Reply.Code != 200 || (!bFinal && !bDisconnect)) LxDedicatedAccounts::Release(Session);
            if (Reply.Code != 200)
                UE_LOG(LogTemp, Warning, TEXT("专用服断线存档写入失败，保留最近成功提交的版本。"));
        });
    return bDedicatedWorkPending;
}

void ULxLANPlayerComponent::OnDedicatedArchiveSaved(const FLxAccountReply& Reply, bool bFinal)
{
    bDedicatedWorkPending = false;
    if (Reply.Code != 200 || Reply.Revision < 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("专用服角色档写入失败，状态码 %d。"), Reply.Code);
        if (bFinal) CancelDeparture(TEXT("专用服无法提交角色档，连接已保留。"));
        return;
    }
    DedicatedRevision = Reply.Revision;
    UE_LOG(LogTemp, Display, TEXT("LX_DEDICATED_SAVE %s"), *UploadedRecord.CharacterIndex.ToString());
    if (bFinal)
    {
        bDedicatedFinalSaved = true;
        DedicatedSession.Reset();
        if (DepartingPawn) DepartingPawn->Destroy();
        DepartingPawn = nullptr;
        ClientFinishDeparture(DepartureReason);
    }
}

void ULxLANPlayerComponent::SaveDedicatedOnDisconnect()
{
    bDedicatedDisconnecting = true;
    if (bDedicatedFinalSaved || DedicatedSession.IsEmpty() || bDedicatedWorkPending) return;
    if (!bUploaded || !SaveDedicatedCharacter(false, true))
    {
        LxDedicatedAccounts::Release(DedicatedSession);
        if (bUploaded) UE_LOG(LogTemp, Warning, TEXT("专用服断线时未能采集角色档，保留最近成功提交的版本。"));
    }
}

void ULxLANPlayerComponent::ServerBeginUpload_Implementation(FGuid TransferID, int32 Total, uint32 CRC, const FString& Name)
{
    auto* PC = Controller();
    auto* LAN = PC ? PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr;
    if (!PC || !LAN || !LAN->IsAcceptingPlayers() || PC->IsLocalController() || PC->GetPawn() || bUploaded
        || !Incoming.Begin(TransferID, Total, CRC)) { RejectJoin(TEXT("主机当前无法接收角色，请重新选择房间。")); return; }
    PlayerName = Name.Left(32).Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT(" "));
    if (PlayerName.TrimStartAndEnd().IsEmpty()) PlayerName = TEXT("旅人");
    TransferAt = FPlatformTime::Seconds(); ClientContinueUpload(TransferID, 0);
}

void ULxLANPlayerComponent::ClientContinueUpload_Implementation(FGuid TransferID, int32 Offset)
{
    if (TransferID != OutgoingID || Offset < 0 || Offset >= Outgoing.Num()) return;
    TArray<uint8> Chunk; Chunk.Append(Outgoing.GetData() + Offset, FMath::Min(LxLANTransfer::ChunkSize, Outgoing.Num() - Offset));
    ServerUploadChunk(TransferID, Offset, Chunk);
}

void ULxLANPlayerComponent::ServerUploadChunk_Implementation(FGuid TransferID, int32 Offset, const TArray<uint8>& Chunk)
{
    if (bUploaded || !Incoming.Append(TransferID, Offset, Chunk)) { RejectJoin(TEXT("角色分块校验失败。")); return; }
    TransferAt = FPlatformTime::Seconds();
    if (Incoming.Bytes.Num() < Incoming.Total) { ClientContinueUpload(TransferID, Incoming.Bytes.Num()); return; }
    FString Error;
    auto* PC = Controller();
    auto* LAN = PC ? PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr;
    if (!Incoming.IsComplete() || !LxLANTransfer::Decode(Incoming.Bytes, UploadedRecord, Error) || !PC
        || !LAN || !LAN->IsAcceptingPlayers())
    { Incoming.Reset(); RejectJoin(Error.IsEmpty() ? TEXT("角色数据无效或主机已关闭加入。") : Error); return; }
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (const auto* Other = Cast<ALxPlayerController>(It->Get()); Other && Other != PC
            && Other->GetSessionCharacterIndex() == UploadedRecord.CharacterIndex)
        {
            Incoming.Reset();
            RejectJoin(TEXT("同一角色存档已在房间中使用，请选择或新建另一个角色；双进程测试请使用独立存档目录。"));
            return;
        }
    if (!PC->SetSessionCharacterIdentity(UploadedRecord.CharacterIndex, UploadedRecord.CharacterConfigID))
    { Incoming.Reset(); RejectJoin(TEXT("角色身份无法绑定，请重新选择角色。")); return; }
    Incoming.Reset(); bUploaded = true; LastSnapshotAt = FPlatformTime::Seconds() - 28.00;
    if (auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>()) Mode->RestartPlayer(PC);
    LAN->SetStatus(PlayerName + TEXT(" 已加入。"));
}

bool ULxLANPlayerComponent::SendSnapshot(bool bFinal)
{
    auto* PC = Controller();
    APawn* Pawn = DepartingPawn.Get();
    if (!Pawn && PC) Pawn = PC->GetPawn();
    auto* Save = Pawn ? Pawn->FindComponentByClass<ULxCharacterSaveComponent>() : nullptr;
    TStrongObjectPtr<ULxGameSaveData> Data(NewObject<ULxGameSaveData>());
    if (!PC || !bUploaded || !Save || OutgoingID.IsValid() || !Save->CaptureSaveData(Data.Get())) return false;
    const auto* Record = Data->Players.Find(Save->GetSaveID());
    if (!Record || Record->CharacterIndex != PC->GetSessionCharacterIndex() || !LxLANTransfer::Encode(*Record, Outgoing)) return false;
    OutgoingID = FGuid::NewGuid(); NextOutgoingOffset = 0; bFinalSnapshot = bFinal;
    TransferAt = LastSnapshotAt = FPlatformTime::Seconds();
    ClientBeginSnapshot(OutgoingID, Outgoing.Num(), FCrc::MemCrc32(Outgoing.GetData(), Outgoing.Num()), bFinal, DepartureReason);
    return true;
}

bool ULxLANPlayerComponent::BeginDeparture(const FString& Reason)
{
    auto* PC = Controller();
    if (!PC || !PC->HasAuthority() || PC->IsLocalController() || bDeparting) return false;
    if (!bUploaded || !PC->GetPawn()) { RejectJoin(Reason); return true; }
    const bool bDedicated = PC->GetNetMode() == NM_DedicatedServer;
    // 在途定期快照完成后再采集最终数据，保持每个连接只有一份发送任务。
    if (OutgoingID.IsValid() || (bDedicated && bDedicatedWorkPending)) { bDepartureQueued = true; DepartureReason = Reason; return true; }
    auto* Global = PC->GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
    if (!bDedicated && (!Global || !Global->GetSaveManager() || !Global->GetSaveManager()->CachePlayerLocation(PC) || !Global->RequestSaveGame())) return false;
    DepartureReason = Reason; DepartingPawn = PC->GetPawn(); bDeparting = true;
    bPreviousCollision = DepartingPawn->GetActorEnableCollision();
    if (auto* Character = Cast<ACharacter>(DepartingPawn))
    {
        PreviousMovementMode = Character->GetCharacterMovement()->MovementMode;
        Character->GetCharacterMovement()->StopMovementImmediately();
        Character->GetCharacterMovement()->DisableMovement();
    }
    DepartingPawn->SetActorEnableCollision(false);
    if (!(bDedicated ? SaveDedicatedCharacter(true) : SendSnapshot(true))) { CancelDeparture(TEXT("无法采集角色，已取消断开连接。")); return false; }
    // 控制权先分离，后续服务器物品请求无法再访问角色；保存失败时可重新接管原角色。
    PC->UnPossess();
    return true;
}

void ULxLANPlayerComponent::ClientBeginSnapshot_Implementation(FGuid TransferID, int32 Total, uint32 CRC, bool bFinal, const FString& Reason)
{
    // 上传结束后释放发送缓存，与服务器回传方向相互独立。
    Outgoing.Reset(); OutgoingID.Invalidate();
    // 服务器超时后可能开启新快照，丢弃旧接收缓存才能继续重试。
    if (Incoming.ID.IsValid() && Incoming.ID != TransferID) Incoming.Reset();
    if (!Incoming.Begin(TransferID, Total, CRC)) { ServerConfirmSnapshot(TransferID, false); return; }
    bReceivingFinal = bFinal; DepartureReason = Reason;
    if (bFinal)
        if (auto* PC = Controller())
            if (auto* LAN = PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>()) LAN->OnRemoteDepartureStarted();
    if (auto* PC = Controller())
        if (APawn* Pawn = PC->GetPawn())
            if (auto* Save = Pawn->FindComponentByClass<ULxCharacterSaveComponent>()) Save->CaptureLANShortcuts(InitialShortcuts);
    ServerContinueSnapshot(TransferID, 0);
}

void ULxLANPlayerComponent::ServerContinueSnapshot_Implementation(FGuid TransferID, int32 Offset)
{
    if (TransferID != OutgoingID || Offset != NextOutgoingOffset || Offset < 0 || Offset >= Outgoing.Num()) return;
    TArray<uint8> Chunk; Chunk.Append(Outgoing.GetData() + Offset, FMath::Min(LxLANTransfer::ChunkSize, Outgoing.Num() - Offset));
    NextOutgoingOffset += Chunk.Num(); TransferAt = FPlatformTime::Seconds();
    ClientSnapshotChunk(TransferID, Offset, Chunk);
}

void ULxLANPlayerComponent::ClientSnapshotChunk_Implementation(FGuid TransferID, int32 Offset, const TArray<uint8>& Chunk)
{
    if (!Incoming.Append(TransferID, Offset, Chunk)) { Incoming.Reset(); ServerConfirmSnapshot(TransferID, false); return; }
    if (Incoming.Bytes.Num() < Incoming.Total) { ServerContinueSnapshot(TransferID, Incoming.Bytes.Num()); return; }
    FString Error; FLxCharacterSaveRecord Record;
    auto* PC = Controller();
    auto* Menu = PC ? PC->GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
    bool bSaved = Incoming.IsComplete() && LxLANTransfer::Decode(Incoming.Bytes, Record, Error);
    if (bSaved)
    {
        // 快捷栏属于本地界面偏好；游戏内容仍以服务器采集的背包、装备和进度为准。
        Record.ShortcutSlots = InitialShortcuts;
        bSaved = Menu && Menu->SaveRemoteCharacter(Record);
    }
    Incoming.Reset();
    if (auto* LAN = PC ? PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr)
        LAN->SetStatus(bSaved ? (bReceivingFinal ? TEXT("角色已保存，正在离开主机…") : TEXT("角色进度已同步保存。"))
            : TEXT("本机角色保存失败，已保留原档和连接，请检查磁盘空间后重试。"));
    ServerConfirmSnapshot(TransferID, bSaved);
}

void ULxLANPlayerComponent::ServerConfirmSnapshot_Implementation(FGuid TransferID, bool bSaved)
{
    if (TransferID != OutgoingID || NextOutgoingOffset != Outgoing.Num()) return;
    const bool bWasFinal = bFinalSnapshot;
    Outgoing.Reset(); OutgoingID.Invalidate(); bFinalSnapshot = false;
    if (bWasFinal && !bSaved) { CancelDeparture(TEXT("客户端未能保存角色，已取消断开，请重试。")); return; }
    if (bWasFinal)
    {
        bFinalConfirmed = true; TransferAt = FPlatformTime::Seconds();
        if (DepartingPawn) DepartingPawn->Destroy();
        DepartingPawn = nullptr;
        ClientFinishDeparture(DepartureReason);
    }
}

void ULxLANPlayerComponent::ServerRequestLeave_Implementation()
{
    if (!BeginDeparture(TEXT("已保存角色并离开主机。")))
        ClientConnectionMessage(TEXT("正在同步存档或主机保存失败，请稍候重试离开。"), false);
}

void ULxLANPlayerComponent::CancelDeparture(const FString& Message)
{
    bDeparting = false; bDepartureQueued = false; bFinalConfirmed = false; bFinalSnapshot = false;
    if (auto* PC = Controller())
        if (auto* LAN = PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>()) LAN->CancelHostExit(Message);
    if (auto* PC = Controller(); PC && DepartingPawn)
    {
        DepartingPawn->SetActorEnableCollision(bPreviousCollision);
        if (auto* Character = Cast<ACharacter>(DepartingPawn)) Character->GetCharacterMovement()->SetMovementMode(static_cast<EMovementMode>(PreviousMovementMode));
        PC->Possess(DepartingPawn); DepartingPawn = nullptr;
    }
    ClientConnectionMessage(Message, false);
}

void ULxLANPlayerComponent::RejectJoin(const FString& Reason)
{
    if (!DedicatedSession.IsEmpty() && Controller() && Controller()->GetNetMode() == NM_DedicatedServer)
    {
        LxDedicatedAccounts::Release(DedicatedSession);
        DedicatedSession.Reset();
        bUploaded = false;
    }
    UE_LOG(LogTemp, Warning, TEXT("局域网角色接入失败：%s"), *Reason);
    ClientConnectionMessage(Reason, true);
}

void ULxLANPlayerComponent::ClientFinishDeparture_Implementation(const FString& Reason)
{
    if (auto* PC = Controller())
        if (auto* LAN = PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>())
        {
            if (LAN->IsDedicatedSession()) LAN->ConfirmDedicatedSave();
            LAN->ReturnToLocalMenu(Reason);
        }
}

void ULxLANPlayerComponent::ClientConnectionMessage_Implementation(const FString& Message, bool bReturnToMenu)
{
    if (auto* PC = Controller())
        if (auto* LAN = PC->GetGameInstance()->GetSubsystem<ULxLANSubsystem>())
        {
            if (bReturnToMenu) LAN->ReturnToLocalMenu(Message);
            else LAN->CancelHostExit(Message);
        }
}
