#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "GameplayTagContainer.h"
class ALxGroundLootActor;
class ALxPlayerController;
class ULxMainMenuSubsystem;
class UWorld;

/** 通过真实局域网进程和隔离档案执行掉落验收。 */
class FLxGroundLootSmoke
{
public:
	/** 设置两个进程共同使用的隔离验收目录。 */
	bool Initialize();
	/** 主机触发掉落，验证抢拾与独立存档，再由新进程回读。 */
	TOptional<bool> TickHost(UWorld& World, ALxPlayerController& Host, ULxMainMenuSubsystem& Menu, FString& Detail);
	/** 访客核对复制对象，并从正常拾取入口发送请求。 */
	TOptional<bool> TickGuest(UWorld& World, ALxPlayerController& Guest, FString& Detail);

private:
	/** 共用目录仅用于本次测试进程的握手和结果。 */
	FString Directory;
	/** 当前进程是否为读取测试档的第二个主机。 */
	bool bReload = false;
	/** 当前测试阶段。 */
	int32 Step = 0;
	/** 拾取测试指定的怪物金币和宝箱物品。 */
	TWeakObjectPtr<ALxGroundLootActor> MonsterTarget;
	TWeakObjectPtr<ALxGroundLootActor> ChestTarget;
	/** 怪物金币和宝箱物品开始拾取前的数量。 */
	int64 GuestGoldBefore = 0;
	int64 GuestBefore = 0;
	int64 HostBefore = 0;
	/** 同一堆栈的标识与数量在拾取后继续用于核对最终背包变化。 */
	FGameplayTag RaceItemID;
	int32 RaceQuantity = 0;
	/** 使用本机单调时钟同时提交请求，毫秒级延迟确保在复制移除前均已发送。 */
	double AttemptAt = 0.00;
	/** 首次伤害后等待账号服务完成抽取和房主生成物品。 */
	double LootStartedAt = 0.00;

	/** 把测试消息原子发布给另一个进程。 */
	bool Write(const TCHAR* Name, const FString& Value) const;
	/** 读取已由另一个进程完成的测试消息。 */
	bool Read(const TCHAR* Name, FString& Value) const;
};
#endif
