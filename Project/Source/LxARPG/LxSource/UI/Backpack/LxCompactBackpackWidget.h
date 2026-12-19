#pragma once

#include "LxBackpackWidget.h"
#include "LxCompactBackpackWidget.generated.h"

class UTileView;

/** 窄版背包的表现层，物品与装备操作继续走原背包入口。 */
UCLASS(Blueprintable, DisplayName="窄版背包界面", HideCategories=(Input, Interaction, Navigation))
class LXARPG_API ULxCompactBackpackWidget : public ULxBackpackWidget
{
	GENERATED_BODY()

protected:
	/** 绑定分类按钮并同步选中状态。 */
	virtual void NativeConstruct() override;
	/** 刷新物品列表及分类按钮。 */
	virtual void PresentBackpackItems(const TArray<UObject*>& Items) override;
	/** 按装备部位绑定真实槽位，未配置的格子仅显示占位图。 */
	virtual void PresentEquipmentSlots(const TArray<UObject*>& Slots) override;

private:
	/** 切换至全部物品。 */
	UFUNCTION()
	void SelectAllItems();
	/** 切换至消耗品。 */
	UFUNCTION()
	void SelectConsumables();
	/** 切换至材料。 */
	UFUNCTION()
	void SelectMaterials();
	/** 更新右侧圆形分类按钮的选中色。 */
	void RefreshCategoryButtons();

	/** 承载所有真实背包槽位的虚拟化物品列表。 */
	UPROPERTY(Transient, meta=(BindWidget, DisplayName="背包物品列表"))
	TObjectPtr<UTileView> ItemTiles;
	/** 全部物品按钮。 */
	UPROPERTY(Transient, meta=(BindWidget, DisplayName="全部分类按钮"))
	TObjectPtr<UButton> AllItemsButton;
	/** 消耗品按钮。 */
	UPROPERTY(Transient, meta=(BindWidget, DisplayName="消耗品分类按钮"))
	TObjectPtr<UButton> ConsumablesButton;
	/** 材料按钮。 */
	UPROPERTY(Transient, meta=(BindWidget, DisplayName="材料分类按钮"))
	TObjectPtr<UButton> MaterialsButton;
};
