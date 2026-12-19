#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemEnmuType.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemQuickTransferInterface.h"
#include "LxBackpackWidget.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxItemGridWidget;
class ULxItemSlotData;
class UButton;
class UTextBlock;

/**
 * 背包界面。
 *
 * UI 不直接订阅背包组件或装备组件，数据获取、筛选和事件刷新都统一经过角色数据事务接口组件。
 */
UCLASS(Blueprintable, DisplayName="背包界面")
class LXARPG_API ULxBackpackWidget : public ULxUIBaseObject, public ILxItemQuickTransferInterface
{
	GENERATED_BODY()

protected:
	/** 将最新物品列表交给当前布局，旧背包继续接收原蓝图事件。 */
	virtual void PresentBackpackItems(const TArray<UObject*>& Items);

	/** 将最新装备列表交给当前布局，旧背包继续接收原蓝图事件。 */
	virtual void PresentEquipmentSlots(const TArray<UObject*>& Slots);

private:
	/** 在面板可见时应用背包与装备两个最新快照。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 背包槽位快照已变化。 */
	bool bBackpackDisplayPending = false;
	/** 装备槽位快照已变化。 */
	bool bEquipmentDisplayPending = false;


public:
	/** 返回当前角色的真实背包上下文。 */
	virtual bool GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const override;
	/** 通过角色数据事务接口组件创建来源提取凭据。 */
	virtual ULxItemTransferTicket* PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason) override;
	/** 委托背包模块检查容量，不在 UI 遍历或修改容器。 */
	virtual bool CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const override;
	/** 将接收请求提交给通用权威入口。 */
	virtual bool ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason) override;
	/** 把完成与失败结果交给蓝图表现。 */
	virtual void NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result) override;
	/** 蓝图展示失败原因或播放音效，不负责修改数量。 */
	UFUNCTION(BlueprintImplementableEvent, Category="背包UI|物品操作", meta=(DisplayName="背包物品快捷操作完成"))
	void OnItemOperationCompleted(const FLxItemOperationResult& Result);
	/** 构建时绑定可选的原生整理及关闭按钮，并刷新概况文本。 */
	virtual void NativeConstruct() override;
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction) override;
	virtual void NativeDestruct() override;

	/** 背包物品列表变化时调用，蓝图继承后用传入的数据刷新显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="背包UI", DisplayName="物品栏数据更新")
	void OnItemListUpdated(const TArray<UObject*>& ItemUIDataList);

	/** 装备槽位列表变化时调用，蓝图继承后用传入的数据刷新显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="背包UI", DisplayName="装备栏数据更新")
	void OnEquipmentListUpdated(const TArray<UObject*>& EquipmentUIDataList);

	/** 装备槽位数据已准备好时调用，蓝图可在这里按固定布局逐个绑定装备格子。 */
	UFUNCTION(BlueprintImplementableEvent, Category="背包UI|装备栏", DisplayName="请求绑定装备槽位")
	void OnEquipmentSlotBindingRequested();

	/** 金币及容量变化后通知蓝图，数值始终来自当前角色的事务接口组件。 */
	UFUNCTION(BlueprintImplementableEvent, Category="背包UI|概况", DisplayName="背包概况更新")
	void OnBackpackSummaryUpdated(int64 InGoldCount, int32 InUsedSlotCount, int32 InTotalSlotCount);

	/** 通过当前角色的事务接口组件刷新只读概况及可选文本控件。 */
	UFUNCTION(BlueprintCallable, Category="背包UI|概况", DisplayName="刷新背包概况")
	void RefreshBackpackSummary();

	/** 当前角色背包中全部金币堆叠的合计数量，不单独持久化。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="背包UI|概况", DisplayName="金币数量")
	int64 GoldCount = 0;

	/** 当前真实背包中装有物品的槽位数量，与分类筛选无关。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="背包UI|概况", DisplayName="已用槽位数量")
	int32 UsedSlotCount = 0;

	/** 当前真实背包的全部槽位数量，与可见格子数量无关。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="背包UI|概况", DisplayName="总槽位数量")
	int32 TotalSlotCount = 0;

	/** 当前保留的分类筛选，其他类型表示全部物品并保留空槽。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="背包UI|分类", DisplayName="当前物品分类")
	ELxItemType CurrentItemType = ELxItemType::None;

	/** 请求背包排序。实际操作由角色数据事务接口组件转发给背包模块。 */
	UFUNCTION(BlueprintCallable, Category="背包UI|物品", DisplayName="物品排序")
	void SortingOfItems();

	UFUNCTION(BlueprintCallable, DisplayName="获取物品栏数据列表")
	TArray<UObject*> GetItemUIDataList();

	UFUNCTION(BlueprintCallable, DisplayName="获取装备栏数据列表")
	TArray<UObject*> GetEquipmentUIDataList();

	/** 将指定装备部位的剩余槽位绑定到物品格子；没有找到时清空并隐藏格子。 */
	UFUNCTION(BlueprintCallable, Category="背包UI|装备栏", DisplayName="绑定装备槽位到物品格子", meta=(Categories="物品.装备"))
	bool BindEquipmentSlotToItemGrid(ULxItemGridWidget* ItemGridWidget, FGameplayTag EquipmentTypeTag);

	/** 按物品类型筛选背包显示，空结果也会广播刷新以清空 UI。 */
	UFUNCTION(BlueprintCallable, Category="背包UI|分类", DisplayName="按照类型过滤显示物品")
	void SwitchItemType(ELxItemType NewType);

private:
	/** 使用现有分类按钮名称同步当前分类的浅金选中底色，不改变蓝图点击接线。 */
	void RefreshItemTypeButtonStyles();

	/** 关闭按钮复用基础窗口的关闭流程，保持主界面鼠标与激活状态同步。 */
	UFUNCTION(Category="背包UI|交互", DisplayName="点击关闭背包按钮")
	void HandleCloseButtonClicked();

	/** 可选金币文本；子类控件实际名称必须为 GoldCountText。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="背包UI|布局", DisplayName="金币数量文本")
	TObjectPtr<UTextBlock> GoldCountText = nullptr;

	/** 可选容量文本；子类控件实际名称必须为 CapacityText。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="背包UI|布局", DisplayName="容量文本")
	TObjectPtr<UTextBlock> CapacityText = nullptr;

	/** 可选整理按钮；子类控件实际名称必须为 SortButton。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="背包UI|布局", DisplayName="整理按钮")
	TObjectPtr<UButton> SortButton = nullptr;

	/** 可选关闭按钮；子类控件实际名称必须为 CloseButton。 */
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetOptional, AllowPrivateAccess="true"), Category="背包UI|布局", DisplayName="关闭按钮")
	TObjectPtr<UButton> CloseButton = nullptr;

	/** 绑定当前角色的事务接口组件并立即拉取一次数据。 */
	void UpdatedBackpack();

	/** 绑定角色数据事务接口组件，背包 UI 的数据获取和事件刷新都从这里进入。 */
	void BindTransaction(ULxCharacterDataTransactionComponent* InTransaction);

	/** 解绑角色数据事务接口组件事件，避免 UI 销毁后残留监听。 */
	void UnbindTransaction();

	UFUNCTION()
	void HandleBackpackItemsChanged(const TArray<ULxItemSlotData*>& BackpackItems);

	UFUNCTION()
	void HandleEquipmentSlotsChanged(const TArray<ULxItemSlotData*>& EquipmentSlots);

	/** 当前 UI 展示用的背包槽位缓存，来源于角色数据事务接口组件。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> m_vItemSlotList;

	/** 当前 UI 展示用的装备槽位缓存，来源于角色数据事务接口组件。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> m_vEquipmentSlotList;

	/** 当前装备栏手动布局刷新周期内还没有被蓝图绑定走的槽位。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxItemSlotData>> PendingEquipmentSlotBindingList;

	/** 最近快捷操作结果，可供蓝图绑定提示。 */
	UPROPERTY(BlueprintReadOnly, Category="背包UI|物品操作", meta=(AllowPrivateAccess="true", DisplayName="最近物品操作结果"))
	FLxItemOperationResult LastItemOperationResult;
};
