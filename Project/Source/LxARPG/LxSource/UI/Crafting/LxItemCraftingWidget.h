#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxItemCraftingWidget.generated.h"

class ALxPlayerController;
class UButton;
class UEditableTextBox;
class UScrollBox;
class UTextBlock;
class ULxItemCraftingWidget;
class ULxItemGridWidget;
class ULxItemSlotData;
class ULxItemTransferInteractionComponent;
class ULxPlayerInteractionModule;
struct FLxInteractionOption;

/** 配方和材料共用的只读物品行，只有配方行接受选择。 */
UCLASS(Blueprintable, DisplayName="物品制作条目")
class LXARPG_API ULxItemCraftingRowWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 指定静态物品和行用途，不创建或引用真实背包槽位。 */
	void SetItem(FGameplayTag ItemID, ULxItemCraftingWidget* Window, ULxItemTransferInteractionComponent* Recipe);
	/** 更新文字、材料不足颜色和选中标记。 */
	void UpdateCount(const FText& Count, bool bShortage, bool bSelected);
	/** 获取格子显示的物品名，用于产出标题。 */
	FText GetItemName() const;
private:
	/** 复用背包格子蓝图的图标和品质边框。 */
	UPROPERTY(meta=(BindWidget, DisplayName="物品格子"))
	TObjectPtr<ULxItemGridWidget> Grid;
	/** 图标右侧的物品名称。 */
	UPROPERTY(meta=(BindWidget, DisplayName="物品名称"))
	TObjectPtr<UTextBlock> NameText;
	/** 单次产出，或材料需求量和持有量。 */
	UPROPERTY(meta=(BindWidget, DisplayName="物品数量"))
	TObjectPtr<UTextBlock> CountText;
	/** 允许点击整行选择配方。 */
	UPROPERTY(meta=(BindWidget, DisplayName="选择配方"))
	TObjectPtr<UButton> SelectButton;
	/** 选中行的高亮装饰。 */
	UPROPERTY(meta=(BindWidget, DisplayName="选中标记"))
	TObjectPtr<UWidget> SelectedMarker;
	/** 数量文字在蓝图中设置的正常颜色。 */
	FSlateColor CountColor;
	/** 当前预览的物品，数量变化时不重复加载图标。 */
	FGameplayTag DisplayedItem;
	/** 接收选择的制作窗口。 */
	TWeakObjectPtr<ULxItemCraftingWidget> OwnerWindow;
	/** 本行代表的配方，材料行为空。 */
	TWeakObjectPtr<ULxItemTransferInteractionComponent> RowRecipe;
	/** 将配方行点击交给窗口。 */
	UFUNCTION()
	void HandleSelect();
};

/** NPC 配方制作窗口，布局由控件蓝图负责，结算由交互模块负责。 */
UCLASS(Blueprintable, DisplayName="物品制作界面")
class LXARPG_API ULxItemCraftingWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 尚未显示的制作结果。 */
	TOptional<bool> CompletionSuccess;


private:
	/** 把最新交互配方、背包和制作状态显示到界面。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 由交互管理器启用或撤销当前制作会话。 */
	void SetCraftingPlayer(ULxPlayerInteractionModule* Player);
	/** 绑定制作按钮、数量输入和正常文字样式。 */
	virtual void NativeOnInitialized() override;
	/** 窗口卸载时解除会话、背包和业务结果监听。 */
	virtual void NativeDestruct() override;

	/** 从当前 NPC 的有效配方中选择目标，切换时重置数量为一。 */
	UFUNCTION(BlueprintCallable, Category="物品制作", DisplayName="选择制作配方")
	void SelectRecipe(ULxItemTransferInteractionComponent* Recipe);
	/** 设置制作份数并同步输入框。 */
	UFUNCTION(BlueprintCallable, Category="物品制作", DisplayName="设置制作数量")
	void SetCraftQuantity(int32 Quantity);
	/** 重新核对配方资格、背包余额和当前报价。 */
	UFUNCTION(BlueprintCallable, Category="物品制作", DisplayName="刷新物品制作")
	void RefreshCrafting();
	/** 提交当前配方和数量，服务端按真实库存重新校验。 */
	UFUNCTION(BlueprintCallable, Category="物品制作", DisplayName="制作选中物品")
	void CraftSelectedRecipe();
	/** 蓝图可在此更新额外说明和可制作状态。 */
	UFUNCTION(BlueprintImplementableEvent, Category="物品制作", DisplayName="物品制作预览更新")
	void OnCraftingUpdated(bool bCanCraft);
	/** 蓝图可在此播放制作结果反馈。 */
	UFUNCTION(BlueprintImplementableEvent, Category="物品制作", DisplayName="物品制作完成")
	void OnCraftingCompleted(bool bSuccess, const FText& Message);

	/** 当前选择的 NPC 配方。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="物品制作", DisplayName="选中配方")
	TObjectPtr<ULxItemTransferInteractionComponent> SelectedRecipe;
	/** 制作份数，零表示输入尚未完成或无效。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="物品制作", DisplayName="制作数量")
	int32 CraftQuantity = 1;
protected:
	/** 左右列表复用的条目布局蓝图。 */
	UPROPERTY(EditDefaultsOnly, Category="物品制作|布局", DisplayName="制作条目")
	TSubclassOf<ULxItemCraftingRowWidget> RowClass;
	/** 当前 NPC 可提供的配方。 */
	UPROPERTY(meta=(BindWidget, DisplayName="配方列表"))
	TObjectPtr<UScrollBox> RecipeList;
	/** 从上到下排列的材料。 */
	UPROPERTY(meta=(BindWidget, DisplayName="材料列表"))
	TObjectPtr<UScrollBox> MaterialList;
	/** 所选物品名和本次总产量。 */
	UPROPERTY(meta=(BindWidget, DisplayName="制作产出"))
	TObjectPtr<UTextBlock> ProductText;
	/** 本次金币费用及玩家余额。 */
	UPROPERTY(meta=(BindWidget, DisplayName="所需金币"))
	TObjectPtr<UTextBlock> GoldText;
	/** 显示预检原因、等待状态和结算结果。 */
	UPROPERTY(meta=(BindWidget, DisplayName="制作反馈"))
	TObjectPtr<UTextBlock> StatusText;
	/** 正整数份数输入框。 */
	UPROPERTY(meta=(BindWidget, DisplayName="制作数量输入"))
	TObjectPtr<UEditableTextBox> QuantityInput;
	/** 执行批量制作。 */
	UPROPERTY(meta=(BindWidget, DisplayName="制作按钮"))
	TObjectPtr<UButton> CraftButton;
private:
	/** 提供当前 NPC 配方的交互模块。 */
	TWeakObjectPtr<ULxPlayerInteractionModule> CraftingPlayer;
	/** 提供结算反馈和请求状态的控制器。 */
	TWeakObjectPtr<ALxPlayerController> Controller;
	/** 正在监听的角色背包数据。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> Inventory;
	/** 当前配方顺序，库存变化时保持选择与滚动位置。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxItemTransferInteractionComponent>> Recipes;
	/** 金币文字在蓝图中设置的正常颜色。 */
	FSlateColor GoldColor;
	/** 保留反馈，避免后到的库存复制覆盖结算消息。 */
	FText Feedback;
	/** 复用列表行，必要时才创建新行。 */
	ULxItemCraftingRowWidget* GetRow(UScrollBox* List, int32 Index);
	/** 更新材料、金额、总产量和按钮状态。 */
	void RefreshQuote();
	/** 输入过程也更新报价，无效输入不能提交。 */
	UFUNCTION()
	void HandleQuantityChanged(const FText& Text);
	/** 背包变动后同步材料、余额和配方资格。 */
	void HandleBackpackChanged(const TArray<ULxItemSlotData*>& Slots);
	/** 当前交互选项变化后重新列出可用配方。 */
	void HandleOptionsChanged(const TArray<FLxInteractionOption>& Options);
	/** 只展示属于当前选择的结果。 */
	void HandleCompleted(ULxItemTransferInteractionComponent* Recipe, bool bSuccess, const FText& Message);
};
