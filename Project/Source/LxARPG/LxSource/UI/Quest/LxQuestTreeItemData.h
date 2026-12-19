#pragma once

#include "CoreMinimal.h"
#include "LxQuestWidgetBase.h"
#include "LxQuestTreeItemData.generated.h"

class ULxQuestStaticDataModule;
class ULxQuestTreeItemData;

/** 任务树条目主动触发回调，供可选按钮转交业务窗口处理。 */
DECLARE_DELEGATE_OneParam(FOnLxQuestTreeItemTriggered, ULxQuestTreeItemData*);

/** 角色任务树的独立显示数据；系列与子任务只形成两层，不重复展开任务依赖图。 */
UCLASS(BlueprintType, DisplayName="任务树条目数据")
class LXARPG_API ULxQuestTreeItemData : public UObject
{
	GENERATED_BODY()
public:
	/** 稳定的任务系列标识，刷新后仍可恢复展开和选择。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务系列ID")
	FGameplayTag QuestSeriesId;
	/** 叶项的稳定任务标识；系列根项为空。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务ID")
	FGameplayTag QuestId;
	/** 系列标签末段或任务配置中的可视化名称。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务名称")
	FText QuestName;
	/** 来自角色进度的任务状态，系列根项按子任务汇总。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务状态")
	ELxQuestRuntimeState State = ELxQuestRuntimeState::NotAccepted;
	/** 是否为可展开的系列根项，单节点系列直接显示叶项。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="是否系列")
	bool bIsSeries = false;
	/** 显示树中的层级深度；系列根项和独立任务为零，系列直接子任务为一。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="树层级深度")
	int32 Depth = 0;
	/** 系列末项的树线止于行中，列表复用时按当前条目更新。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|任务树", DisplayName="系列末项")
	bool bLastInSeries = false;

	/** 当前系列已经提交完成的任务数量。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="已完成数量")
	int32 CompletedCount = 0;
	/** 系列静态节点总数，兼容保留配置移除后仍存在的角色记录。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务总数")
	int32 TotalCount = 0;
	/** 已接取系列的全部子任务，尚未接取的节点仅在该系列内部展示。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="子任务列表")
	TArray<ULxQuestTreeItemData*> Children;
	/** 叶项的真实静态内容与角色进度，未接取项只供阅读，不提供接取操作。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务详情快照")
	FLxQuestDetailViewData DetailSnapshot;
	/** 对应旧 Details/SelectQuest 接口的下标，未接取节点为无效下标。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="原任务下标")
	int32 DetailIndex = INDEX_NONE;
	/** 业务窗口维护的选中状态，不随虚拟列表行复用而丢失。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="是否选中")
	bool bSelected = false;
	/** 系列根项当前是否展开。 */
	UPROPERTY(BlueprintReadOnly, Category="任务UI|任务树", DisplayName="是否展开")
	bool bExpanded = false;

	/** 请求选择叶项或切换系列展开，仅执行所属窗口已经绑定的回调。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|任务树", DisplayName="触发任务树条目")
	void TriggerItem();
	/** 当前有效条目的所属窗口回调，旧数据在重建时必须解除。 */
	FOnLxQuestTreeItemTriggered OnItemTriggered;
};

/** 只读取角色快照与静态配置的任务树构建方法，不修改任务模块或存档。 */
namespace LxQuestTreeData
{
	/** 可提交、进行中、已完成、未接取的明确显示优先级。 */
	LXARPG_API int32 StatePriority(ELxQuestRuntimeState State);
	/** 仅为已经接取过的系列构建根项，多节点系列下包含尚未接取的真实静态任务。 */
	LXARPG_API void Build(UObject* Owner, const TArray<FLxQuestDetailViewData>& Details,
		ULxQuestStaticDataModule* StaticData, TArray<ULxQuestTreeItemData*>& OutRoots);
	/** 通过完整身份查询叶项，避免不同系列同名任务导致选择错位。 */
	LXARPG_API ULxQuestTreeItemData* FindQuest(const TArray<ULxQuestTreeItemData*>& Roots,
		FGameplayTag SeriesId, FGameplayTag QuestId);
}
