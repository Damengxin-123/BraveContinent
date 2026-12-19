#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxUITitleBarWidget.generated.h"

class ULxUIBaseObject;
class UButton;
class UTextBlock;

/** 通用界面标题栏控件，负责把拖动和关闭操作转发给目标 UI。 */
UCLASS(Blueprintable, BlueprintType, meta=(DisplayName="界面标题栏控件"))
class LXARPG_API ULxUITitleBarWidget : public ULxScreenWidget
{
	GENERATED_BODY()

public:
	/** 设置标题栏控制的目标 UI 界面；传入空值后自动查找最近的父级窗口。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|目标", DisplayName="设置目标界面")
	void SetTargetUIObject(ULxUIBaseObject* InTargetUIObject);

	/** 获取显式指定的目标 UI，未指定时沿控件层级查找最近的父级窗口。 */
	UFUNCTION(BlueprintPure, Category="界面标题栏|目标", DisplayName="获取目标界面")
	ULxUIBaseObject* GetTargetUIObject() const;

	/** 关闭目标 UI 界面，并通过目标界面内部逻辑同步鼠标显示状态。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|显示", DisplayName="关闭目标界面")
	bool CloseTargetUI();

	/** 设置中文标题和英文副标题，并立即通知子类蓝图更新表现。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|内容", meta=(DisplayName="设置窗口标题内容"))
	void SetTitlePresentation(const FText& InTitle, const FText& InSubtitle);

	/** 获取当前标题，供其他窗口或自定义蓝图布局复用。 */
	UFUNCTION(BlueprintPure, Category="界面标题栏|内容", meta=(DisplayName="获取窗口标题"))
	FText GetWindowTitle() const { return WindowTitle; }

	/** 获取当前英文副标题，未配置时为空文本。 */
	UFUNCTION(BlueprintPure, Category="界面标题栏|内容", meta=(DisplayName="获取窗口英文副标题"))
	FText GetWindowSubtitle() const { return WindowSubtitle; }

	/** 控制组件自己的关闭按钮，实际关闭仍由目标窗口管理。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|显示", meta=(DisplayName="设置标题栏关闭按钮可见"))
	void SetTitleCloseButtonVisible(bool bVisible);

	/** 单独启停标题栏拖动，供悬浮提示在固定后开放窗口操作。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|拖动", meta=(DisplayName="设置标题栏允许拖动"))
	void SetTitleDragEnabled(bool bEnabled);

	/** 根据当前配置刷新可选绑定控件，并向蓝图发送显示事件。 */
	UFUNCTION(BlueprintCallable, Category="界面标题栏|显示", meta=(DisplayName="刷新窗口标题表现"))
	void RefreshTitlePresentation();

	/** 子类蓝图接收标题和关闭可见性，支持在设计器中扩展动效与布局。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面标题栏|事件", meta=(DisplayName="窗口标题内容更新"))
	void OnTitlePresentationUpdated(const FText& Title, const FText& Subtitle, bool bCloseVisible);

	/** 关闭操作完成后通知蓝图；未找到目标窗口时返回失败状态。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面标题栏|事件", meta=(DisplayName="窗口标题关闭完成"))
	void OnTargetCloseCompleted(bool bClosed);

protected:
	/** 设计器和运行时使用相同的标题数据刷新入口。 */
	virtual void NativePreConstruct() override;
	/** 绑定组件自身的关闭按钮，不要求每个窗口重复接线。 */
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void NativeDestruct() override;

protected:
	/** 组件显示的中文标题，由使用该组件的窗口实例配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="界面标题栏|内容", meta=(DisplayName="窗口标题"))
	FText WindowTitle;

	/** 可选的英文副标题，留空时隐藏对应文本控件。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="界面标题栏|内容", meta=(DisplayName="窗口英文副标题"))
	FText WindowSubtitle;

	/** 是否显示组件内部的关闭按钮。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="界面标题栏|显示", meta=(DisplayName="显示关闭按钮"))
	bool bShowTitleCloseButton = true;

	/** 可选标题文本；控件布局与美术样式由子类蓝图提供。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="界面标题栏|绑定", meta=(BindWidgetOptional, DisplayName="窗口标题文本"))
	TObjectPtr<UTextBlock> WindowTitleText = nullptr;

	/** 可选英文副标题文本；空副标题自动折叠。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="界面标题栏|绑定", meta=(BindWidgetOptional, DisplayName="窗口英文副标题文本"))
	TObjectPtr<UTextBlock> WindowSubtitleText = nullptr;

	/** 可选关闭按钮；由原生类统一绑定到目标窗口关闭接口。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="界面标题栏|绑定", meta=(BindWidgetOptional, DisplayName="窗口关闭按钮"))
	TObjectPtr<UButton> WindowCloseButton = nullptr;

	/** 是否允许标题栏拖动目标 UI。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="界面标题栏|拖动", meta=(DisplayName="是否允许拖动"))
	bool bEnableDrag = true;

	/** 当前是否正在通过标题栏拖动目标 UI。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="界面标题栏|拖动", meta=(DisplayName="是否正在拖动标题栏"))
	bool bIsDraggingTitleBar = false;

	/** 显式指定的目标 UI；为空时根据当前控件层级自动解析，不缓存父窗口。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="界面标题栏|目标", meta=(DisplayName="目标界面"))
	TObjectPtr<ULxUIBaseObject> TargetUIObject = nullptr;

private:
	/** 将组件关闭按钮点击转发到已有的目标窗口关闭流程。 */
	UFUNCTION(Category="界面标题栏|内部", meta=(DisplayName="处理窗口关闭按钮点击"))
	void HandleWindowCloseButtonClicked();

	/** 结束本次标题栏拖动，并清理拖动开始时记录的窗口引用。 */
	void EndTitleBarDrag();

	/** 本次拖动开始时的目标窗口，避免重新挂载或修改目标后拖动其他窗口。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="界面标题栏|拖动", meta=(DisplayName="当前拖动界面"))
	TWeakObjectPtr<ULxUIBaseObject> DragTargetUIObject;
};
