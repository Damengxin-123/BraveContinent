#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionOption.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlModuleBase.h"
#include "LxPlayerInteractionModule.generated.h"

class ULxConfirmDialogWidget;
class ULxInteractableComponent;
class ULxInteractionNode;
class ULxItemTransferInteractionComponent;

/** 玩家操控组件持有的交互 UObject 模块，维护候选队列、选项刷新和多级交互导航。 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced, DisplayName="玩家交互模块")
class LXARPG_API ULxPlayerInteractionModule : public ULxPlayerControlModuleBase
{
	GENERATED_BODY()

public:
	/** 当前显示的入口按界面选择确认，未显示时由交互模块处理。 */
	FSimpleDelegate OnConfirmEntrance;
	/** 初始化交互输入监听。 */
	virtual void InitializeModule(ULxPlayerControlComponent* InOwnerComponent) override;

	/** 清理候选交互对象并释放监听。 */
	virtual void ShutdownModule() override;

	virtual void HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue) override;

	/** 注册交互返回和取消输入。 */
	void InitMonitorRegistration();

	/** 将可交互对象组件加入候选队列。先加入的对象会优先显示。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="添加可交互组件")
	void AddInteractableComponent(ULxInteractableComponent* InInteractableComponent);

	/** 从候选队列移除指定可交互对象组件。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="移除可交互组件")
	void RemoveInteractableComponent(ULxInteractableComponent* InInteractableComponent);

	/** 清空所有候选交互对象，并取消当前交互。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="清空可交互组件")
	void ClearInteractableComponents();

	/** 按进入范围的顺序更新驾驶位及队伍候选，只有候选变化时才刷新界面。 */
	void UpdateCompanionCandidates(const TArray<TWeakObjectPtr<ULxDriverSeatComponent>>& Seats,
		const TArray<TWeakObjectPtr<ALxAICharacter>>& Characters);

	/** 获取当前待交互队列。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="获取待交互队列")
	TArray<ULxInteractableComponent*> GetInteractableQueue() const;

	/** 判断指定可交互组件是否仍在当前角色的交互范围队列中。 */
	UFUNCTION(BlueprintPure, Category="交互", DisplayName="是否在交互范围内")
	bool IsInteractableComponentInRange(const ULxInteractableComponent* InInteractableComponent) const;

	/** 获取当前交互发起流程所处的阶段。 */
	UFUNCTION(BlueprintPure, Category="交互", DisplayName="获取当前交互阶段")
	ELxPlayerInteractionPhase GetInteractionPhase() const { return InteractionPhase; }

	/** 仅在没有进行中的交互时允许通过范围入口发起新交互。 */
	UFUNCTION(BlueprintPure, Category="交互", DisplayName="是否允许选择交互入口")
	bool CanSelectEntranceOption() const { return InteractionPhase == ELxPlayerInteractionPhase::None; }

	/** 刷新入口交互选项，并广播给UI。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="刷新入口选项")
	void RefreshEntranceOptions();

	/** 刷新当前多级交互选项，并广播给UI。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="刷新当前交互选项")
	void RefreshCurrentInteractionOptions();

	/** 按交互树顺序返回当前对象已解锁的配方，材料不足仍可查看。 */
	UFUNCTION(BlueprintCallable, Category="交互|物品制作", DisplayName="获取当前制作配方")
	TArray<ULxItemTransferInteractionComponent*> GetCraftingRecipes();

	/** 使用入口选项数组下标选择一个入口交互。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="按下标选择入口选项")
	void SelectEntranceOptionByIndex(int32 OptionIndex);

	/** 选择并处理一个交互选项。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="选择交互选项")
	void SelectInteractionOption(const FLxInteractionOption& Option);

	/** 激活一个交互选项，并广播给对话、交易等交互UI处理显示或后续逻辑。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="激活交互选项")
	bool ActivateInteractionOption(const FLxInteractionOption& Option);

	/** 返回当前交互节点的上级节点。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="返回上级交互节点")
	void BackToParentInteractionNode();

	/** 取消当前交互并清空当前选项。 */
	UFUNCTION(BlueprintCallable, Category="交互", DisplayName="取消交互")
	void CancelInteraction();

private:
	/** 在选项执行前更新 NPC 朝向，并在结束会话时安排恢复。 */
	void UpdateNpcConversationFacing(ULxInteractableComponent* Interaction, const ULxInteractionNode* Node) const;

public:

	/** 入口选项更新事件，仅供 C++ 监听。 */
	FOnLxInteractionOptionListUpdated OnEntranceOptionsUpdated;

	/** 当前交互选项更新事件，仅供 C++ 监听。 */
	FOnLxInteractionOptionListUpdated OnCurrentInteractionOptionsUpdated;

	/** 交互选项执行事件，仅供 C++ 监听。 */
	FOnLxInteractionOptionExecuted OnInteractionOptionExecuted;

	/** 交互选项激活事件，仅供 C++ 监听。 */
	FOnLxInteractionOptionActivated OnInteractionOptionActivated;

	/** 交互取消事件，仅供 C++ 监听。 */
	FOnLxInteractionCancelled OnInteractionCancelled;

private:
	/** 按进入交互范围顺序保存的候选可交互对象队列。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxInteractableComponent>> InteractableQueue;

	/** 可用驾驶位独立于对话范围，避免大型坐骑被 NPC 距离限制排除。 */
	TArray<TWeakObjectPtr<ULxDriverSeatComponent>> DriverSeats;

	/** 可邀请入队的角色、附近的队友或召唤物。 */
	TArray<TWeakObjectPtr<ALxAICharacter>> PartyCandidates;

	/** 当前正在处理的可交互对象组件。 */
	UPROPERTY()
	TObjectPtr<ULxInteractableComponent> CurrentInteractableComponent = nullptr;

	/** 当前所在的交互树节点。 */
	UPROPERTY()
	TObjectPtr<ULxInteractionNode> CurrentInteractionNode = nullptr;

	/** 最近一次广播给入口UI的选项缓存。 */
	UPROPERTY()
	TArray<FLxInteractionOption> CachedEntranceOptions;

	/** 最近一次广播给多级交互UI的选项缓存。 */
	UPROPERTY()
	TArray<FLxInteractionOption> CachedCurrentOptions;

	/** 当前仅用于驱动普通交互窗口和功能界面切换的流程阶段。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="交互", DisplayName="当前交互阶段",
		meta=(AllowPrivateAccess="true"))
	ELxPlayerInteractionPhase InteractionPhase = ELxPlayerInteractionPhase::None;

    /** 在玩家确认后复用原选项的完整校验及执行路径。 */
    bool ActivateOptionInternal(const FLxInteractionOption& InOption, bool bDeliveryConfirmed);
    /** 打开道具消耗确认框并保存原始会话。 */
    bool RequestDeliveryConfirmation(const FLxInteractionOption& Option, const FText& Message);
    /** 接收确认或取消结果，拒绝已失效的会话。 */
    UFUNCTION()
    void OnDeliveryResponse(bool bConfirmed);
    /** 移除当前交付弹窗并解除回调。 */
    void DismissDeliveryConfirmation();
    /** 当前交付弹窗。 */
    UPROPERTY(Transient)
    TObjectPtr<ULxConfirmDialogWidget> DeliveryDialog;
    /** 等待确认的交付选项。 */
    UPROPERTY(Transient)
    FLxInteractionOption PendingDelivery;
    /** 打开确认框时的父级会话节点。 */
    TWeakObjectPtr<ULxInteractionNode> DeliveryOrigin;
    /** 打开确认框时所属交互树的修订。 */
    int32 DeliveryRevision = INDEX_NONE;

	FLxInteractionOption BuildOption(ULxInteractableComponent* SourceComponent, ULxInteractionNode* Node, bool bIsBackOption = false) const;
	bool ShouldShowInEntranceOptions(const ULxInteractionNode* Node) const;
	bool ValidateInteractionNodePlacement(const ULxInteractionNode* Node) const;
	void BindInteractableComponent(ULxInteractableComponent* InInteractableComponent);
	void UnbindInteractableComponent(ULxInteractableComponent* InInteractableComponent);
	void RemoveInvalidInteractables();

	UFUNCTION()
	void HandleInteractableOptionsChanged();

	/** 玩家任务状态变化后刷新当前范围内的任务交互选项。 */
	UFUNCTION(Category="交互|任务", DisplayName="处理玩家任务进度变化")
	void HandleInteractionRequirementChanged();
};
