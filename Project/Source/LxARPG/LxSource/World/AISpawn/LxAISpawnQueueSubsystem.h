#pragma once

#include "Containers/Queue.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxAISpawnQueueSubsystem.generated.h"

class ALxAISpawnPointActor;

/** 同一世界的固定刷怪点共用队列，每帧轮转处理一只怪物。 */
UCLASS()
class ULxAISpawnQueueSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 将尚未排队的刷怪点放到队尾。 */
	void Enqueue(ALxAISpawnPointActor& SpawnPoint);

	/** 每帧最多处理一个刷怪点的一只待生成怪物。 */
	virtual void Tick(float DeltaTime) override;
	/** 队列空闲时暂停调度。 */
	virtual bool IsTickable() const override;
	/** 为刷怪调度提供统计标识。 */
	virtual TStatId GetStatId() const override;

protected:
	/** 仅在游戏和编辑器试玩世界启用刷怪调度。 */
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	/** 弱引用队列允许关卡卸载和点位销毁。 */
	TQueue<TWeakObjectPtr<ALxAISpawnPointActor>> PendingSpawnPoints;
};
