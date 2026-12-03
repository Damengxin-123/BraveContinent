#pragma once

#include "CoreMinimal.h"
#include "Features/IModularFeature.h"

/** 账号工作线程返回的结果，在游戏线程交给 HTTP 或角色连接。 */
struct FLxAccountReply
{
	/** 与现有账号协议一致的状态码。 */
	int32 Code = 500;
	/** SQLite 当前角色档修订号。 */
	int64 Revision = INDEX_NONE;
	/** 已验证的账号身份。 */
	FString Account;
	/** 本次请求签发的会话或场景租约。 */
	FString Session;
	/** 保留原始 UTF-8 角色档字节。 */
	TArray<uint8> Archive;
};

/** 与游戏线程衔接的单次完成回调。 */
using FLxAccountCompletion = TUniqueFunction<void(FLxAccountReply&&)>;

/** 供专用服务器实现的进程内接口，普通客户端无需加载数据库模块。 */
class ILxDedicatedAccountBackend : public IModularFeature
{
public:
	/** 用统一名称在模块注册表中查找账号服务。 */
	static FName FeatureName() { return FName(TEXT("LxDedicatedAccountRuntime")); }
	/** 启动外部账号 HTTP 和后台存档线程。 */
	virtual bool Start(int32 Port, const FString& DatabasePath) = 0;
	/** 检查后台服务是否已经启动。 */
	virtual bool IsRunning() = 0;
	/** 关闭账号服务。 */
	virtual void Stop() = 0;
	/** 兑换客户端进场票据。 */
	virtual bool Redeem(FString Ticket, FLxAccountCompletion Completion) = 0;
	/** 异步保存角色档。 */
	virtual bool Save(FString Session, int64 Revision, FString Archive, bool bFinal, FLxAccountCompletion Completion) = 0;
	/** 更新在线租约。 */
	virtual bool Renew(FString Session, FLxAccountCompletion Completion) = 0;
	/** 释放在线租约。 */
	virtual void Release(FString Session) = 0;
};

/** 专用服进程内的账号服务，账号与 SQLite 操作串行在后台线程运行。 */
namespace LxDedicatedAccounts
{
	/** 启动唯一的账号 HTTP 监听器与数据库工作线程。 */
	bool Start(int32 Port, const FString& DatabasePath);
	/** 查询账号服务是否已就绪。 */
	bool IsRunning();
	/** 停止接收请求并等待已提交的数据库操作完成。 */
	void Stop();
	/** 消费一次性票据，读取账号档并接管在线写入权。 */
	bool Redeem(FString Ticket, FLxAccountCompletion Completion);
	/** 更新角色档，最终写入成功后释放账号在线租约。 */
	bool Save(FString Session, int64 Revision, FString Archive, bool bFinal, FLxAccountCompletion Completion);
	/** 续期当前专用服连接的在线租约。 */
	bool Renew(FString Session, FLxAccountCompletion Completion);
	/** 取消当前专用服连接的在线租约。 */
	void Release(FString Session);
}
