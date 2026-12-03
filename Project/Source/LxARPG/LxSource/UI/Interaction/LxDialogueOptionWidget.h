#pragma once

#include "CoreMinimal.h"
#include "LxInteractionEntranceEntryWidget.h"
#include "LxDialogueOptionWidget.generated.h"

/** 对话选项复用入口的图标、选中和点击逻辑，子蓝图维护紧凑行布局。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="对话选项条目", Category="交互UI|对话"))
class LXARPG_API ULxDialogueOptionWidget : public ULxInteractionEntranceEntryWidget
{
	GENERATED_BODY()
protected:
	/** 同步显示编号和默认占位图标，释放条目后清空旧状态。 */
	virtual void RefreshOptionPresentation() override;
	/** 前端状态栏，普通选项显示序号，任务选项显示彩色符号。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话选项", DisplayName="选项序号文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueOptionNumber = nullptr;
	/** 尚未制作专属图标时显示的统一菱形占位。 */
	UPROPERTY(BlueprintReadOnly, Category="交互UI|对话选项", DisplayName="默认选项图标", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogueDefaultIcon = nullptr;

private:
	/** 保留蓝图设计的普通序号颜色，供列表条目复用时恢复。 */
	TOptional<FSlateColor> DefaultNumberColor;
};
