#pragma once

#include "LxSceneMonsterManager.h"
#include "LxSceneNpcManager.generated.h"

class ALxBaseCharacter;

/** 全局 NPC 距离管理器，关卡可显式放置以定制唤醒和休眠参数。 */
UCLASS(meta=(DisplayName="场景NPC管理器"))
class LXARPG_API ALxSceneNpcManager : public ALxSceneMonsterManager
{
	GENERATED_BODY()

protected:
	/** 逐批隐藏远处的 NPC，立即唤醒靠近玩家的 NPC。 */
	virtual void UpdateManagedActors(TConstArrayView<const APawn*> Players) override;
	/** 管理器移除后，恢复仍在场景中的 NPC。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class ULxNpcPathSubsystem;

	/** 注册后只在同一世界内跟踪角色的弱引用。 */
	void RegisterNpc(ALxBaseCharacter& Character);
	/** 自动实例只遍历登记表，手动放置的实例另行兼容旧版场景居民。 */
	bool bRegisteredOnly = false;

	/** 判断角色是否为直接放置在场景中的居民。 */
	static bool IsPlacedNpc(const ALxBaseCharacter& Character);
	/** 切换原角色的显示与 AI 休眠状态。 */
	static void ApplyNpcDormancy(ALxBaseCharacter& Character, bool bDormant);

	/** 任意玩家进入此距离时立即恢复显示和行为。 */
	UPROPERTY(EditAnywhere, Category="场景NPC", meta=(DisplayName="唤醒距离（米）", ClampMin="1.00", Units="m"))
	float WakeDistanceMeters = 55.00f;
	/** NPC 持续处在所有玩家的此距离之外时可以隐藏。 */
	UPROPERTY(EditAnywhere, Category="场景NPC", meta=(DisplayName="休眠距离（米）", ClampMin="1.00", Units="m"))
	float SleepDistanceMeters = 65.00f;
	/** 远离玩家后，等待指定时长再休眠。 */
	UPROPERTY(EditAnywhere, Category="场景NPC", meta=(DisplayName="休眠缓冲（秒）", ClampMin="0.00", Units="s"))
	float SleepGraceSeconds = 1.50f;

	/** 存放已接管 NPC 及其最近一次仍应活动的世界时刻。 */
	TMap<TWeakObjectPtr<ALxBaseCharacter>, double> LastActiveTimeByNpc;
};
