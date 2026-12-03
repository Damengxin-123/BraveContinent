#pragma once

#include "CoreMinimal.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxProfessionListItemWidget.generated.h"

class ULxProfessionListItemUIData;

/** 职业列表项控件，用于在 ListView 中显示单个职业。 */
UCLASS(BlueprintType, Blueprintable, DisplayName="职业列表项控件")
class LXARPG_API ULxProfessionListItemWidget : public ULxUIBaseObject, public IUserObjectListEntry
{
	GENERATED_BODY()

public:
	/** ListView 设置列表项对象时刷新职业列表项显示数据。 */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	/** ListView 选中状态变化时刷新职业列表项选中显示。 */
	virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;

	/** 鼠标按下时请求选中当前职业列表项。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 获取当前绑定的职业列表项数据。 */
	UFUNCTION(BlueprintPure, Category="职业UI|列表项", DisplayName="获取职业列表项数据")
	ULxProfessionListItemUIData* GetProfessionListItemData() const { return ProfessionListItemData; }

	/** 按当前真实数据刷新图标、名称、等级、学习状态及选中高亮，保持子类蓝图的字体样式。 */
	UFUNCTION(BlueprintCallable, Category="职业UI|列表项", DisplayName="刷新职业列表项显示")
	void RefreshProfessionListItemPresentation();

	/** 每次调用都向数据对象请求选中职业并刷新显示，支持重复点击当前职业。 */
	UFUNCTION(BlueprintCallable, Category="职业UI|列表项", DisplayName="请求选中当前职业条目")
	void RequestSelectCurrentProfession();

	/** 已学习职业的学习状态文字颜色，由子类蓝图默认值统一配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|列表项|样式", DisplayName="已学习状态文字颜色")
	FLinearColor LearnedStateColor = FLinearColor::FromSRGBColor(FColor(0x60, 0x94, 0x5D));

	/** 尚未学习职业的学习状态文字颜色，由子类蓝图默认值统一配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="职业UI|列表项|样式", DisplayName="尚未学习状态文字颜色")
	FLinearColor UnlearnedStateColor = FLinearColor::FromSRGBColor(FColor(0x87, 0x77, 0x5F));

protected:
	/** 重新构造列表项时恢复当前数据对应的显示内容。 */
	virtual void NativeConstruct() override;

	/** 蓝图刷新职业列表项显示时调用。 */
	UFUNCTION(BlueprintImplementableEvent, Category="职业UI|列表项", DisplayName="职业列表项显示更新")
	void OnProfessionListItemUpdated(ULxProfessionListItemUIData* InProfessionListItemData);

	/** 蓝图刷新职业列表项选中状态显示时调用。 */
	UFUNCTION(BlueprintImplementableEvent, Category="职业UI|列表项", DisplayName="职业列表项选中状态更新")
	void OnProfessionListItemSelectedStateUpdated(ULxProfessionListItemUIData* InProfessionListItemData, bool bInSelected);

private:
	/** 仅切换子类蓝图提供的选中边框可见性，不覆盖其颜色或布局。 */
	void RefreshSelectedEffect(bool bIsSelected);

	/** 当前绑定的职业列表项数据。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxProfessionListItemUIData> ProfessionListItemData = nullptr;
};
