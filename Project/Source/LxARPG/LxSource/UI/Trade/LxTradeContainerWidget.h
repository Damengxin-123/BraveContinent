#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemQuickTransferInterface.h"
#include "LxTradeContainerWidget.generated.h"

class ULxItemSlotData;
class ULxPlayerInteractionModule;
class ULxTradeContainerInteractionComponent;
class UButton;
class UImage;
class UTextBlock;
class UTileView;
class UTexture2D;

UCLASS(Blueprintable, BlueprintType, DisplayName="交易容器界面")
class LXARPG_API ULxTradeContainerWidget : public ULxUIBaseObject, public ILxItemQuickTransferInterface
{
	GENERATED_BODY()

private:
	/** 显示缓存商品、选中项和金币余额。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 在可见窗口中重建商品列表。 */
	void RenderTradeItemList();
	/** 商品快照已变化。 */
	bool bTradeListPending = false;
	/** 背包事件到达时的金币余额。 */
	int64 LatestGold = 0;


public:
	/** 返回当前商城节点地址，商品购买与背包出售共用此交互上下文。 */
	virtual bool GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const override;
	/** 商品格只创建完整实例凭证，库存与金币由服务器买卖模块统一处理。 */
	virtual ULxItemTransferTicket* PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason) override;
	/** 委托交易模块预检当前玩家背包物品的整组出售。 */
	virtual bool CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const override;
	/** 将背包物品快速发送解释为出售请求，保留原有收购业务规则。 */
	virtual bool ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason) override;
	/** 将服务器买卖结果交给蓝图表现。 */
	virtual void NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result) override;
	/** 蓝图可显示交易成功或失败原因，数据仍通过模块事件刷新。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交易UI|物品操作", meta=(DisplayName="交易物品快捷操作完成"))
	void OnItemOperationCompleted(const FLxItemOperationResult& Result);
	/** 保存最近一次买卖结果，方便蓝图查询提示。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="交易UI|物品操作", meta=(DisplayName="最近物品操作结果"))
	FLxItemOperationResult LastItemOperationResult;
	virtual void NativeConstruct() override;
	/** 视口缩放或拖动交易窗口时，为背包保留右侧空间。 */
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	virtual void NativeDestruct() override;
	/** 将统一窗口标题栏的关闭操作转为结束交易交互。 */
	virtual void CloseUIDisplay() override;
	/** 同步真实角色数据并订阅金币变化，不在交易窗口展示背包列表。 */
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* Transaction) override;
	/** 在窗口任意空白处接收背包物品，出售仍交给现有交易模块。 */
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

	/** 选择当前商店的真实商品，空槽位和其他商店的槽位均会被拒绝。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|商品", DisplayName="选择交易商品")
	void SelectTradeSlot(ULxItemSlotData* ItemSlot);
	/** 按原有交易规则购买选中的完整商品组。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|商品", DisplayName="购买选中商品")
	void BuySelectedTradeItem();
	/** 仅购买选中商品一件，有限库存保留剩余数量。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|商品", DisplayName="购买选中商品一件")
	void BuyOneSelectedTradeItem();
	/** 将背包真实槽位整组出售，不需要切换购买或出售模式。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|出售", DisplayName="拖入背包物品出售")
	bool SellDroppedBackpackItem(ULxItemSlotData* ItemSlot);
	/** 根据真实商品、价格和余额更新蓝图布局中的可选控件。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|展示", DisplayName="刷新交易窗口展示")
	void RefreshTradePresentation();
	/** 商人发言由蓝图或交互剧情提供，统一布局只负责显示。 */
	UFUNCTION(BlueprintCallable, Category="交易UI|展示", DisplayName="设置商人介绍")
	void SetMerchantPresentation(const FText& Name, const FText& Greeting, UTexture2D* Portrait);
	/** 选中商品及余额刷新后，蓝图可以补充动画或音效。 */
	UFUNCTION(BlueprintImplementableEvent, Category="交易UI|展示", DisplayName="交易窗口展示更新")
	void OnTradePresentationUpdated();

	UFUNCTION(BlueprintCallable, Category="交易UI", DisplayName="设置玩家交互组件")
	void SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent);

	UFUNCTION(BlueprintCallable, Category="交易UI", DisplayName="设置交易容器组件")
	void SetTradeContainerComponent(ULxTradeContainerInteractionComponent* InTradeContainerComponent);

	UFUNCTION(BlueprintCallable, Category="交易UI", DisplayName="关闭交易交互")
	void CloseTradeInteraction();

	UFUNCTION(BlueprintCallable, Category="交易UI", DisplayName="获取交易物品UI数据列表")
	TArray<UObject*> GetTradeItemUIDataList();

	UFUNCTION(BlueprintImplementableEvent, Category="交易UI", DisplayName="交易物品列表更新")
	void OnTradeItemListUpdated(const TArray<UObject*>& TradeItemUIDataList);

	UFUNCTION(BlueprintImplementableEvent, Category="交易UI", DisplayName="交易容器打开")
	void OnTradeContainerOpened(ULxTradeContainerInteractionComponent* OpenedTradeContainerComponent);

	UFUNCTION(BlueprintImplementableEvent, Category="交易UI", DisplayName="交易容器关闭")
	void OnTradeContainerClosed();

protected:
	/** 商店商品网格，子蓝图负责布局、字号和外观。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商店商品列表", meta=(BindWidgetOptional))
	TObjectPtr<UTileView> TradeGoodsList = nullptr;
	/** 商品详情图标。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品详情图标", meta=(BindWidgetOptional))
	TObjectPtr<UImage> TradeDetailIcon = nullptr;
	/** 商品详情名称。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品详情名称", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeDetailName = nullptr;
	/** 商品详情分类。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品详情分类", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeDetailType = nullptr;
	/** 商品单价，使用商城倍率计算。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品单价文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeUnitPrice = nullptr;
	/** 有限库存数量或无限供应说明。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品库存文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeStockText = nullptr;
	/** 当前完整商品组的总价。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="整组价格文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeTotalPrice = nullptr;
	/** 真实商品描述。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商品描述文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeDescription = nullptr;
	/** 详情区域的整组购买按钮，按当前组的总价独立检查条件。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="整组购买按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> TradePurchaseButton = nullptr;
	/** 单件购买按钮，金币或空间只够一件时仍可以使用。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="购买一件按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> TradePurchaseOneButton = nullptr;
	/** 整组购买按钮的固定文字。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="整组购买按钮文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradePurchaseText = nullptr;
	/** 页脚显示真实持有金币。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="持有金币文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeGoldText = nullptr;
	/** 操作结果或当前商品的购买条件。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="交易状态文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeStatusText = nullptr;
	/** 商人名称。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商人名称文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeMerchantName = nullptr;
	/** 商人发言，右侧不放置购买或出售模式按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商人发言文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TradeMerchantGreeting = nullptr;
	/** 可选真实商人头像，没有头像时显示蓝图中的商店纹章。 */
	UPROPERTY(BlueprintReadOnly, Category="交易UI|布局", DisplayName="商人头像", meta=(BindWidgetOptional))
	TObjectPtr<UImage> TradeMerchantPortrait = nullptr;

private:
	/** 共用购买提交流程，零数量代表整组，正数代表实际购买数量。 */
	void BuySelectedTradeQuantity(int32 Count);
	/** 将网格单击和键盘选择转为商品详情。 */
	void HandleTradeSelection(UObject* ItemData);
	/** 同步余额和购买条件，保持当前商品选择。 */
	void HandleBackpackChanged(const TArray<ULxItemSlotData*>& Slots);
	/** 从选中槽位创建详情，复用真实商品而不创建展示库存。 */
	void PublishTradeItemList();
	/** 选中槽位在库存变化后保持身份；切换商店时清空。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxItemSlotData> SelectedTradeSlot = nullptr;
	/** 订阅的角色数据对象，关闭时完整解除委托。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxCharacterDataTransactionComponent> BoundTradeData = nullptr;
	/** 避免程序同步列表选中状态时递归触发回调。 */
	bool bSynchronizingTradeSelection = false;
	/** 通过公开接口设置的商人名称，避免数据刷新覆盖剧情介绍。 */
	FText MerchantName;
	/** 通过公开接口设置的商人发言。 */
	FText MerchantGreeting;
	/** 商人头像由交互剧情或蓝图提供。 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MerchantPortrait = nullptr;

	/** 打开交易窗口并启用鼠标操作。 */
	void ShowTradeInteraction();
	/** 隐藏窗口并恢复其他窗口需要的输入状态。 */
	void HideTradeInteraction();
	/** 复用统一界面管理器的鼠标状态。 */
	void SetMouseCursorVisible(bool bInVisible);
	/** 监听当前玩家的交易交互事件。 */
	void BindPlayerInteractionComponent();
	/** 解除当前玩家的交互委托。 */
	void UnbindPlayerInteractionComponent();
	/** 订阅商店槽位变化。 */
	void BindTradeContainerComponent();
	/** 解除商店槽位变化监听。 */
	void UnbindTradeContainerComponent();
	/** 从真实商店拉取最新槽位列表。 */
	void RefreshTradeItemList();

	UFUNCTION()
	void HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType);

	UFUNCTION()
	void HandleInteractionCancelled();

	UFUNCTION()
	void HandleTradeSlotListChanged(const TArray<ULxItemSlotData*>& TradeSlots);

	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerInteractionModule> PlayerInteractionComponent = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<ULxTradeContainerInteractionComponent> TradeContainerComponent = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> TradeItemSlotList;
};
