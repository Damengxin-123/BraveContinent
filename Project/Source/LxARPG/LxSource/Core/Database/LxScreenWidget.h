#pragma once

#include "Blueprint/UserWidget.h"
#include "LxScreenWidget.generated.h"

/** 普通屏幕界面的共同基类。业务事件保存快照，界面可见后才把快照应用到控件。 */
UCLASS(Blueprintable, DisplayName="普通界面基类")
class LXARPG_API ULxScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 保存最新界面数据后调用。可见时刷新，隐藏时合并为下次显示的一次刷新。 */
	UFUNCTION(BlueprintCallable, Category="界面|更新", meta=(DisplayName="请求刷新界面"))
	void RequestUIRefresh();

	/** 直接打开窗口时立即尝试应用待刷新的快照。 */
	virtual void SetVisibility(ESlateVisibility InVisibility) override;

protected:
	/** 根据已缓存的快照刷新控件，可由 C++ 或蓝图实现。 */
	UFUNCTION(BlueprintNativeEvent, Category="界面|更新", meta=(DisplayName="根据快照刷新界面"))
	void RefreshUIFromSnapshot();
	virtual void RefreshUIFromSnapshot_Implementation();

	/** Slate 控件挂载后可以应用初始化期间收到的快照。 */
	virtual void NativeConstruct() override;

	/** 从等待队列移除已卸载的界面，保留重新挂载时的待刷新标记。 */
	virtual void NativeDestruct() override;

private:
	/** 检查界面自身、所属列表和父容器的实际显示状态。 */
	bool IsUIHierarchyVisible() const;
	/** 尝试消费一次刷新请求，返回是否已经没有待处理工作。 */
	bool TryRefreshUI();
	/** 由共享调度检查父控件被打开的界面，无待刷新控件时停止。 */
	static bool RefreshPendingWidgets(float DeltaSeconds);

	/** 最新快照从上次绘制后已经改变。 */
	bool bRefreshPending = false;
	/** Slate 控件已完成构造。 */
	bool bUIConstructed = false;
	/** 防止蓝图刷新期间重入，新的快照留到下一次处理。 */
	bool bRefreshingUI = false;
};
