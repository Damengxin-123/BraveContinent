#pragma once

#include "LxAttributeWidget.h"
#include "LxCompactAttributeWidget.generated.h"

/** 左下角角色属性面板，顶部概况固定，分类按钮只切换下方详情。 */
UCLASS(Blueprintable, DisplayName="窄版角色属性界面", HideCategories=(Input, Interaction, Navigation))
class LXARPG_API ULxCompactAttributeWidget : public ULxAttributeWidget
{
	GENERATED_BODY()

public:
	/** 选择要显示的详情分类。 */
	UFUNCTION(BlueprintCallable, Category="角色属性|分类", meta=(DisplayName="切换属性分类", Categories="属性"))
	void SelectCategory(FGameplayTag Category);

protected:
	/** 绑定新蓝图的分类按钮和关闭按钮。 */
	virtual void NativeConstruct() override;
	/** 复用现有属性刷新，再应用当前分类和正式角色昵称。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

private:
	/** 应用下方分类和按钮高亮。 */
	void RefreshCategory();
	/** 选中资源分类。 */
	UFUNCTION()
	void SelectResources();
	/** 选中战斗分类。 */
	UFUNCTION()
	void SelectCombat();
	/** 选中判定分类。 */
	UFUNCTION()
	void SelectChecks();
	/** 选中掉落分类。 */
	UFUNCTION()
	void SelectLoot();
	/** 选中行动分类。 */
	UFUNCTION()
	void SelectMovement();
	/** 选中元素分类。 */
	UFUNCTION()
	void SelectElements();
	/** 选中信仰分类。 */
	UFUNCTION()
	void SelectFaith();
	/** 关闭新属性面板。 */
	UFUNCTION()
	void ClosePanel();
	/** 当前选中的详情分类。 */
	FGameplayTag SelectedCategory;
};
