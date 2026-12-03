#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstanceDataTypes.h"
#include "BCCrowdMonsterDisplay.generated.h"

class ALxAICharacter;
class ALxAISpawnPointActor;
class UInstancedStaticMeshComponent;
class USkeletalMeshComponent;
class UStaticMesh;

/** 正式怪物远景表现，刷怪点、角色与控制器继续处理游戏行为。 */
UCLASS(HideCategories = (Collision, Replication, Input, HLOD, Physics, Networking),
	meta = (DisplayName = "怪物群体表现"))
class ABCCrowdMonsterDisplay : public AActor
{
	GENERATED_BODY()

public:
	/** 初始化专用于远景动画的静态网格实例组件。 */
	ABCCrowdMonsterDisplay();
	/** 开始跟踪指定刷怪点的怪物。 */
	virtual void BeginPlay() override;
	/** 在本地镜头下同步实例位置及播放状态。 */
	virtual void Tick(float DeltaSeconds) override;
	/** 退出时恢复由本显示器隐藏的角色网格。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 查询当前跟踪的正式怪物数量。 */
	UFUNCTION(BlueprintPure, Category = "群体|怪物", meta = (DisplayName = "获取跟踪怪物数量"))
	int32 GetTrackedMonsterCount() const { return Monsters.Num(); }
	/** 查询当前使用远景顶点动画显示的数量。 */
	UFUNCTION(BlueprintPure, Category = "群体|怪物", meta = (DisplayName = "获取远景怪物数量"))
	int32 GetFarMonsterCount() const;

private:
	/** 单个怪物独立持有的显示实例和播放数据。 */
	struct FMonsterDisplay
	{
		/** 当前的远景实例编号。 */
		FPrimitiveInstanceId Instance;
		/** 此显示器负责恢复的蒙皮组件。 */
		TWeakObjectPtr<USkeletalMeshComponent> HiddenMesh;
		/** 上次提交给远景组件的世界变换。 */
		FTransform LastTransform;
		/** 远景材质中的动作编号。 */
		int32 Clip = INDEX_NONE;
	};

	/** 从正式生成记录刷新当前本地的存活角色。 */
	void RefreshMonsters();
	/** 切回角色自己的蒙皮表现，清理旧实例。 */
	void RestoreMesh(FMonsterDisplay& Display);
	/** 更新一个怪物的远景实例及材质播放。 */
	void UpdateFarDisplay(ALxAICharacter& Character, USkeletalMeshComponent& Mesh, FMonsterDisplay& Display);

	/** 持有正式怪物归属的场景刷怪点。 */
	UPROPERTY(EditAnywhere, Category = "群体|怪物", meta = (DisplayName = "跟踪刷怪点"))
	TArray<TObjectPtr<ALxAISpawnPointActor>> SpawnPoints;
	/** 对应原怪物网格的远景静态网格和顶点动画材质。 */
	UPROPERTY(EditAnywhere, Category = "群体|怪物", meta = (DisplayName = "远景怪物网格"))
	TObjectPtr<UStaticMesh> FarMesh;
	/** 允许远景显示的镜头距离，单位为米。 */
	UPROPERTY(EditAnywhere, Category = "群体|怪物", meta = (DisplayName = "远景距离（米）", ClampMin = "1.00", Units = "m"))
	float FarDistanceM = 48.00f;
	/** 只用于本地绘制的实例化静态网格组件。 */
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FarInstances;
	/** 每个存活怪物的本地表示数据。 */
	TMap<TWeakObjectPtr<ALxAICharacter>, FMonsterDisplay> Monsters;
	/** 距离下一次检查生成、死亡或卸载的秒数。 */
	float RefreshRemainingS = 0.00f;
};
