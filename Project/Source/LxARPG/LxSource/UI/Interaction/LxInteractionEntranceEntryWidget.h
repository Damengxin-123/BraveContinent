#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateColor.h"
#include "LxARPG/LxSource/UI/Option/LxOptionListItemWidget.h"
#include "LxInteractionEntranceEntryWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;

/** 交互入口专属条目，显示行为图标、名称、业务选中和真实触发键；子蓝图维护布局。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="交互入口图标条目")
class LXARPG_API ULxInteractionEntranceEntryWidget : public ULxOptionListItemWidget
{
	GENERATED_BODY()

public:
	/** 构造完成后同步可选控件，供实际列表和独立预览复用。 */
	virtual void NativeConstruct() override;

protected:
	/** 复用原选项回调处理普通左键点击，不新增交互执行通道。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 原选项蓝图事件完成后刷新入口专属控件，释放时同步清空旧表现。 */
	virtual void RefreshOptionPresentation() override;

	/** 交互行为图标，始终不读取具体物品外观。 */
	UPROPERTY(BlueprintReadOnly, Category="交互入口条目|布局", DisplayName="选项图标控件", meta=(BindWidgetOptional))
	TObjectPtr<UImage> OptionIconImage = nullptr;

	/** 当前交互选项的真实提示文本。 */
	UPROPERTY(BlueprintReadOnly, Category="交互入口条目|布局", DisplayName="选项名称文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> OptionLabelText = nullptr;

	/** 只在业务选中时显示的浅金底色叠层，不包裹实际内容。 */
	UPROPERTY(BlueprintReadOnly, Category="交互入口条目|布局", DisplayName="选项选中底色", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> OptionSelectionBorder = nullptr;

	/** 从生效输入配置读取的触发键文字。 */
	UPROPERTY(BlueprintReadOnly, Category="交互入口条目|布局", DisplayName="选项触发按键文本", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> OptionKeyText = nullptr;

	/** 仅选中行显示的触发键底板，可包裹按键文字。 */
	UPROPERTY(BlueprintReadOnly, Category="交互入口条目|布局", DisplayName="选项触发按键底板", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> OptionKeyBorder = nullptr;

private:
	/** 从蓝图保留普通选项的原颜色，条目复用时恢复。 */
	TOptional<FSlateColor> DefaultLabelColor;
};
