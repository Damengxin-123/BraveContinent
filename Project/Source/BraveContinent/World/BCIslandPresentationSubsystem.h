#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BCIslandPresentationSubsystem.generated.h"

class AStaticMeshActor;
class USceneComponent;

/** 按本地镜头距离切换岛屿的正式场景和静态远景。 */
UCLASS()
class UBCIslandPresentationSubsystem final : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 在世界开始时收集远景代理，并启动低频距离检查。 */
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** 停止距离检查并解除运行时监听。 */
	virtual void Deinitialize() override;

private:
	/** 记录切换前组件的可见性、投影和暂停状态，供回到近景时恢复。 */
	struct FComponentState
	{
		/** 组件在近景是否已有游戏隐藏标记。 */
		bool bHiddenInGame = false;
		/** 组件在近景是否投射阴影。 */
		bool bCastShadow = false;
		/** 组件在近景是否逐帧更新。 */
		bool bTicking = false;
		/** 组件的特效或音频是否已由本系统暂停。 */
		bool bPaused = false;
	};

	/** 一座岛的代理及当前受控的细节状态。 */
	struct FIsland
	{
		/** 持久关卡中常驻的静态代理。 */
		TWeakObjectPtr<AStaticMeshActor> Proxy;
		/** 当前岛屿的正式场景对象。 */
		TSet<TWeakObjectPtr<AActor>> Details;
		/** 切换远景时暂存的组件设置。 */
		TMap<TWeakObjectPtr<USceneComponent>, FComponentState> ComponentStates;
		/** 本系统暂停了逐帧更新的纯装饰物。 */
		TSet<TWeakObjectPtr<AActor>> PausedDecorations;
		/** 本系统隐藏的地形对象，包含切换后异步生成的草丛。 */
		TSet<TWeakObjectPtr<AActor>> HiddenLandscapes;
		/** 当前是否在本地显示静态远景。 */
		bool bDistant = false;
		/** 当前是否可暂停正式场景中的本地动态表现。 */
		bool bEffectsPaused = false;
	};

	/** 收集持久关卡和当前已加入世界的岛屿细节。 */
	void CollectDetails();

	/** 接收运行中创建的对象，等待其构造和 BeginPlay 完成后再处理。 */
	void QueueSpawnedActor(AActor* Actor);

	/** 把后续进入世界的子关卡对象纳入切换。 */
	void HandleLevelAdded(ULevel* Level, UWorld* World);

	/** 按镜头范围切换表现，并保护其他在线玩家需要的场景更新。 */
	void UpdateIslands();

	/** 缓存并更新对象的可见性、投影和纯表现更新状态。 */
	void UpdateDetail(FIsland& Island, AActor& Actor);

	/** 按内置子关卡归属和关卡标签找到这组细节对应的代理。 */
	FIsland* FindIslandForActor(const AActor& Actor);

	/** 当前关卡实际配置的岛屿。 */
	TMap<FName, FIsland> Islands;
	/** 尚待收集的运行时对象。 */
	TArray<TWeakObjectPtr<AActor>> PendingActors;
	/** 岛屿显示的周期检查句柄。 */
	uint64 UpdateTimer = 0;
	/** 首次检查在下一次队列调度时执行，不等待完整周期。 */
	uint64 InitialUpdate = 0;
	/** 运行时对象创建监听。 */
	FDelegateHandle SpawnedHandle;
	/** 子关卡加入世界监听。 */
	FDelegateHandle LevelAddedHandle;
};
