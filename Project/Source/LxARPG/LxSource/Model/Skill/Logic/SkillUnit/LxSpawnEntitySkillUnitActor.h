#pragma once

#include "CoreMinimal.h"
#include "LxSkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/DataType/SkillUnit/LxSkillSpawnEntitySpec.h"
#include "LxSpawnEntitySkillUnitActor.generated.h"

class ULxSkillLifeComponent;

/** 召唤实体生命周期事件，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLxSpawnedEntityEvent, ALxSkillUnitActor*, AActor*);
/** 召唤实体目标事件，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnLxSpawnedEntityTargetEvent, ALxSkillUnitActor*, AActor*, AActor*);

/** 召唤实体技能单元类型，负责协调生成实体的生命周期和事件转发。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="召唤实体技能单元")
class LXARPG_API ALxSpawnEntitySkillUnitActor : public ALxSkillUnitActor
{
	GENERATED_BODY()

public:
	ALxSpawnEntitySkillUnitActor();

	/** 初始化召唤实体参数。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|召唤实体", DisplayName="初始化召唤实体参数")
	void InitializeSpawnEntityParameters(const FLxSkillSpawnEntitySpec& InSpawnEntitySpec);

	/** 注册一个已创建实体，并广播实体完成创建事件。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|召唤实体", DisplayName="注册已创建实体")
	void RegisterSpawnedEntity(AActor* InEntityActor);

	/** 通知实体被销毁。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|召唤实体", DisplayName="通知实体被销毁")
	void NotifySpawnedEntityDestroyed(AActor* InEntityActor);

	/** 通知实体命中目标。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|召唤实体", DisplayName="通知实体命中目标")
	void NotifySpawnedEntityHitTarget(AActor* InEntityActor, AActor* InTargetActor);

	/** 通知实体销毁目标。 */
	UFUNCTION(BlueprintCallable, Category="技能单元|召唤实体", DisplayName="通知实体销毁目标")
	void NotifySpawnedEntityKilledTarget(AActor* InEntityActor, AActor* InTargetActor);

	/** 实体完成创建，仅供 C++ 监听。 */
	FOnLxSpawnedEntityEvent OnEntityCreated;

	/** 实体被销毁，仅供 C++ 监听。 */
	FOnLxSpawnedEntityEvent OnEntityDestroyed;

	/** 实体命中目标，仅供 C++ 监听。 */
	FOnLxSpawnedEntityTargetEvent OnEntityHitTarget;

	/** 实体销毁目标，仅供 C++ 监听。 */
	FOnLxSpawnedEntityTargetEvent OnEntityKilledTarget;

protected:
	/** 纯表现载体不采集自身的重叠事件，召唤实体独立上报的命中事件仍可转发。 */
	virtual bool RequiresOverlapEventSources() const override { return bUseOverlapDetection; }

	/** 依赖碰撞判定的单元保持开启。仅在充能等纯表现蓝图中关闭。 */
	UPROPERTY(EditDefaultsOnly, AdvancedDisplay, Category="技能单元|碰撞检测", DisplayName="启用自身重叠检测")
	bool bUseOverlapDetection = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="技能单元|组件", DisplayName="生命周期组件")
	TObjectPtr<ULxSkillLifeComponent> LifeComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="技能单元|召唤实体", DisplayName="召唤实体参数")
	FLxSkillSpawnEntitySpec SpawnEntitySpec;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="技能单元|召唤实体", DisplayName="已创建实体")
	TArray<TObjectPtr<AActor>> SpawnedEntities;
};
