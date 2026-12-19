#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxConfirmDialogWidget.generated.h"

/** 通用确认框向使用方回传用户决定。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxConfirmationResponse, bool, bConfirmed);

/** 通用二次确认逻辑；窗口外观由子蓝图提供，可用于其他危险操作。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="通用确认弹窗")
class LXARPG_API ULxConfirmDialogWidget : public ULxUIBaseObject
{
	GENERATED_BODY()
public:
	/** 统一标题栏关闭等价于取消，通知宿主恢复窗口操作。 */
	virtual void CloseUIDisplay() override;

	/** 设置本次操作文案并打开，不在弹窗内执行删除业务。 */
	UFUNCTION(BlueprintCallable, Category="界面|确认弹窗", DisplayName="打开确认弹窗")
	void OpenDialog(FText Title, FText Message, FText ConfirmLabel);
	/** 打开只有一个操作按钮的窗口，等待宿主处理完成后关闭。 */
	void OpenRequiredDialog(FText Title, FText Message, FText ConfirmLabel);
    /** 显示任务结果并在确认后自行释放。 */
    void OpenQuestNotice(const FText& Title, const FText& Message);
private:
    /** 结束单按钮任务提示。 */
    UFUNCTION()
    void DismissQuestNotice(bool bConfirmed);
public:

	/** 更新窗口提示，并设置操作按钮是否可用。 */
	void SetDialogStatus(const FText& Message, bool bConfirmEnabled);
	/** 确认当前操作，关闭弹窗后通知宿主。 */
	UFUNCTION(BlueprintCallable, Category="界面|确认弹窗", DisplayName="确认操作")
	void Confirm();
	/** 取消当前操作，不修改任何数据。 */
	UFUNCTION(BlueprintCallable, Category="界面|确认弹窗", DisplayName="取消操作")
	void Cancel();
	/** 供宿主蓝图或原生逻辑接收结果。 */
	UPROPERTY(BlueprintAssignable, Category="界面|确认弹窗", DisplayName="用户已作出决定")
	FLxConfirmationResponse OnResponse;
	/** 供子蓝图补充打开动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面|确认弹窗", DisplayName="确认弹窗已打开")
	void ReceiveDialogOpened();
protected:
	/** 绑定蓝图按钮，不创建布局。 */
	virtual void NativeConstruct() override;
	/** Esc 等价于取消。 */
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	/** 必须由宿主关闭的确认流程。 */
	bool bRequiredResponse = false;
};
