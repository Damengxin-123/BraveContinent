#pragma once

#include "CoreMinimal.h"
#include "LxSceneMonsterManager.h"
#include "LxSceneSpawner.generated.h"

class ALxAISpawnPointActor;
class ALxAICharacter;
class ALxChestInteractionActor;
class ACharacter;
class APawn;
class ATriggerBox;

/** 城内角色的固定出场配置，地面坐标以米为单位。 */
USTRUCT(BlueprintType, meta=(DisplayName="城内NPC布置"))
struct FLxCityNpcPlacement
{
	GENERATED_BODY()

	/** 区域首次有玩家时创建的角色蓝图。 */
	UPROPERTY(EditAnywhere, Category="城内NPC", meta=(DisplayName="NPC类型"))
	TSubclassOf<ACharacter> NpcClass;

	/** 角色脚下的世界坐标，生成时按胶囊高度换算为角色中心。 */
	UPROPERTY(EditAnywhere, Category="城内NPC", meta=(DisplayName="地面位置（米）", Units="m"))
	FVector GroundPositionMeters = FVector::ZeroVector;

	/** 进入场景时的朝向角度，之后由 NPC 自己的行为控制。 */
	UPROPERTY(EditAnywhere, Category="城内NPC", meta=(DisplayName="初始朝向", Units="deg"))
	float FacingDegrees = 0.00f;
};

/** 统一根据玩家位置和遮挡状态调度关卡内的刷怪标记。 */
UCLASS(meta=(DisplayName="场景怪物管理器"))
class LXARPG_API ALxSceneSpawner : public ALxSceneMonsterManager
{
	GENERATED_BODY()

public:
	/** 创建可在场景中放置的刷怪调度器。 */
	ALxSceneSpawner();

	/** 查询本管理器下指定刷怪点的废墟、宝箱与当前存活守卫。 */
	UFUNCTION(BlueprintPure, Category="场景刷怪|野外营地", meta=(DisplayName="查询复合刷怪点"))
	bool GetFieldCamp(ALxAISpawnPointActor* Point, AActor*& Building, ALxChestInteractionActor*& Chest, TArray<ALxAICharacter*>& Guards) const;

	/** 查询是否有玩家在城内，供调试及场景表现读取。 */
	UFUNCTION(BlueprintPure, Category="区域刷怪|城内NPC", meta=(DisplayName="城内NPC是否活动"))
	bool IsCityActive() const { return bCityActive; }

	/** 住宅地界判定沿用城内区域，无须激活城内角色。 */
	const TArray<TObjectPtr<ATriggerBox>>& GetCityVolumes() const { return CityVolumes; }

	/** 判断位置是否在现有城内触发区，用于区域装备奖励。 */
	bool IsInsideCity(const FVector& Location) const;

	/** 声明共享的城内激活状态同步。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	/** 服务端启动集中检查。 */
	virtual void BeginPlay() override;
	/** 关闭调度，手动移除管理器时解除已暂停的 AI。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 根据玩家视线更新标记，逐次调整已生成怪物的行为。 */
	virtual void UpdateManagedActors(TConstArrayView<const APawn*> Players) override;
	/** 从玩家眼高向目标做遮挡测试，角色胶囊不参与遮挡。 */
	bool HasClearSight(const APawn& Player, const FVector& Target) const;

	/** 依据玩家进出城切换区域状态，并分批创建配置中的 NPC。 */
	void UpdateCity(bool bPlayerInside);

	/** 同步城内 NPC 的行为暂停和环境行人群体的可见及更新状态。 */
	UFUNCTION()
	void ApplyCityActivity();

	/** 允许触发刷怪的最远距离，单位为米。 */
	UPROPERTY(EditAnywhere, Category="场景刷怪", meta=(DisplayName="标记检查距离（米）", ClampMin="1.00", Units="m"))
	float ActivationDistanceMeters = 55.00f;
	/** 标记连续被遮挡后才开始暂停行为。 */
	UPROPERTY(EditAnywhere, Category="场景刷怪", meta=(DisplayName="遮挡缓冲（秒）", ClampMin="0.00", Units="s"))
	float OcclusionGraceSeconds = 1.50f;
	/** 在近处仍可直接看见的怪物继续活动，避免在玩家面前突然静止。 */
	UPROPERTY(EditAnywhere, Category="场景刷怪", meta=(DisplayName="近处保护距离（米）", ClampMin="0.00", Units="m"))
	float NearbyProtectionMeters = 12.00f;
	/** 试玩时用绿、黄和红标记显示通视、缓冲与遮挡。 */
	UPROPERTY(EditAnywhere, Category="场景刷怪", meta=(DisplayName="显示遮挡调试"))
	bool bDrawOcclusionDebug = false;

	/** 多个触发盒的并集，沿城墙内侧布置并覆盖城门内的通道。 */
	UPROPERTY(EditInstanceOnly, Category="区域刷怪|城内NPC", meta=(DisplayName="城内激活范围"))
	TArray<TObjectPtr<ATriggerBox>> CityVolumes;

	/** 首次进城时按顺序分批生成，服务 NPC 的实例和库存随本局保留。 */
	UPROPERTY(EditInstanceOnly, Category="区域刷怪|城内NPC", meta=(DisplayName="城内NPC布置", TitleProperty="NpcClass"))
	TArray<FLxCityNpcPlacement> CityNpcPlacements;

	/** 已有的非交互背景行人，城内有玩家时才显示并更新。 */
	UPROPERTY(EditInstanceOnly, Category="区域刷怪|城内NPC", meta=(DisplayName="城内背景行人"))
	TArray<TObjectPtr<AActor>> CityAmbientActors;

	/** 主机判定的城内状态，由客户端同步到背景行人。 */
	UPROPERTY(ReplicatedUsing=ApplyCityActivity)
	bool bCityActive = false;

	/** 已生成的角色按配置索引记录，进入和离开城市时使用同一实例。 */
	TArray<TWeakObjectPtr<APawn>> SpawnedCityNpcs;

	/** 下一项出场配置的索引，用于轮流重试暂时被占用的出生点。 */
	int32 NextCityNpcIndex = 0;
	/** 避免场景管理器反复提交同一个待生成 NPC。 */
	bool bCityNpcQueued = false;

	/** 创建已轮到的城内 NPC，离城后跳过尚未执行的请求。 */
	void SpawnCityNpc(int32 Index);

	/** 记录场景背景行人在接管前的可见和更新设置。 */
	struct FCityAmbientState
	{
		/** 由区域管理的背景行人 Actor。 */
		TWeakObjectPtr<AActor> Actor;
		/** 关卡保存的初始隐藏状态。 */
		bool bWasHidden = false;
		/** 关卡保存的初始 Tick 状态。 */
		bool bWasTicking = false;
	};

	/** 背景对象接管之前的状态，用于重新进城和管理器移除。 */
	TArray<FCityAmbientState> CityAmbientStates;

	/** 最近一次通视的时刻。弱引用允许子关卡卸载。 */
	TMap<TWeakObjectPtr<ALxAISpawnPointActor>, double> LastClearTimeByMarker;
};
