#pragma once

#include "Engine/TriggerBox.h"
#include "GameplayTagContainer.h"
#include "LxQuestCheckpoint.generated.h"

/** 复用任务状态设置沿途打卡点及按角色通行的入口。 */
UCLASS(meta=(DisplayName="任务路标与通行点"))
class LXARPG_API ALxQuestCheckpoint : public ATriggerBox
{
	GENERATED_BODY()

public:
	/** 初始化只对游戏角色触发的路标。 */
	ALxQuestCheckpoint();

protected:
	/** 在权威端绑定区域到达事件。 */
	virtual void BeginPlay() override;

private:
	/** 用于打卡或检查许可的任务所属系列。 */
	UPROPERTY(EditInstanceOnly, Category="任务路标", meta=(DisplayName="系列ID", Categories="任务"))
	FGameplayTag SeriesId;

	/** 用于打卡或检查许可的任务。无条件返程口可留空。 */
	UPROPERTY(EditInstanceOnly, Category="任务路标", meta=(DisplayName="任务ID", Categories="任务"))
	FGameplayTag QuestId;

	/** 为通行口指定同关卡落点。留空时进入区域自动完成对应对话任务。 */
	UPROPERTY(EditInstanceOnly, Category="任务路标", meta=(DisplayName="通行落点"))
	TObjectPtr<AActor> PassageDestination;

	/** 无法通过时发送给发起角色的提示。 */
	UPROPERTY(EditInstanceOnly, Category="任务路标", meta=(DisplayName="通行提示"))
	FText PassageDeniedText;

	/** 到达时结算路标或核验该角色的通行资格。 */
	UFUNCTION()
	void OnCheckpointEntered(AActor* Checkpoint, AActor* Visitor);
};
