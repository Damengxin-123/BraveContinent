#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxQuestRuntimeData.generated.h"

/** 可通过任务获得声望的白石城机构。 */
UENUM(BlueprintType)
enum class ELxReputationFaction : uint8
{
	None UMETA(Hidden),
	City UMETA(DisplayName="白石城市政厅"),
	Adventurers UMETA(DisplayName="冒险者公会"),
	Tavern UMETA(DisplayName="银锅酒馆"),
	Smiths UMETA(DisplayName="锻造行会"),
	Mages UMETA(DisplayName="魔法师协会"),
	Church UMETA(DisplayName="圣堂"),
	Count UMETA(Hidden)
};

/** 玩家持有的单个任务运行状态。 */
UENUM(BlueprintType)
enum class ELxQuestRuntimeState : uint8
{
	/** 玩家尚未接取任务，通常不会为其保存运行时记录。 */
	NotAccepted UMETA(DisplayName="未接取"),
	/** 玩家已经接取任务，但尚未满足提交条件。 */
	InProgress UMETA(DisplayName="进行中"),
	/** 玩家已经满足当前任务的提交条件。 */
	ReadyToSubmit UMETA(DisplayName="可提交"),
	/** 玩家已经提交并永久完成当前任务。 */
	Completed UMETA(DisplayName="已完成"),
};

/** 玩家任务模块保存和复制的单个任务运行时记录。 */
USTRUCT(BlueprintType, DisplayName="任务运行时记录")
struct LXARPG_API FLxQuestRuntimeRecord
{
	GENERATED_BODY()

	/** 任务所属系列的标签ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|运行时", DisplayName="任务系列ID", meta=(Categories="任务"))
	FGameplayTag QuestSeriesId;

	/** 当前任务的标签ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|运行时", DisplayName="任务ID", meta=(Categories="任务"))
	FGameplayTag QuestId;

	/** 当前任务在玩家角色上的运行状态。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|运行时", DisplayName="任务状态")
	ELxQuestRuntimeState State = ELxQuestRuntimeState::NotAccepted;

	/** 已完成数量，随任务记录存档并仅向角色本人同步。 */
	UPROPERTY(BlueprintReadOnly, Category="任务|运行时", DisplayName="目标进度")
	int32 GoalProgress = 0;

	/** 仅由成功制作事件设置，区分旧档中按持有状态获得的进度。 */
	UPROPERTY()
	bool bConfirmedCraftProgress = false;

	/** 对已封装技能等需要跨阶段核验的行为保留实例标识。 */
	UPROPERTY()
	FGuid ActionInstanceId;
};
