#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestHint.h"

class ULxCharacterDataTransactionComponent;

/** 本地玩家子系统持有的任务同步模块，缓存当前角色的任务记录。 */
class FLxLocalQuestSyncModule
{
public:
	/** 切换任务来源，解绑旧角色并立即生成新快照。 */
	void SetSource(ULxCharacterDataTransactionComponent* NewSource);

	/** 获取当前任务的本地提示，未绑定角色时不显示。 */
	ELxQuestHint GetHint(FGameplayTag SeriesId, FGameplayTag QuestId) const;

	/** 返回当前缓存所属的角色数据来源。 */
	ULxCharacterDataTransactionComponent* GetSource() const { return Source.Get(); }

	/** 本地角色或任务快照更新后触发，供场景任务交互方监听。 */
	FSimpleMulticastDelegate OnUpdated;

private:
	/** 从角色数据事务接口组件复制任务状态后通知场景。 */
	void Refresh();

	/** 当前控制角色的事务接口组件。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> Source;

	/** 按任务系列和任务标签索引的当前角色快照。 */
	TMap<FGameplayTag, TMap<FGameplayTag, ELxQuestRuntimeState>> States;
};
