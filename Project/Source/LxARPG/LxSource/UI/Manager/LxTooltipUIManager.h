#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManagementObject.h"
#include "TimerManager.h"
#include "LxTooltipUIManager.generated.h"

class ULxItemBase;
class ULxItemTooltipWidget;
class ULxUIBaseObject;
class IInputProcessor;

/** 悬浮提示 UI 管理器，负责物品提示等跟随鼠标并进行视口边界修正的界面。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="悬浮提示UI管理器")
class LXARPG_API ULxTooltipUIManager : public ULxUIManagementObject
{
	GENERATED_BODY()

public:
	/** 将当前可见提示原地保留，并创建新的悬浮提示用于后续物品对比。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI|固定", meta=(DisplayName="固定当前物品弹窗"))
	bool PinItemTooltip();

	/** 主界面解绑时释放全部固定窗口，普通物品格子隐藏请求不会调用此入口。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI|固定", meta=(DisplayName="关闭全部固定物品弹窗"))
	void CloseAllPinnedItemTooltips();

	/** 关闭最上方的已固定物品提示窗口。 */
	bool CloseTopPinnedItemTooltip();

	/** 返回保留窗口数量，供蓝图补充对比提示或批量关闭按钮。 */
	UFUNCTION(BlueprintPure, Category="悬浮提示UI|固定", meta=(DisplayName="获取固定物品弹窗数量"))
	int32 GetPinnedTooltipCount() const { return PinnedTooltips.Num(); }

	/** 点击固定弹窗时按当前顺序置顶，不参与业务角色窗口激活。 */
	void ActivatePinnedTooltip(ULxItemTooltipWidget* InTooltip);

	/** 主管理器变更或解绑时清理停留委托和延迟隐藏任务。 */
	virtual void InitializeUIManagement(ULxUIManager* InOwningUIManager) override;

	/** 对象销毁前安全取消计时器并解除弹窗委托。 */
	virtual void BeginDestroy() override;

	/** 设置物品提示 UI 控件。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="设置物品提示UI")
	void SetItemTooltipWidget(ULxItemTooltipWidget* InItemTooltipWidget, bool bInShowCursorWhenVisible = true);

	/** 显示指定物品的提示信息。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="显示物品提示")
	bool ShowItemTooltip(ULxItemBase* InItem, FVector2D InMouseScreenPosition);

	/** 按调用方提供的实际售价显示物品提示。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="显示带价值物品提示")
	bool ShowItemTooltipWithValue(ULxItemBase* InItem, int32 InItemValue, bool bInShowItemValue, FVector2D InMouseScreenPosition);

	/** 根据鼠标屏幕位置更新物品提示位置。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="更新物品提示位置")
	void UpdateItemTooltipPosition(FVector2D InMouseScreenPosition);

	/** 隐藏当前物品提示。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="隐藏物品提示")
	void HideItemTooltip();

	/** 格子离开时延迟隐藏，为鼠标进入可滚动弹窗保留短暂过渡时间。 */
	UFUNCTION(BlueprintCallable, Category="悬浮提示UI", DisplayName="请求延迟隐藏物品提示")
	void RequestHideItemTooltip();

	bool HasVisibleTooltip() const;
	bool ShouldShowCursorForTooltip() const;

	virtual bool ContainsWidget(const ULxUIBaseObject* InWidget) const override;

private:
	/** 安装不依赖键盘焦点的 Alt 按下监听，鼠标仍停在物品格子时也可固定。 */
	void RegisterPinInput();

	/** 移除 Slate 按键监听，避免主界面销毁后留下全局回调。 */
	void UnregisterPinInput();

	/** 收到标题栏主动关闭通知后释放对应窗口并同步鼠标状态。 */
	UFUNCTION(Category="悬浮提示UI|固定", meta=(DisplayName="处理固定物品弹窗关闭"))
	void HandlePinnedTooltipClosed(ULxItemTooltipWidget* Tooltip);

	/** 清理此前安排的延迟隐藏，不影响当前显示及滚动位置。 */
	void CancelHideRequest();

	/** 解除旧弹窗的停留通知，防止替换或销毁后回调。 */
	void UnbindTooltipPointerEvents();

	/** 过渡时间结束后仍未进入弹窗时执行立即隐藏。 */
	void HandleDeferredHide();

	/** 鼠标进入物品弹窗后取消延迟隐藏。 */
	UFUNCTION(Category="悬浮提示UI|交互", meta=(DisplayName="处理弹窗鼠标进入"))
	void HandleTooltipMouseEntered();

	/** 鼠标离开物品弹窗后重新安排延迟隐藏。 */
	UFUNCTION(Category="悬浮提示UI|交互", meta=(DisplayName="处理弹窗鼠标离开"))
	void HandleTooltipMouseLeft();

	/** 按视口可用高度及边距定位弹窗，仅在新物品首次显示时调用。 */
	void UpdateTooltipPosition(ULxUIBaseObject* InWidget, FVector2D InAnchorScreenPosition);

private:
	/** 已固定的独立窗口；每个窗口保留自己的物品、售价及滚动位置。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="悬浮提示UI|固定", meta=(DisplayName="固定物品弹窗列表", AllowPrivateAccess="true"))
	TArray<TObjectPtr<ULxItemTooltipWidget>> PinnedTooltips;

	/** 用弱对象引用转发 Alt 按键的 Slate 输入监听。 */
	TSharedPtr<IInputProcessor> PinInputProcessor;

	/** 当前用于显示物品信息的提示 UI。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxItemTooltipWidget> ItemTooltipWidget = nullptr;

	/** 提示 UI 可见时是否要求主 UI 管理器显示鼠标。 */
	UPROPERTY(Transient)
	bool bShowCursorWhenVisible = true;

	/** 最近显示的物品仅作弱引用缓存，不延长物品生命周期。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="悬浮提示UI|交互", meta=(DisplayName="当前提示物品", AllowPrivateAccess="true"))
	TWeakObjectPtr<ULxItemBase> CurrentTooltipItem;

	/** 鼠标是否已经移入弹窗，进入后不再追随格子的移动事件。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="悬浮提示UI|交互", meta=(DisplayName="鼠标停留弹窗", AllowPrivateAccess="true"))
	bool bPointerOverTooltip = false;

	/** 延迟隐藏的计时器句柄。 */
	FTimerHandle HideTooltipTimer;

	/** 创建计时器的世界，用于管理器解绑后仍能安全清理计时器。 */
	TWeakObjectPtr<UWorld> HideTimerWorld;
};
