#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxUIManagerTypes.h"
#include "LxUILayerLayout.generated.h"

class UCanvasPanelSlot;
class USizeBox;
class ULxUIManager;

/** 分层布局蓝图的基类。设计器编辑坐标，运行时由总布局器委托现有子管理器控制界面。 */
UCLASS(Blueprintable, meta=(DisplayName="分层UI布局器"), HideCategories=(Input, Interaction, Navigation))
class LXARPG_API ULxUILayerLayout : public ULxScreenWidget
{
	GENERATED_BODY()

public:
	/** 注册本层蓝图中的业务控件。 */
	void RegisterWith(ULxUIManager& Manager);

	/** 取得与动态业务窗口类相同的设计插槽。 */
	const UCanvasPanelSlot* FindDynamicWindowSlot(const UClass* WindowClass) const;

protected:
	/** 设计模式在定位框的 Slate 内显示动态窗口示意，避免将临时控件交给蓝图编辑器。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	/** 决定本布局接入的运行时子管理器。 */
	UPROPERTY(EditDefaultsOnly, Category="分层布局", meta=(DisplayName="界面层"))
	ELxUILayerType LayoutLayer = ELxUILayerType::HUD;

	/** 仅在设计器构造的动态窗口示意；进入游戏后由原业务入口按需创建。 */
	UPROPERTY(EditDefaultsOnly, Category="分层布局", meta=(DisplayName="动态窗口预览类型"))
	TSubclassOf<ULxUIBaseObject> PreviewWindowClass;

	/** 画布插槽决定动态窗口的初始位置，蓝图中可拖动此尺寸框。 */
	UPROPERTY(Transient, meta=(BindWidgetOptional, DisplayName="动态窗口定位"))
	TObjectPtr<USizeBox> WindowPreviewHost;

	/** 保留迁入公共画布的控件引用，Slate 重建时可重新注册。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxUIBaseObject>> LayoutWidgets;
};
