#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxAttributeUIData.h"
#include "LxAttributeRowWidget.generated.h"

class UImage;
class UTextBlock;

/** 属性行与能力值格共用的数据逻辑，具体布局由各自的子类蓝图提供。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="角色属性条目控件"))
class LXARPG_API ULxAttributeRowWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 更新当前条目的真实显示数据。 */
	UFUNCTION(BlueprintCallable, Category="角色属性|条目", meta=(DisplayName="设置属性条目数据"))
	void SetAttributeData(const FLxAttributeUIRow& InData);
	/** 查询已绑定的数据，供蓝图扩展样式和提示。 */
	UFUNCTION(BlueprintPure, Category="角色属性|条目", meta=(DisplayName="获取属性条目数据"))
	FLxAttributeUIRow GetAttributeData() const { return Data; }
	/** 数据变化时通知子类蓝图，布局和额外表现可在蓝图中扩展。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色属性|事件", meta=(DisplayName="属性条目数据更新"))
	void OnAttributeDataUpdated(const FLxAttributeUIRow& InData);
	/** 设计器中指定此条目所显示的属性。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="属性标签", Categories="属性"))
	FGameplayTag AttributeTag;
protected:
	/** 设计器和运行时都从同一份数据刷新可选绑定控件。 */
	virtual void NativePreConstruct() override;
	/** 子类蓝图的图标。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色属性|绑定", meta=(BindWidgetOptional, DisplayName="属性图标"))
	TObjectPtr<UImage> AttributeIcon;
	/** 子类蓝图的名称。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色属性|绑定", meta=(BindWidgetOptional, DisplayName="属性名称文本"))
	TObjectPtr<UTextBlock> AttributeNameText;
	/** 子类蓝图的数值。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色属性|绑定", meta=(BindWidgetOptional, DisplayName="属性数值文本"))
	TObjectPtr<UTextBlock> AttributeValueText;
	/** 设计器可配置占位名称和图标，真实数值由角色快照替换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="条目显示数据"))
	FLxAttributeUIRow Data;
private:
	/** 只刷新内容，不改变子类蓝图字体、尺寸和配色。 */
	void RefreshContent();
};
