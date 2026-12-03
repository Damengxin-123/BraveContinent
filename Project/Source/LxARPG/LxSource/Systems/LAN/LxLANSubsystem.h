#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LxLANSubsystem.generated.h"

class ULxLANPanelWidget;
class ALxPlayerController;

/** 局域网内可直接点击加入的主机摘要，网络地址留在子系统内部。 */
USTRUCT(BlueprintType, DisplayName="局域网主机")
struct LXARPG_API FLxLANHost
{
    GENERATED_BODY()
    /** 本次发现结果的稳定会话标识。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|主机", DisplayName="主机标识")
    FString ID;
    /** 主机设置的房间名称。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|主机", DisplayName="房间名称")
    FString Name;
    /** 当前地图的中文存档名称。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|主机", DisplayName="地图存档")
    FString World;
    /** 已经进入或正在加入的玩家数量。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|主机", DisplayName="当前人数")
    int32 Players = 0;
    /** 包含主机在内的房间容量。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|主机", DisplayName="人数上限")
    int32 Capacity = 4;
};

/** 主机玩家管理条目，只公布本连接身份及保存状态。 */
USTRUCT(BlueprintType, DisplayName="联机玩家")
struct LXARPG_API FLxLANPlayer
{
    GENERATED_BODY()
    /** 连接角色的稳定档案身份，踢人操作不使用数组索引。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|玩家", DisplayName="角色标识")
    FGuid ID;
    /** 该连接选择的角色昵称。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|玩家", DisplayName="角色名称")
    FString Name;
    /** 最终存档正在确认时禁用重复踢出。 */
    UPROPERTY(BlueprintReadOnly, Category="联机|玩家", DisplayName="正在保存离开")
    bool bLeaving = false;
};

/** 局域网状态变化统一通知蓝图界面基类。 */
DECLARE_MULTICAST_DELEGATE(FLxLANChanged);

/** 管理局域网主机发现、会话生命周期及经过存档确认的退出。 */
UCLASS(DisplayName="局域网联机流程")
class LXARPG_API ULxLANSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
	/** 仅在完成迁移配置并显式启用后建立运行实例。 */
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

    /** 注册引擎网络错误与轻量真实时间轮询。 */
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    /** 清理会话、回调及界面。 */
    virtual void Deinitialize() override;
    /** 通知局域网窗口刷新可见数据。 */
    FLxLANChanged OnChanged;
    /** 打开由蓝图提供布局的局域网窗口。 */
    UFUNCTION(BlueprintCallable, Category="联机|界面", DisplayName="打开局域网窗口")
    void OpenPanel(APlayerController* Owner);
    /** 恢复窗口打开前的焦点和输入。 */
    UFUNCTION(BlueprintCallable, Category="联机|界面", DisplayName="关闭局域网窗口")
    void ClosePanel();
    /** 广播发现同一局域网内已开放且协议相同的主机。 */
    UFUNCTION(BlueprintCallable, Category="联机|主机", DisplayName="刷新局域网主机")
    void RefreshHosts();
    /** 按发现结果标识加入，固定当前角色且不需要选择本机地图。 */
    UFUNCTION(BlueprintCallable, Category="联机|主机", DisplayName="加入局域网主机")
    void JoinHost(const FString& HostID);
    /** 使用当前角色直连已开放地图的好友。 */
    UFUNCTION(BlueprintCallable, Category="联机|好友", DisplayName="加入好友地图")
    bool JoinFriend(const FString& FriendID);
    /** 获取已开放的地图名称和实际监听端点供账号心跳使用。 */
    void GetFriendPresence(FString& OutEndpoint, FString& OutMap) const;
    /** 使用已登录账号连接本机开发专用服。 */
    UFUNCTION(BlueprintCallable, Category="联机|专用服务器", DisplayName="加入本机专用服务器")
    bool JoinLocalDedicatedServer(int32 Port);
    /** 使用配置或蓝图传入的地址连接专用服务器。 */
    UFUNCTION(BlueprintCallable, Category="联机|专用服务器", DisplayName="加入专用服务器")
    bool JoinDedicatedServer(const FString& Address);
    /** 客户端正在使用专用服角色加载流程。 */
    bool IsDedicatedSession() const { return bDedicated; }
    /** 服务器确认正式提交了该玩家的最终角色档。 */
    void ConfirmDedicatedSave() { bDedicatedSaveConfirmed = bDedicated; }
    /** 本轮连接是否收到过服务端完成保存的通知。 */
    bool HasDedicatedSaveConfirmation() const { return bDedicatedSaveConfirmed; }
    /** 检查集成账号服务及本机联调地址限制。 */
    static bool AllowsDedicatedClient(ENetMode Mode, const FString& RemoteAddress);
    /** 修改是否允许本机当前存档被加入；菜单状态下等正式进入后开放。 */
    UFUNCTION(BlueprintCallable, Category="联机|主机", DisplayName="设置开放局域网联机")
    void SetHostingEnabled(bool bEnabled);
    /** 主机选择指定访客，先回传个人数据再结束连接。 */
    UFUNCTION(BlueprintCallable, Category="联机|玩家", DisplayName="保存并踢出玩家")
    void KickPlayer(const FGuid& CharacterID);
    /** 正常离开远端主机，完成个人存档保存后返回菜单或退出。 */
    UFUNCTION(BlueprintCallable, Category="联机|连接", DisplayName="保存并离开主机")
    void RequestLeave(bool bQuit = false);
    /** 主机关闭房间，待所有访客存档确认后执行指定后续操作。 */
    bool BeginHostExit(bool bReturnToMenu, bool bQuit);
    /** 获得只包含可加入主机的当前快照。 */
    const TArray<FLxLANHost>& GetHosts() const { return Hosts; }
    /** 获取当前主机的访客列表，主机自己不显示踢出按钮。 */
    TArray<FLxLANPlayer> GetPlayers() const;
    /** 向界面提供当前操作提示。 */
    FString GetStatus() const { return Status; }
    /** 当前是否真正监听并发布房间。 */
    bool IsHosting() const { return bHosting; }
    /** 当前是否允许新连接，关闭房间期间拒绝后来者。 */
    bool IsAcceptingPlayers() const { return bHosting && !bClosingHost; }
    /** 是否为已发起连接、游玩或离开中的远端会话。 */
    bool IsRemoteSession() const { return bRemote; }
    /** 客户端是否正在保存离开。 */
    bool IsLeaving() const { return bLeaving; }
    /** 当前主机发现是否仍在进行。 */
    bool IsSearching() const { return bSearching; }
    /** 暂停快捷键优先交给最上层的联机窗口。 */
    bool IsPanelOpen() const { return Panel != nullptr; }
    /** 是否已经设置开放本机存档。 */
    bool IsHostingEnabled() const { return bHostingRequested; }
    /** 连接或保存中屏蔽重复按钮操作。 */
    bool IsBusy() const { return bJoining || bLeaving || bClosingHost || bCreating; }
    /** 正式本地游戏进入后按设置启动房间。 */
    void OnLocalGameplayReady();
    /** 客户端角色恢复并被控制后结束连接遮罩。 */
    void OnRemoteGameplayReady();
    /** 主动离开或被主机移出时进入最终保存等待状态。 */
    void OnRemoteDepartureStarted();
    /** 连接组件提供当前状态，不记录或输出角色存档内容。 */
    void SetStatus(const FString& Message);
    /** 已保存最终快照或连接失败后，重新打开本机总关卡菜单。 */
    void ReturnToLocalMenu(const FString& Message);
    /** 个别客户端保存失败时取消整次关闭房间，保留连接供重试。 */
    void CancelHostExit(const FString& Message);
private:
    /** 使用按世界隔离的空在线子系统，支持编辑器多实例。 */
    IOnlineSessionPtr Sessions() const;
    /** 安装唯一的一组会话回调。 */
    bool BindSessions();
    /** 在当前正式世界开启监听，再创建局域网广播会话。 */
    void StartHosting();
    /** 所有访客离开后关闭会话和监听。 */
    void FinishHostExit();
    /** 更新人数和房间可加入状态。 */
    void UpdateAdvertisement();
    /** 只处理自己游戏实例的连接失败。 */
    void HandleNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
    /** 处理目标关卡旅行失败并恢复本机菜单。 */
    void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
    /** 完成会话创建，失败时关闭刚刚开启的监听。 */
    void HandleCreated(FName Name, bool bSuccess);
    /** 构建不含地址的主机摘要并去重。 */
    void HandleFound(bool bSuccess);
    /** 会话加入成功后执行客户端旅行。 */
    void HandleJoined(FName Name, EOnJoinSessionCompleteResult::Type Result);
    /** 在真实时钟上刷新列表、检查连接超时及关闭完成条件。 */
    bool Tick(float DeltaTime);
    /** 当前可连接的主机摘要。 */
    TArray<FLxLANHost> Hosts;
    /** 发现结果保留在内部，不向界面暴露地址。 */
    TSharedPtr<FOnlineSessionSearch> Search;
    /** 保留最近一次成功发现的完整连接结果，后台刷新期间仍可点击加入。 */
    TMap<FString, FOnlineSessionSearchResult> DiscoveredSessions;
    /** 房间列表窗口，仅在本地存在。 */
    UPROPERTY(Transient, VisibleInstanceOnly, Category="联机|界面", DisplayName="局域网窗口")
    TObjectPtr<ULxLANPanelWidget> Panel;
    /** 打开窗口前的焦点，用于关闭后的恢复。 */
    TWeakPtr<SWidget> PreviousFocus;
    /** 打开窗口前的鼠标显示状态。 */
    bool bPreviousCursor = false;
    /** 回调所属会话接口，避免跨世界清理错误对象。 */
    IOnlineSessionPtr BoundSessions;
    /** 创建房间回调句柄。 */
    FDelegateHandle CreatedHandle;
    /** 发现房间回调句柄。 */
    FDelegateHandle FoundHandle;
    /** 加入房间回调句柄。 */
    FDelegateHandle JoinedHandle;
    /** 真实时间轮询句柄。 */
    FTSTicker::FDelegateHandle TickHandle;
    /** 主机发现或关闭的界面提示。 */
    FString Status;
    /** 是否设置为本机世界开放联机。 */
    bool bHostingRequested = false;
    /** 当前是否已经发布房间。 */
    bool bHosting = false;
    /** 创建会话过程中禁止重入。 */
    bool bCreating = false;
    /** 主机正在逐个完成访客的最终保存。 */
    bool bClosingHost = false;
    /** 客户端目前是否使用远端世界。 */
    bool bRemote = false;
    /** 是否正在发现局域网主机。 */
    bool bSearching = false;
    /** 是否正在旅行或上传选中角色。 */
    bool bJoining = false;
    /** 本机专用服连接与原有房主连接分别初始化角色。 */
    bool bDedicated = false;
    /** 只在收到保存完成通知时更新，供离场结果查询。 */
    bool bDedicatedSaveConfirmed = false;
    /** 是否正在等待最终个人快照。 */
    bool bLeaving = false;
    /** 最终确认后是否退出整个游戏。 */
    bool bQuitAfterLeave = false;
    /** 主机关房后是否返回菜单。 */
    bool bMenuAfterHostExit = false;
    /** 主机关房后是否退出游戏。 */
    bool bQuitAfterHostExit = false;
    /** 本次加入开始的单调时钟秒数。 */
    double JoinStartedAt = 0.00;
    /** 最近一次自动刷新主机的秒数。 */
    double LastSearchAt = 0.00;
    /** 最近一次更新房间人数的秒数。 */
    double LastRosterAt = 0.00;
};
