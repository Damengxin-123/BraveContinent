#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxItemRarityType.h"
#include "LxARPG/LxSource/UI/ItemOperations/LxItemQuickTransferInterface.h"
#include "LxTreasureChestWidget.generated.h"

class ULxItemSlotData;
class ULxPlayerInteractionModule;
class ULxTreasureChestInteractionComponent;
class UTextBlock;
class UTileView;
class ULxConfirmDialogWidget;

/** 宝箱界面基类。监听玩家交互组件，在宝箱节点激活后显示宝箱槽位列表。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="宝箱界面")
class LXARPG_API ULxTreasureChestWidget : public ULxUIBaseObject, public ILxItemQuickTransferInterface
{
	GENERATED_BODY()

private:
	/** 从槽位和搜索进度快照构建宝箱列表。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 最新可见宝箱槽位数量。 */
	int32 RevealedSlotsSnapshot = 0;
	/** 最新宝箱容量。 */
	int32 ChestSlotCountSnapshot = 0;
	/** 尚未发布到界面的搜索进度。 */
	bool bChestProgressPending = false;
	/** 尚未发布到界面的完成通知。 */
	bool bChestCompletionPending = false;


public:
	/** 复用项目现有通用确认界面的蓝图布局。 */
	ULxTreasureChestWidget();
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	/** 当屏幕尺寸改变时同步网格可用高度。 */
	virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;
	/** 统一标题栏关闭时结束拖动，并沿用原有的宝箱交互取消流程。 */
	virtual void CloseUIDisplay() override;

	/** 获取当前宝箱节点的安全取出上下文。 */
	virtual bool GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const override;
	/** 委托宝箱数据模块准备完整物品实例的取出凭证。 */
	virtual ULxItemTransferTicket* PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason) override;
	/** 宝箱仅可取出物品，不接受其他窗口存入。 */
	virtual bool CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const override;
	/** 拒绝存入请求，保证来源物品保持不变。 */
	virtual bool ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, const FLxItemOperationRequest& Request,
		ULxUIBaseObject* SourceWindow, FText& OutReason) override;
	/** 缓存安全取出结果，并转发蓝图反馈事件。 */
	virtual void NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result) override;

	/** 最近一次宝箱快捷操作的结果。 */
	UPROPERTY(BlueprintReadOnly, Category="宝箱UI|物品操作", DisplayName="最近物品操作结果")
	FLxItemOperationResult LastItemOperationResult;
	/** 子类蓝图可根据结果提示失败原因或播放取出表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI|物品操作", DisplayName="物品快捷操作完成")
	void OnItemOperationCompleted(const FLxItemOperationResult& Result);

	/** 设置玩家交互组件，宝箱界面通过它接收宝箱交互节点激活事件。 */
	UFUNCTION(BlueprintCallable, Category="宝箱UI", DisplayName="设置玩家交互组件")
	void SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent);

	/** 设置当前界面持有的宝箱组件，通常由交互节点激活事件自动传入。 */
	UFUNCTION(BlueprintCallable, Category="宝箱UI", DisplayName="设置宝箱组件")
	void SetTreasureChestComponent(ULxTreasureChestInteractionComponent* InTreasureChestComponent);

	/** 返回当前公开格之前正在搜索的进度，供物品格绘制圆环。 */
	UFUNCTION(BlueprintPure, Category="宝箱|搜索", DisplayName="获取当前搜索进度")
	float GetCurrentSearchProgress() const;

	/** 玩家关闭宝箱 UI 时调用，视为取消当前宝箱交互。 */
	UFUNCTION(BlueprintCallable, Category="宝箱UI", DisplayName="关闭宝箱交互")
	void CloseTreasureChestInteraction();

	/** 获取宝箱物品 UI 数据列表，可直接传给 ListView / TileView。 */
	UFUNCTION(BlueprintCallable, Category="宝箱UI", DisplayName="获取宝箱物品UI数据列表")
	TArray<UObject*> GetTreasureChestItemUIDataList();

	/** 统计当前有效非空槽位项数；同一堆叠中的多个物品只算一项。 */
	UFUNCTION(BlueprintPure, Category="宝箱UI|展示", DisplayName="获取宝箱剩余物品项数")
	int32 GetRemainingItemEntryCount() const;

	/** 从真实宝箱槽位同步统计、交互说明和空状态，不创建或调整布局控件。 */
	UFUNCTION(BlueprintCallable, Category="宝箱UI|展示", DisplayName="刷新宝箱界面展示")
	void RefreshTreasureChestPresentation();

	/** 宝箱物品列表刷新时调用，蓝图中负责重建宝箱格子显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI", DisplayName="宝箱物品列表更新")
	void OnTreasureChestItemListUpdated(const TArray<UObject*>& TreasureChestItemUIDataList);

	/** 宝箱被打开时调用，蓝图中可显示界面、播放打开动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI", DisplayName="宝箱打开")
	void OnTreasureChestOpened(ULxTreasureChestInteractionComponent* OpenedTreasureChestComponent);

	/** 宝箱关闭或交互取消时调用，蓝图中可隐藏界面、播放关闭动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI", DisplayName="宝箱关闭")
	void OnTreasureChestClosed();

	/** 宝箱物品获取完成时调用，蓝图中可播放完成表现或隐藏入口。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI", DisplayName="宝箱获取完成")
	void OnTreasureChestCompleted();

	/** 每次搜出一件物品后供蓝图添加高亮或动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI|搜索", DisplayName="搜到宝箱物品")
	void OnChestItemRevealed(int32 SlotIndex, ELxItemRarityType Rarity);

	/** 当前搜索进度变化，可用于蓝图进度条和逐格表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="宝箱UI|搜索", DisplayName="宝箱搜索进度变化")
	void OnChestSearchProgress(int32 RevealedSlots, int32 TotalSlots);

protected:
	/** 可替换通用确认框的宝箱解锁布局。 */
	UPROPERTY(EditDefaultsOnly, Category="宝箱UI|解锁", DisplayName="宝箱解锁窗口")
	TSubclassOf<ULxConfirmDialogWidget> UnlockDialogClass;

	/** 新布局的可选宝箱网格，原生数据更新不再依赖旧布局中的蓝图列表引用。 */
	UPROPERTY(BlueprintReadOnly, Category="宝箱UI|布局", DisplayName="宝箱物品网格", meta=(BindWidgetOptional))
	TObjectPtr<UTileView> ChestItemList = nullptr;

	/** 可选页脚统计，始终显示当前宝箱实际剩余的非空物品项数。 */
	UPROPERTY(BlueprintReadOnly, Category="宝箱UI|布局", DisplayName="剩余物品数量文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RemainingItemsText = nullptr;

	/** 可选交互说明，只描述已经实现的拖拽与快捷取出操作。 */
	UPROPERTY(BlueprintReadOnly, Category="宝箱UI|布局", DisplayName="宝箱交互说明文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> InteractionHintText = nullptr;

	/** 可选空状态提示；当前宝箱没有有效物品时显示。 */
	UPROPERTY(BlueprintReadOnly, Category="宝箱UI|布局", DisplayName="宝箱空状态文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyStateText = nullptr;

private:
	/** 调用现有交互窗口系统打开独立钥匙确认弹窗。 */
	void ShowUnlockPrompt(const FText& Failure = FText::GetEmpty());
	/** 移除当前独立解锁窗口和事件监听。 */
	void RemoveUnlockPrompt();
	/** 处理玩家确认消耗钥匙或取消。 */
	UFUNCTION()
	void HandleUnlockResponse(bool bConfirmed);
	/** 当前服务器拒绝钥匙时重新提示。 */
	void HandleUnlockFailure(AActor* ChestOwner, int32 NodeIndex);
	/** 玩家离开时结束服务端会话。 */
	void EndChestSession();
	/** 根据宝箱锁状态选择解锁或搜索界面。 */
	void RefreshChestPhase();
	/** 根据格子行数与屏幕空间设置窗口高度。 */
	void RefreshChestHeight();
	/** 联机访客从主机状态接收完成事件。 */
	void HandleReplicatedChestState(ELxInteractionDataState State);
	/** 当前独立的解锁弹窗。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxConfirmDialogWidget> UnlockDialog;
	/** 已经向蓝图发出过开启通知。 */
	bool bShowingSearch = false;
	/** 服务器完成钥匙验证之前暂不重复确认。 */
	bool bWaitingUnlockResponse = false;
	/** 记录上次展示的搜索进度，用于播放一次性揭示音效。 */
	int32 LastRevealedSlots = 0;
	/** 缓存上次设置的高度，避免连续重排。 */
	float LastChestHeight = 0.00f;

    /** 取空后延迟到当前物品事务结束再关闭，避免中断最后一次提交。 */
    void QueueCloseIfEmptied();
    /** 清理旧会话的延迟关闭，防止误关随后打开的宝箱。 */
    FTimerHandle EmptyCloseTimer;
    /** 当前会话曾显示有效物品；初次空快照不当作取空。 */
    bool bHasDisplayedItems = false;
	/** 显示宝箱界面，并切换到适合 UI 操作的输入模式。 */
	void ShowTreasureChestInteraction();
	/** 隐藏宝箱界面，并恢复游戏输入模式。 */
	void HideTreasureChestInteraction();
	/** 设置鼠标显示和输入模式。 */
	void SetMouseCursorVisible(bool bInVisible);

	/** 绑定玩家交互组件事件。 */
	void BindPlayerInteractionComponent();
	/** 解绑玩家交互组件事件。 */
	void UnbindPlayerInteractionComponent();
	/** 绑定当前宝箱组件槽位变化和完成事件。 */
	void BindTreasureChestComponent();
	/** 解绑当前宝箱组件事件。 */
	void UnbindTreasureChestComponent();
	/** 从当前宝箱组件拉取槽位并刷新 UI 数据。 */
	void RefreshTreasureChestItemList();
	/** 兼容原蓝图列表事件，再将真实数据写入新布局的独立宝箱网格。 */
	void PublishTreasureChestItemList();

	UFUNCTION()
	void HandleInteractionOptionActivated(const FLxInteractionOption& Option, ELxInteractionActionType InteractionType);

	UFUNCTION()
	void HandleInteractionCancelled();

	UFUNCTION()
	void HandleTreasureChestSlotListChanged(const TArray<ULxItemSlotData*>& TreasureChestSlots);

	UFUNCTION()
	void HandleTreasureChestCompleted();

	/** 当前玩家交互组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxPlayerInteractionModule> PlayerInteractionComponent = nullptr;

	/** 当前宝箱界面正在展示的宝箱组件。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxTreasureChestInteractionComponent> TreasureChestComponent = nullptr;

	/** 当前 UI 显示用宝箱槽位缓存。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> TreasureChestItemSlotList;
};
