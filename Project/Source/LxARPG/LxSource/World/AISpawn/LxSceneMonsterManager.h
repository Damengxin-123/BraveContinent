#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/World/Scene/LxSceneElementActor.h"
#include "LxSceneMonsterManager.generated.h"

class APawn;

/** 场景怪物管理器基类，在服务端定期收集实际游玩的角色。 */
UCLASS(Abstract, meta=(DisplayName="场景怪物管理器基类"))
class LXARPG_API ALxSceneMonsterManager : public ALxSceneElementActor
{
	GENERATED_BODY()

protected:
	/** 初始化场景根组件，使用定时调度代替逐帧更新。 */
	ALxSceneMonsterManager();
	/** 在关卡角色完成初始化后启动管理。 */
	virtual void BeginPlay() override;
	/** 停止场景管理定时器。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** 根据当前参与游玩的角色执行一次管理。 */
	virtual void UpdateManagedActors(TConstArrayView<const APawn*> Players) PURE_VIRTUAL(ALxSceneMonsterManager::UpdateManagedActors, );
	/** 将米制场景参数换算为虚幻引擎使用的厘米。 */
	static constexpr double CentimetersPerMeter = 100.00;

	/** 集中检查的间隔，单位为秒。 */
	UPROPERTY(EditAnywhere, Category="场景管理", meta=(DisplayName="检查间隔（秒）", ClampMin="0.05", Units="s"))
	float UpdateIntervalSeconds = 0.20f;

private:
	/** 收集本世界的真人玩家角色并通知具体管理器。 */
	void UpdateScene();
	/** 场景管理定时器。 */
	FTimerHandle SceneUpdateTimer;
};
