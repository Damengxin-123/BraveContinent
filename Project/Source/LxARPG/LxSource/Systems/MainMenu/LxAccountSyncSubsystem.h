#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LxAccountSyncSubsystem.generated.h"

class ULxGameSaveData;
struct FLxWorldTimeSaveData;
class FJsonObject;
struct FLxItemQuote;

/** 登录提示和存档下载状态变化。 */
DECLARE_MULTICAST_DELEGATE(FLxAccountLoginChanged);

/** 好友列表中的账号、邀请和可加入地图。 */
USTRUCT(BlueprintType, DisplayName="好友信息")
struct FLxAccountFriend
{
	GENERATED_BODY()

	/** 好友账号标识。 */
	UPROPERTY(BlueprintReadOnly, Category="好友", DisplayName="好友账号ID")
	FString ID;
	/** 登录账号名。 */
	UPROPERTY(BlueprintReadOnly, Category="好友", DisplayName="好友账号名")
	FString Name;
	/** 账号服务返回的好友关系。 */
	UPROPERTY(BlueprintReadOnly, Category="好友", DisplayName="好友关系")
	FString State;
	/** 已开放的地图名称，未开放时为空。 */
	UPROPERTY(BlueprintReadOnly, Category="好友", DisplayName="开放地图")
	FString Map;
	/** 最近的心跳是否显示好友在线。 */
	UPROPERTY(BlueprintReadOnly, Category="好友", DisplayName="好友在线")
	bool bOnline = false;
	/** 房主允许好友发现的游戏端点。 */
	FString Endpoint;
};

/** 会话令牌只保存在本次游戏进程中，上传始终以服务器已读版本为准。 */
UCLASS(DisplayName="账号登录与角色同步")
class LXARPG_API ULxAccountSyncSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** 根据游戏设置决定是否先通过账号服务读取个人角色档。 */
	static bool IsLoginRequired();
	/** 启动随游戏实例运行的在线心跳。 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	/** 释放退出游戏时仍未完成的账号请求。 */
	virtual void Deinitialize() override;

	/** 向账号服务提交登录，成功响应同时包含角色快照。 */
	UFUNCTION(BlueprintCallable, Category="登录", DisplayName="登录账号")
	void Login(const FString& Username, const FString& Password);
	/** 开发版本连接本机服务时开放一键测试登录。 */
	bool IsTestLoginAvailable() const;
	/** 使用本机预置测试账号走正常登录和建档流程。 */
	void LoginForTesting();
	/** 是否已有本次会话的服务器角色快照。 */
	UFUNCTION(BlueprintPure, Category="登录", DisplayName="登录已完成")
	bool IsLoggedIn() const { return !Token.IsEmpty(); }
	/** 是否正在等待登录请求返回。 */
	UFUNCTION(BlueprintPure, Category="登录", DisplayName="正在登录")
	bool IsLoggingIn() const { return PendingLogin.IsValid(); }
	/** 获取当前登录提示文本。 */
	UFUNCTION(BlueprintPure, Category="登录", DisplayName="获取登录提示")
	FText GetLoginStatus() const { return LoginStatus; }
	/** 获取用于隔离本地缓存的稳定账号标识。 */
	const FString& GetAccountID() const { return AccountID; }
	/** 获取登录时返回的版本化角色归档。 */
	const FString& GetDownloadedArchive() const { return DownloadedArchive; }
	/** 服务器尚未保存过角色的账号使用新角色初始化流程。 */
	bool IsNewAccount() const { return Revision == TEXT("\"0\""); }
	/** 本机导入失败后保留错误提示并恢复登录入口。 */
	void RejectArchive(const FString& Reason);
	/** 等待服务器确认上传，成功之后才能提交角色索引或退出。 */
	bool UploadCharacterArchive(const FString& Json, FString& OutError);
	/** 让当前角色保存同时提交房主地图的仓库和下线位置。 */
	bool PrepareHostWorldSave(const FGuid& WorldID, const FGuid& CharacterID, const ULxGameSaveData* Data);
	/** 结束本轮同步，随后单独保存角色时不会带入旧地图。 */
	void ClearHostWorldSave();
	/** 进入房主地图时恢复该账号该地图最后一次完整环境快照。 */
	bool OpenWorldEnvironment(const FGuid& WorldID, ULxGameSaveData& Data);
	/** 以本次冻结的环境状态提交保存，可选择等待最终确认。 */
	bool SubmitWorldEnvironment(const FGuid& WorldID, const FLxWorldTimeSaveData& Time, bool bFinal);
	/** 提交房主世界的掉落规则，异步返回本次抽中的项目。 */
	bool RequestWorldReward(const FString& Kind, const FString& Event, const TSharedRef<FJsonObject>& Rules,
		TFunction<void(bool, TArray<FLxItemQuote>)> Complete);

	/** 客户端通过账号 HTTPS 接口申请一次性进场票据。 */
	FHttpRequestPtr CreateDedicatedTicketRequest() const;
	/** 校验票据或内部会话的编码。 */
	static bool IsDedicatedCredential(const FString& Value);
	/** 最近的 30.00 秒内是否收到登录服务心跳确认。 */
	UFUNCTION(BlueprintPure, Category="登录", DisplayName="账号服务在线")
	bool IsAccountOnline() const { return bOnline; }

	/** 登录提示变化交给登录控件呈现。 */
	FLxAccountLoginChanged OnLoginChanged;

	/** 读取好友、邀请和可加入的地图。 */
	UFUNCTION(BlueprintCallable, Category="联机|好友", DisplayName="刷新好友列表")
	void RefreshFriends();
	/** 输入账号名发送好友邀请。 */
	UFUNCTION(BlueprintCallable, Category="联机|好友", DisplayName="邀请好友")
	void AddFriend(const FString& Name);
	/** 接受已收到的邀请。 */
	UFUNCTION(BlueprintCallable, Category="联机|好友", DisplayName="接受好友邀请")
	void AcceptFriend(const FString& ID);
	/** 移除好友或撤回邀请。 */
	UFUNCTION(BlueprintCallable, Category="联机|好友", DisplayName="移除好友")
	void RemoveFriend(const FString& ID);
	/** 当前好友及邀请缓存。 */
	UFUNCTION(BlueprintPure, Category="联机|好友", DisplayName="获取好友列表")
	const TArray<FLxAccountFriend>& GetFriends() const { return Friends; }
	/** 好友操作的错误或完成提示。 */
	const FString& GetFriendStatus() const { return FriendStatus; }
	/** 开放状态变化后立即更新下次心跳。 */
	void UpdateFriendPresence();
	/** 好友列表及操作结果变化。 */
	FLxAccountLoginChanged OnFriendsChanged;

private:
	/** 通过原登录会话提交一个好友操作。 */
	void ChangeFriend(const FString& Action, const FString& Key, const FString& Value);
	/** 创建沿用登录会话的好友 HTTP 请求。 */
	FHttpRequestPtr CreateFriendRequest(const FString& Path, const FString& Verb) const;
	/** 当前好友及邀请缓存。 */
	TArray<FLxAccountFriend> Friends;
	/** 显示好友服务操作结果。 */
	FString FriendStatus;
	/** 避免同时刷新，以及好友变更后丢失刷新。 */
	bool bReadingFriends = false;
	bool bReadFriendsAgain = false;
	/** 避免同时提交多个好友编辑。 */
	bool bChangingFriend = false;
	/** 只在本轮同步地图时存在的服务器查询快照。 */
	TSharedPtr<FJsonObject> HostWorldSave;
	/** 当前同步的房主地图。 */
	FGuid EnvironmentWorld;
	/** 本次进入地图生成的写入标识。 */
	FString EnvironmentWriter;
	/** 打开地图时读到的服务端版本。 */
	FString EnvironmentRevision;
	/** 同一地图会话中随提交递增的序号。 */
	int32 EnvironmentSequence = 0;
	/** 下次采集环境快照的实际秒数。 */
	double NextEnvironmentAt = 0.00;
	/** 已编码、在后续帧交给 HTTP 线程的独立快照。 */
	FHttpRequestPtr QueuedEnvironment;
	/** 创建房主地图的环境快照请求。 */
	FHttpRequestPtr EnvironmentRequest(const FGuid& WorldID, const FString& Verb) const;
	/** 分开执行周期采集和网络提交。 */
	void TickEnvironment();
	/** 处理登录结果并解析账号身份和快照版本。 */
	void HandleLoginComplete(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
	/** 推进在线心跳，网络请求保持异步。 */
	bool TickHeartbeat(float DeltaSeconds);
	/** 刷新最近成功心跳并通知界面。 */
	void HandleHeartbeat(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnected);
	/** 游戏实例心跳计时器。 */
	FTSTicker::FDelegateHandle HeartbeatTicker;
	/** 当前唯一在途的心跳请求。 */
	FHttpRequestPtr HeartbeatRequest;
	/** 下一次发送和最近确认的单调时钟秒数。 */
	double NextHeartbeatAt = 0.00;
	double LastHeartbeatAt = 0.00;
	/** 登录服务确认的在线状态。 */
	bool bOnline = false;
	/** 登录时发送的异步请求。 */
	FHttpRequestPtr PendingLogin;
	/** 本次账号的短期访问令牌。 */
	FString Token;
	/** 服务签发的稳定账号标识。 */
	FString AccountID;
	/** 服务器确认的最近角色快照版本。 */
	FString Revision;
	/** 登录响应中的角色档案内容。 */
	FString DownloadedArchive;
	/** 当前登录界面提示。 */
	FText LoginStatus;
};
