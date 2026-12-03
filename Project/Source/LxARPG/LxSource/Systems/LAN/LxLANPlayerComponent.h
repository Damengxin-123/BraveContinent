#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"
#include "Components/ActorComponent.h"
#include "LxLANTransfer.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldTimeSyncState.h"
#include "LxLANPlayerComponent.generated.h"

class ALxPlayerController;
struct FLxAccountReply;

/** 每个连接独立传输角色存档；服务器收到落盘确认之后才允许结束连接。 */
UCLASS(NotBlueprintable, ClassGroup=("联机"), DisplayName="局域网角色连接组件")
class LXARPG_API ULxLANPlayerComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    /** 住宅地契完成扣除后优先提交角色快照。 */
    void ScheduleHouseSnapshot() { LastSnapshotAt = -100.00; }
    /** 开启组件复制和轻量传输轮询。 */
    ULxLANPlayerComponent();
    /** 通过拥有者连接复制主机时钟，晚加入的玩家也能取得最新状态。 */
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    /** 定时同步快照，并处理有界连接及保存超时。 */
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    /** 意外断线时清理等待最终保存的离开角色，避免解除控制后遗留无主角色。 */
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    /** 返回已校验且仅属于本连接的初始角色记录。 */
    const FLxCharacterSaveRecord* GetUploadedRecord() const { return bUploaded ? &UploadedRecord : nullptr; }
    /** 取得账号中与本次角色对应的最近下线位置。 */
    const FLxPlayerLogoutLocation& GetDedicatedLogoutLocation() const { return DedicatedLogoutLocation; }
    /** 主机玩家列表中的昵称。 */
    FString GetPlayerName() const { return PlayerName; }
    /** 踢出期间角色已从控制器分离，禁止继续执行物品及角色操作。 */
    bool IsDeparting() const { return bDeparting || bDepartureQueued; }
    /** 开始安全离开，期间采集最终角色并等待客户端真实保存。 */
    bool BeginDeparture(const FString& Reason);
    /** 恢复失败或身份不合法时返回本机菜单，保持原档不变。 */
    void RejectJoin(const FString& Reason);
    /** 断线时尽力提交尚未保存的专用服角色快照。 */
    void SaveDedicatedOnDisconnect();
    /** 拥有此连接的玩家请求保存并退出。 */
    UFUNCTION(Server, Reliable, Category="联机|连接", DisplayName="服务器请求保存离开")
    void ServerRequestLeave();
private:
    /** 收到主机时钟锚点后更新本地太阳和时间界面。 */
    UFUNCTION(Category="联机|时间", DisplayName="接收主机世界时间")
    void OnRep_WorldTime();
    /** 主机权威时间及有效流速，只复制到本连接的客户端。 */
    UPROPERTY(Transient, VisibleInstanceOnly, ReplicatedUsing=OnRep_WorldTime, Category="联机|时间", DisplayName="主机世界时钟")
    FLxWorldTimeSyncState ReplicatedWorldTime;
    /** 最近一次发布时间快照的单调时钟秒数。 */
    double LastTimeSyncAt = -1.00;
    /** 从拥有者取得项目控制器。 */
    ALxPlayerController* Controller() const;
    /** 处理现有登录服务签发的一次性进场票据。 */
    void OnDedicatedTicketIssued(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected, FGuid CharacterID);
    /** 向内部账号服务续租并在连续失败后断开角色。 */
    void TickDedicatedHeartbeat(double Now);
    /** 专用服从登录服务加载此连接所选角色。 */
    UFUNCTION(Server, Reliable, Category="联机|专用服务器", DisplayName="服务器读取已登录角色")
    void ServerLoadDedicatedCharacter(const FString& Ticket, const FGuid& CharacterID);
    /** 处理登录服务返回的权威角色档案。 */
    void OnDedicatedArchiveLoaded(FLxAccountReply&& Reply, FGuid CharacterID);
    /** 提交当前专用服角色快照，最终保存时暂停角色输入。 */
    bool SaveDedicatedCharacter(bool bFinal, bool bDisconnect = false);
    /** 处理专用服的角色写入结果。 */
    void OnDedicatedArchiveSaved(const FLxAccountReply& Reply, bool bFinal);
    /** 仅专用服持有的内部写入会话。 */
    FString DedicatedSession;
    /** 登录服务验证的账号 ID，用于避免同账号并发写入。 */
    FString DedicatedAccount;
    /** 已读取的账号归档，写回时只更新所选角色。 */
    UPROPERTY(Transient)
    FLxAccountCharacterArchive DedicatedArchive;
    /** 出生前读取的世界位置，不参与客户端修改。 */
    FLxPlayerLogoutLocation DedicatedLogoutLocation;
    /** 最近一次确认的存档版本，用于条件写入。 */
    int64 DedicatedRevision = INDEX_NONE;
    /** 客户端当前的 HTTP 入场票据请求。 */
    FHttpRequestPtr DedicatedRequest;
    /** 当前角色是否有专用服内部读取或写入任务。 */
    bool bDedicatedWorkPending = false;
    /** 连接已断开，任务完成后直接释放租约。 */
    bool bDedicatedDisconnecting = false;
    /** 本连接只允许提交一次专用服入场请求。 */
    bool bDedicatedJoinRequested = false;
    /** 确认最终存档已提交，离场时无需再次写入。 */
    bool bDedicatedFinalSaved = false;
    /** 当前唯一在途的专用服内部心跳。 */
    bool bDedicatedHeartbeatPending = false;
    /** 上次发送的专用服心跳时间，单位秒。 */
    double LastDedicatedHeartbeatAt = 0.00;
    /** 专用服连续未确认的心跳次数。 */
    int32 MissedDedicatedHeartbeats = 0;
    /** 使用确认包驱动下一块上传，不一次填充可靠消息队列。 */
    UFUNCTION(Server, Reliable, Category="联机|角色", DisplayName="服务器开始接收角色")
    void ServerBeginUpload(FGuid TransferID, int32 Total, uint32 CRC, const FString& Name);
    /** 接收客户端当前角色的下一个连续块。 */
    UFUNCTION(Server, Reliable, Category="联机|角色", DisplayName="服务器接收角色分块")
    void ServerUploadChunk(FGuid TransferID, int32 Offset, const TArray<uint8>& Chunk);
    /** 服务器确认上一个块后才请求发送下一块。 */
    UFUNCTION(Client, Reliable, Category="联机|角色", DisplayName="客户端继续上传角色")
    void ClientContinueUpload(FGuid TransferID, int32 Offset);
    /** 从当前服务器角色采集个人数据并开始回传。 */
    bool SendSnapshot(bool bFinal);
    /** 开始接收服务器个人快照，最终快照携带离开原因。 */
    UFUNCTION(Client, Reliable, Category="联机|存档", DisplayName="客户端开始接收角色快照")
    void ClientBeginSnapshot(FGuid TransferID, int32 Total, uint32 CRC, bool bFinal, const FString& Reason);
    /** 服务器按客户端确认的偏移发送一个块。 */
    UFUNCTION(Server, Reliable, Category="联机|存档", DisplayName="服务器发送角色快照分块")
    void ServerContinueSnapshot(FGuid TransferID, int32 Offset);
    /** 客户端校验并保存完整快照，不写入本机地图档。 */
    UFUNCTION(Client, Reliable, Category="联机|存档", DisplayName="客户端接收角色快照分块")
    void ClientSnapshotChunk(FGuid TransferID, int32 Offset, const TArray<uint8>& Chunk);
    /** 确认目录提交成功，网络送达本身不等同于保存成功。 */
    UFUNCTION(Server, Reliable, Category="联机|存档", DisplayName="服务器确认客户端角色已保存")
    void ServerConfirmSnapshot(FGuid TransferID, bool bSaved);
    /** 收到最终快照保存确认后，可靠通知客户端返回自己的菜单。 */
    UFUNCTION(Client, Reliable, Category="联机|连接", DisplayName="客户端完成保存离开")
    void ClientFinishDeparture(const FString& Reason);
    /** 同步错误原因，初次加入失败时回到本机菜单。 */
    UFUNCTION(Client, Reliable, Category="联机|连接", DisplayName="客户端接收联机提示")
    void ClientConnectionMessage(const FString& Message, bool bReturnToMenu);
    /** 保存失败或超时后恢复控制和碰撞，保留连接供重试。 */
    void CancelDeparture(const FString& Message);
    /** 客户端当前是否已经开始上传，避免初始化重复提交。 */
    bool bUploadStarted = false;
    /** 服务器是否已验证本连接的完整个人存档。 */
    bool bUploaded = false;
    /** 最终快照期间已锁定角色。 */
    bool bDeparting = false;
    /** 定期快照正在传输时排队最终保存，不取消用户的踢出请求。 */
    bool bDepartureQueued = false;
    /** 当前回传是否为结束连接的最终快照。 */
    bool bFinalSnapshot = false;
    /** 服务器是否已确认最终快照落盘，等待客户端完成旅行。 */
    bool bFinalConfirmed = false;
    /** 客户端当前接收是否为最终快照。 */
    bool bReceivingFinal = false;
    /** 进入客户端世界后已经完成正式界面切换。 */
    bool bClientReady = false;
    /** 已校验初始快照，按连接存储，避免同标签角色互相覆盖。 */
    UPROPERTY(Transient, VisibleInstanceOnly, Category="联机|角色", DisplayName="加入角色快照")
    FLxCharacterSaveRecord UploadedRecord;
    /** 最终保存期间持有已解除控制的角色，超时可恢复。 */
    UPROPERTY(Transient, VisibleInstanceOnly, Category="联机|角色", DisplayName="等待保存的离开角色")
    TObjectPtr<APawn> DepartingPawn;
    /** 尚未取得数据的完整回传记录，用于客户端快捷栏初始恢复。 */
    UPROPERTY(Transient, VisibleInstanceOnly, Category="联机|角色", DisplayName="待恢复快捷栏记录")
    TArray<FLxShortcutSaveRecord> InitialShortcuts;
    /** 上传和回传共用的当前发送内容，每个方向只允许一份在途快照。 */
    TArray<uint8> Outgoing;
    /** 当前发送任务身份。 */
    FGuid OutgoingID;
    /** 当前接收任务及校验信息。 */
    LxLANTransfer::FReceiver Incoming;
    /** 已确认的下一个回传偏移，防止重放包引发重复发送。 */
    int32 NextOutgoingOffset = 0;
    /** 由角色摘要提供、截断到合理长度的连接昵称。 */
    FString PlayerName;
    /** 正常离开、主机踢出或关闭房间的原因。 */
    FString DepartureReason;
    /** 当前传输最后一次前进的单调时钟秒数。 */
    double TransferAt = 0.00;
    /** 最近一次发起定期快照的秒数。 */
    double LastSnapshotAt = 0.00;
    /** 解除控制前的移动方式，用于保存失败后的恢复。 */
    uint8 PreviousMovementMode = 0;
    /** 解除控制前的碰撞开关。 */
    bool bPreviousCollision = true;
};
