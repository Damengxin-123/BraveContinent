#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "Styling/SlateBrush.h"
#include "LxProfessionEffectLineWidget.generated.h"

/** 单条职业加成控件，原始词条转换为可读文本，具体布局由蓝图子类维护。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="职业加成词条控件")
class LXARPG_API ULxProfessionEffectLineWidget : public ULxScreenWidget
{
	GENERATED_BODY()

public:
	/** 设置真实词条文本，移除富文本样式标签并保留文字、数值和换行。 */
	UFUNCTION(BlueprintCallable, Category="职业UI|加成词条", DisplayName="设置加成词条文本")
	void SetEffectText(const FText& InEffectText);

	/** 设置对应属性的完整图标画刷，保留真实图集区域，缺少图标时保留占位。 */
	UFUNCTION(BlueprintCallable, Category="职业UI|加成词条", DisplayName="设置加成词条图标")
	void SetEffectIcon(const FSlateBrush& InEffectIcon);

	/** 获取已移除样式标签的加成词条文本。 */
	UFUNCTION(BlueprintPure, Category="职业UI|加成词条", DisplayName="获取加成词条文本")
	FText GetEffectText() const { return EffectText; }

	/** 当前词条使用的属性图标画刷，包含纹理与图集区域，仅用于显示当前实例。 */
	UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category="职业UI|加成词条", DisplayName="加成词条图标")
	FSlateBrush EffectIcon;

protected:
	/** 构建时将先前设置的词条内容同步到蓝图中的文字控件。 */
	virtual void NativeConstruct() override;

	/** 蓝图可响应词条内容更新，补充项目需要的视觉状态。 */
	UFUNCTION(BlueprintImplementableEvent, Category="职业UI|加成词条", DisplayName="加成词条文本更新")
	void OnEffectTextUpdated(const FText& InEffectText);

private:
	/** 已移除富文本样式标记的真实词条内容。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="职业UI|加成词条", DisplayName="加成词条文本")
	FText EffectText;

	/** 更新文字、完整图标画刷及无图标标记；蓝图继续控制字体、图标尺寸与留白。 */
	void RefreshEffectPresentation();
};
