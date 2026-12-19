#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Containers/Queue.h"
#include "Subsystems/WorldSubsystem.h"
#include "LxNpcPathSubsystem.generated.h"

class AAIController;
class ALxAICharacter;
class ALxSceneNpcManager;

/** 行为指令轮询的寻路结果，等待包含排队和异步计算。 */
enum class ELxNpcPathState : uint8 { Waiting, Moving, Arrived, Failed };

/** 每条移动指令独占一个请求，调度器和异步回调均不延长指令寿命。 */
class LXARPG_API FLxNpcPathRequest
{
public:
	/** 在行为仍有效时接收路径并交给原控制器跟随。 */
	ELxNpcPathState Update();

	/** 只停止本次请求启动的移动，避免误停已接管角色的新指令。 */
	void Stop();

private:
	friend class ULxNpcPathSubsystem;

	/** 发起指令的角色，离场后不再派发。 */
	TWeakObjectPtr<ALxAICharacter> Actor;
	/** 排队时的控制器，换人控制后旧路径作废。 */
	TWeakObjectPtr<AAIController> Controller;
	/** 世界空间目标点，随机闲逛时先存采样中心。 */
	FVector Goal = FVector::ZeroVector;
	/** 随机闲逛的采样半径（米），为零时使用固定目标。 */
	double RandomRadiusMeters = 0.00;
	/** 导航已完成计算，空路径表示计算失败。 */
	bool bResolved = false;
	/** 等待当前行为接收的异步结果。 */
	FNavPathSharedPtr Path;
	/** 已交给路径跟随组件的请求编号。 */
	FAIRequestID MoveId = FAIRequestID::InvalidRequest;
};

/** 按世界集中调度 NPC 移动，按帧限制投影和异步路径查询的提交量。 */
UCLASS(meta=(DisplayName="NPC群体寻路控制器"))
class LXARPG_API ULxNpcPathSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 接管使用 NPC 行为树的角色，站岗角色即使没有寻路请求也参加距离管理。 */
	void RegisterNpc(ALxAICharacter& Actor);

	/** 追加一个移动请求，释放返回的句柄即丢弃尚未执行的工作。 */
	TSharedPtr<FLxNpcPathRequest> Enqueue(ALxAICharacter& Actor, const FVector& Goal, double RandomRadiusMeters = 0.00);

	/** 按先进先出顺序消费本帧预算。 */
	virtual void Tick(float DeltaTime) override;
	/** 没有排队请求时不执行调度。 */
	virtual bool IsTickable() const override;
	/** 提供引擎性能统计标识。 */
	virtual TStatId GetStatId() const override;

	/** 获取当前仍未返回的异步寻路数。 */
	UFUNCTION(BlueprintPure, Category="AI导航|群体寻路", DisplayName="获取计算中寻路数")
	int32 GetInFlightCount() const { return InFlight.Num(); }

	/** 获取当前世界单帧实际提交的最大寻路数，供运行时核对预算。 */
	UFUNCTION(BlueprintPure, Category="AI导航|群体寻路", DisplayName="获取单帧寻路提交峰值")
	int32 GetPeakSubmissions() const { return PeakSubmissions; }

protected:
	/** 只在运行时世界使用群体调度。 */
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	/** 世界卸载时取消未派发的导航工作。 */
	virtual void Deinitialize() override;

private:
	/** 执行一次限额内的导航采样和异步提交。 */
	bool Submit(const TSharedRef<FLxNpcPathRequest>& Request);
	/** 在游戏线程收取导航结果，已被打断的请求仅释放并发名额。 */
	void Finish(uint32 QueryId, ENavigationQueryResult::Type Result, FNavPathSharedPtr Path);

	/** 本世界复用关卡管理器，关卡未放置时使用运行期管理器。 */
	TWeakObjectPtr<ALxSceneNpcManager> DistanceManager;

	/** 等待下一次调度的请求，指令取消后弱引用自然失效。 */
	TQueue<TWeakPtr<FLxNpcPathRequest>> Pending;
	/** 已交给当前世界导航系统的查询编号和弱引用。 */
	TMap<uint32, TWeakPtr<FLxNpcPathRequest>> InFlight;
	/** 本世界单帧提交峰值。 */
	int32 PeakSubmissions = 0;
};
