#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemQuickTransferInterface.h"
#include "LxWarehouseWidget.generated.h"

class ULxItemSlotData;
class ULxPlayerInteractionModule;
class ULxWarehouseInteractionComponent;
class UButton;
class UImage;
class UTextBlock;
class UTileView;

/** 仓库界面基类。监听玩家交互组件，并在仓库节点被激活后显示当前仓库槽位。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="仓库界面")
class LXARPG_API ULxWarehouseWidget : public ULxUIBaseObject, public ILxItemQuickTransferInterface
{
	GENERATED_BODY()

private:
	/** 根据缓存仓库槽位更新列表和所选物品。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


public:
	/** 返回当前打开的仓库功能节点上下文。 */
	virtual bool GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const override;
	/** 对真实来源格子准备安全提取。 */
	virtual ULxItemTransferTicket* PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason) override;
	/** 由仓库模块检查整堆接收条件。 */
	virtual bool CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const override;
	/** 将通用接收请求转交权威数据操作入口。 */
	virtual bool ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason) override;
	/** 通知仓库蓝图播放结果表现。 */
	virtual void NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result) override;
	/** 失败提示由蓝图实现，数量仍从数据模块事件刷新。 */
	UFUNCTION(BlueprintImplementableEvent, Category="仓库UI|物品操作", meta=(DisplayName="仓库物品快捷操作完成"))
	void OnItemOperationCompleted(const FLxItemOperationResult& Result);
	virtual void NativeConstruct() override;
	/** 窗口显示期间适配视口，避免仓库越过背包左边缘。 */
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	virtual void NativeDestruct() override;
	/** 统一标题栏关闭时结束窗口拖动，并通过原流程取消仓库交互。 */
	virtual void CloseUIDisplay() override;

	/** 设置玩家交互组件，仓库界面通过它接收仓库交互节点激活事件。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI", DisplayName="设置玩家交互组件")
	void SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent);

	/** 设置当前界面持有的仓库组件，通常由交互节点激活事件自动传入。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI", DisplayName="设置仓库组件")
	void SetWarehouseComponent(ULxWarehouseInteractionComponent* InWarehouseComponent);

	/** 玩家关闭仓库 UI 时调用，视为取消当前仓库交互。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI", DisplayName="关闭仓库交互")
	void CloseWarehouseInteraction();

	/** 获取仓库物品 UI 数据列表，可直接传给 ListView / TileView。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI", DisplayName="获取仓库物品UI数据列表")
	TArray<UObject*> GetWarehouseItemUIDataList();

	/** 获取当前仓库有效非空槽位数量，堆叠数量不重复占格。 */
	UFUNCTION(BlueprintPure, Category="仓库UI|展示", DisplayName="获取仓库已用槽位数")
	int32 GetWarehouseUsedSlotCount() const;

	/** 获取当前真实仓库的全部槽位数，不读取玩家背包容量。 */
	UFUNCTION(BlueprintPure, Category="仓库UI|展示", DisplayName="获取仓库容量")
	int32 GetWarehouseCapacity() const;

	/** 同步仓库容量、交互提示及空状态，布局和字体仍由子蓝图维护。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI|展示", DisplayName="刷新仓库界面展示")
	void RefreshWarehousePresentation();

	/** 按类型、品质和名称整理当前显示，空格置后；不移动真实槽位或合并物品。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI|展示", DisplayName="整理仓库显示")
	void SortWarehouseDisplay();

	/** 选择当前仓库的真实有效槽位，仅更新物品简要显示，不执行存取。 */
	UFUNCTION(BlueprintCallable, Category="仓库UI|选择", DisplayName="选择仓库物品槽位")
	void SelectWarehouseSlot(ULxItemSlotData* ItemSlot);

	/** 获取简要区正在展示的真实仓库槽位，空仓库返回空。 */
	UFUNCTION(BlueprintPure, Category="仓库UI|选择", DisplayName="获取选中仓库槽位")
	ULxItemSlotData* GetSelectedWarehouseSlot() const { return SelectedWarehouseSlot; }

	/** 仓库物品列表刷新时调用，蓝图中负责重建仓库格子显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="仓库UI", DisplayName="仓库物品列表更新")
	void OnWarehouseItemListUpdated(const TArray<UObject*>& WarehouseItemUIDataList);

	/** 仓库被打开时调用，蓝图中可显示界面、播放打开动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="仓库UI", DisplayName="仓库打开")
	void OnWarehouseOpened(ULxWarehouseInteractionComponent* OpenedWarehouseComponent);

	/** 仓库关闭或交互取消时调用，蓝图中可隐藏界面、播放关闭动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="仓库UI", DisplayName="仓库关闭")
	void OnWarehouseClosed();

protected:
	/** 新布局的仓库网格，由原生数据刷新直接填入全部真实槽位。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库物品网格", meta=(BindWidgetOptional))
	TObjectPtr<UTileView> StorageItemList = nullptr;

	/** 仅显示当前仓库占用与容量的可选文本。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库容量文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageCapacityText = nullptr;

	/** 描述拖拽、快捷存取及拆分操作的可选说明。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库交互说明文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageHintText = nullptr;

	/** 当前仓库没有有效物品时显示的可选空状态。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库空状态文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageEmptyText = nullptr;

	/** 可选整理按钮，整理能力由仓库的公开界面接口提供。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库整理按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> StorageSortButton = nullptr;

	/** 选中物品的可选简要图标，未选择时折叠图标本身。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库选中物品图标", meta=(BindWidgetOptional))
	TObjectPtr<UImage> StorageSelectedIcon = nullptr;

	/** 选中物品名称，空仓库使用未选择提示。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库选中物品名称", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageSelectedNameText = nullptr;

	/** 选中物品的真实描述或未选择说明。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库选中物品描述", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageSelectedDescriptionText = nullptr;

	/** 选中物品的真实数量，未选择时清空。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|布局", DisplayName="仓库选中物品数量", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StorageSelectedCountText = nullptr;

private:
	/** 显示仓库界面，并切换到适合 UI 操作的输入模式。 */
	void ShowWarehouseInteraction();
	/** 隐藏仓库界面，并恢复游戏输入模式。 */
	void HideWarehouseInteraction();
	/** 设置鼠标显示和输入模式。 */
	void SetMouseCursorVisible(bool bInVisible);

	/** 绑定玩家交互组件事件。 */
	void BindPlayerInteractionComponent();
	/** 解绑玩家交互组件事件。 */
	void UnbindPlayerInteractionComponent();
	/** 绑定当前仓库组件槽位变化事件。 */
	void BindWarehouseComponent();
	/** 解绑当前仓库组件槽位变化事件。 */
	void UnbindWarehouseComponent();
	/** 从当前仓库组件拉取槽位并刷新 UI 数据。 */
	void RefreshWarehouseItemList();
	/** 保留旧列表蓝图事件，再将当前真实槽位发布到独立的新网格。 */
	void PublishWarehouseItemList();
	/** 将列表点击或键盘选择转交真实槽位选择，忽略原生同步期间的回调。 */
	void HandleStorageItemSelected(UObject* ItemData);

	UFUNCTION()
	void HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType);

	UFUNCTION()
	void HandleInteractionCancelled();

	UFUNCTION()
	void HandleWarehouseSlotListChanged(const TArray<ULxItemSlotData*>& WarehouseSlots);

	/** 当前玩家交互组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerInteractionModule> PlayerInteractionComponent = nullptr;

	/** 当前仓库界面正在展示的仓库组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxWarehouseInteractionComponent> WarehouseComponent = nullptr;

	/** 当前 UI 显示用仓库槽位缓存。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> WarehouseItemSlotList;

	/** 本次打开是否按类型和品质显示，状态刷新时保留，切换仓库时重置。 */
	bool bSortedStorageDisplay = false;

	/** 按槽位身份保持选中物品，库存变化使其失效时再选择首个有效项。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="仓库UI|选择", DisplayName="选中仓库槽位", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxItemSlotData> SelectedWarehouseSlot = nullptr;

	/** 防止将选中状态写回列表时重入选择回调。 */
	bool bSynchronizingStorageSelection = false;

	/** 最近操作结果，可供蓝图绑定提示。 */
	UPROPERTY(BlueprintReadOnly, Category="仓库UI|物品操作", meta=(AllowPrivateAccess="true", DisplayName="最近物品操作结果"))
	FLxItemOperationResult LastItemOperationResult;
};
