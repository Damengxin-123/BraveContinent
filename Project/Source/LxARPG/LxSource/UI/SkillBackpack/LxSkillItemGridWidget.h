#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"
#include "LxSkillItemGridWidget.generated.h"

/** 技能背包专用格子：记录列表的视觉选择，物品操作继续使用通用格子逻辑。 */
UCLASS(Blueprintable, meta=(DisplayName="技能物品格子控件", Category="界面|技能背包"))
class LXARPG_API ULxSkillItemGridWidget : public ULxItemGridWidget
{
	GENERATED_BODY()
protected:
	/** 技能背包使用右侧详情面板，不再显示或更新悬停物品信息弹窗。 */
	virtual bool ShouldShowItemTooltip() const override { return false; }

	/** 在原拖拽流程消费左键前同步列表选择，不改变拖拽、使用和按键释放结果。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/** 单击已封装技能打开编辑，开始拖拽则继续交给快捷栏绑定。 */
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/** 拖拽转交给原物品绑定逻辑。 */
	virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation) override;

	/** 记录本格开始的点击，避免其他控件发起的鼠标抬起打开技能。 */
	bool bRuneClickPending = false;
};
