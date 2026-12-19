#pragma once

#include "Containers/Queue.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/Function.h"
#include "LxActorSpawnQueueSubsystem.generated.h"

/** 每个游戏世界的异步 Actor 创建队列，统一分摊可延后生成的对象。 */
UCLASS(meta=(DisplayName="对象创建队列"))
class LXARPG_API ULxActorSpawnQueueSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 将最多创建一个 Actor 的请求追加到队尾，在游戏线程执行。 */
	bool Enqueue(TUniqueFunction<void(UWorld&)> Request);

	/** 每帧最多处理一个请求。请求执行中入队的工作仍然放到队尾。 */
	virtual void Tick(float DeltaTime) override;
	/** 队列空闲时暂停调度。 */
	virtual bool IsTickable() const override;
	/** 为对象创建调度提供统计标识。 */
	virtual TStatId GetStatId() const override;

protected:
	/** 在世界卸载时释放未执行的创建请求。 */
	virtual void Deinitialize() override;

	/** 仅在游戏和编辑器试玩世界启用调度。 */
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	/** 捕获值或弱引用的请求按进入顺序消费。 */
	TQueue<TUniqueFunction<void(UWorld&)>> PendingRequests;
};
