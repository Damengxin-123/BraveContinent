#pragma once

#include "CoreMinimal.h"
#include "LxQuestWidgetBase.h"
#include "LxQuestDetailWidget.generated.h"

class ULxOptionViewData;
class ULxQuestTreeItemData;
class UTreeView;

/** 手动打开的角色任务详细界面；子类蓝图负责列表布局与详情显示。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="任务详细界面")
class LXARPG_API ULxQuestDetailWidget : public ULxQuestWidgetBase
{
	GENERATED_BODY()
public:
	/** 初始隐藏，等待任务输入行为打开。 */
	virtual void NativeConstruct() override;
	/** 移除时废弃旧列表回调。 */
	virtual void NativeDestruct() override;
	/** 从隐藏切换为可见时选择排序后的首项。 */
	virtual void SetVisibility(ESlateVisibility InVisibility) override;
	/** 更换角色时清除上一角色的选择。 */
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* Component) override;
	/** 由选项列表项回调选择任务，也可用于蓝图键盘导航。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|详细", DisplayName="选择任务项")
	void SelectQuest(int32 OptionIndex);
	/** 注册蓝图任务树，构造时也会自动查找名为“任务树列表”的树视图。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|任务树", DisplayName="注册任务树列表")
	void RegisterQuestTree(UTreeView* Tree);
	/** 获取选中的真实任务详情，未接取的系列子项也可只读查看静态内容。 */
	UFUNCTION(BlueprintPure, Category="任务UI|详细", DisplayName="获取选中任务详情")
	bool GetSelectedQuestDetail(FLxQuestDetailViewData& OutDetail) const;
	/** 获取选中任务所属系列的可读名称。 */
	UFUNCTION(BlueprintPure, Category="任务UI|详细", DisplayName="获取选中任务系列名称")
	FText GetSelectedSeriesName() const;
	/** 统计真实角色已接取过的任务及已提交完成数量。 */
	UFUNCTION(BlueprintPure, Category="任务UI|详细", DisplayName="获取任务数量文字")
	FText GetQuestCountText() const;
	/** 获取当前任务树根项，供蓝图补充展示或只读验证。 */
	UFUNCTION(BlueprintPure, Category="任务UI|任务树", DisplayName="获取任务树根列表")
	TArray<ULxQuestTreeItemData*> GetQuestTreeRoots() const { return QuestTreeRoots; }
	/** 主动选择任务树叶项，系列项的展开由树视图原生交互处理。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|任务树", DisplayName="选择任务树条目")
	void SelectQuestTreeItem(ULxQuestTreeItemData* Item);
	/** 由独立表现层实现刷新详情文字及奖励，不在构树逻辑中创建布局控件。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|详细", DisplayName="刷新任务详情表现")
	void RefreshQuestPresentation();
	/** 蓝图使用 Set List Items（设置列表项）更新选项 ListView。 */
	UFUNCTION(BlueprintImplementableEvent, Category="任务UI|详细", DisplayName="任务列表更新")
	void OnQuestListUpdated(const TArray<ULxOptionViewData*>& InOptions);
	/** 无选择时发送空结构体并令有效标记为否，蓝图应清空详情。 */
	UFUNCTION(BlueprintImplementableEvent, Category="任务UI|详细", DisplayName="任务详情更新")
	void OnQuestDetailUpdated(bool bHasSelection, const FLxQuestDetailViewData& Detail);
protected:
	/** 按游戏视口等比适配任务窗口，保留标题拖动后的中心偏移。 */
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	/** 保留任务标识选择，重排列表并重新发送详情。 */
	virtual void RefreshQuestDisplay() override;
private:
	/** 重建选项对象，确保虚拟化条目重新收到选中状态。 */
	void PublishSelection();
	/** 解除已替换数据的触发回调。 */
	void InvalidateOptions();
	/** 废弃旧树项的按钮回调，避免刷新后旧复用行误操作新列表。 */
	void InvalidateTreeItems();
	/** 同步树根、选择和已展开系列，不修改角色任务数据。 */
	void RefreshQuestTree();
	/** 为树视图提供两层任务树的子节点。 */
	void GetTreeChildren(UObject* Item, TArray<UObject*>& OutChildren);
	/** 处理树视图点击，系列已经由引擎自动展开，不能再次反转。 */
	void HandleTreeItemClicked(UObject* Item);
	/** 键盘导航选中叶项时同步右侧详情。 */
	void HandleTreeSelectionChanged(UObject* Item);
	/** 记录真实展开状态，刷新后按稳定系列标识恢复。 */
	void HandleTreeExpansionChanged(UObject* Item, bool bExpanded);
	/** 可选行按钮主动请求选择或展开，兼容未使用原生行点击的布局。 */
	void HandleTreeItemTriggered(ULxQuestTreeItemData* Item);
	/** 当前角色任务快照，顺序等同于列表编号。 */
	UPROPERTY(Transient)
	TArray<FLxQuestDetailViewData> Details;
	/** 保持列表数据存活。 */
	UPROPERTY(Transient)
	TArray<ULxOptionViewData*> Options;
	/** 保持当前系列根及子任务的显示数据存活。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务树根列表", meta=(AllowPrivateAccess="true"))
	TArray<ULxQuestTreeItemData*> QuestTreeRoots;
	/** 蓝图提供的任务树，移出界面时解除回调。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|任务树", DisplayName="任务树列表", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTreeView> QuestTree;
	/** 当前选中的叶项，未接取项没有旧 Details 下标。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|任务树", DisplayName="选中任务树条目", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxQuestTreeItemData> SelectedTreeItem;
	/** 角色当前展开的系列集合，同一角色的状态刷新不会清空。 */
	TSet<FGameplayTag> ExpandedSeries;
	/** 稳定身份优先于排序下标，避免状态变化后选中另一任务。 */
	FGameplayTag SelectedSeriesId;
	/** 当前选中叶项的任务身份。 */
	FGameplayTag SelectedQuestId;
	/** 首次打开时展开当前任务系列，之后保留用户的展开习惯。 */
	bool bHasOpenedForCharacter = false;
	/** 同步树数据期间忽略列表自身发出的选择和展开通知。 */
	bool bUpdatingTree = false;
	/** 下一次刷新后用当前任务初始化展开状态。 */
	bool bInitializeExpansion = false;
	/** 当前选择的任务下标，空列表时无选择。 */
	int32 SelectedIndex = INDEX_NONE;
};
