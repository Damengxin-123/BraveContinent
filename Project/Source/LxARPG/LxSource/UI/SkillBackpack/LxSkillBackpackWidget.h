#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxSkillBackpackWidget.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxItemSlotData;
class ULxRuneAssemblerWidget;

/** 角色技能背包界面。通过角色数据事务接口组件获取技能槽位，并通知蓝图刷新显示。 */
UCLASS(Blueprintable, meta=(DisplayName="角色技能背包界面", Category="界面|技能背包"))
class LXARPG_API ULxSkillBackpackWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 根据当前技能槽位快照刷新列表并恢复有效选择。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


public:
	/** 仅为尚未连线的原分类按钮绑定现有筛选接口，已有蓝图处理保持原样。 */
	virtual void NativeConstruct() override;
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction) override;
	virtual void NativeDestruct() override;

	/** 技能背包槽位列表变化时调用，蓝图继承后用传入的数据刷新显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="技能背包UI", DisplayName="技能列表数据更新")
	void OnSkillListUpdated(const TArray<UObject*>& SkillUIDataList);

	/** 获取当前技能背包 UI 数据列表。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI", DisplayName="获取技能栏数据列表")
	TArray<UObject*> GetSkillUIDataList();

	/** 按技能标签筛选显示技能；传入空标签时显示全部技能。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI", DisplayName="按照标签过滤显示技能", meta=(Categories="物品"))
	void SwitchSkillTag(FGameplayTag NewSkillTag);

	/** 获取实际使用的筛选标签，空标签仍表示原来的全部技能列表。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取当前技能分类标签"))
	FGameplayTag GetCurrentSkillCategory() const { return CurrentSkillTagFilter; }

	/** 子类蓝图用此显隐值显示投射物分类的金底与菱形。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取投射物分类选中显隐"))
	ESlateVisibility GetProjectileCategoryVisibility() const { return GetCategoryVisibility(ProjectileCategoryTag); }

	/** 子类蓝图用此显隐值显示范围分类的金底与菱形。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取范围分类选中显隐"))
	ESlateVisibility GetAreaCategoryVisibility() const { return GetCategoryVisibility(AreaCategoryTag); }

	/** 子类蓝图用此显隐值显示光环分类的金底与菱形。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取光环分类选中显隐"))
	ESlateVisibility GetAuraCategoryVisibility() const { return GetCategoryVisibility(AuraCategoryTag); }

	/** 沿用原投射物按钮传入的分类标签，只供选中装饰判断。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="技能背包UI|分类", meta=(DisplayName="投射物分类标签", Categories="物品.技能"))
	FGameplayTag ProjectileCategoryTag;

	/** 沿用原范围按钮传入的分类标签，不改变原有筛选规则。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="技能背包UI|分类", meta=(DisplayName="范围分类标签", Categories="物品.技能"))
	FGameplayTag AreaCategoryTag;

	/** 沿用原光环按钮传入的分类标签，不改变原有筛选规则。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="技能背包UI|分类", meta=(DisplayName="光环分类标签", Categories="物品.技能"))
	FGameplayTag AuraCategoryTag;

	/** 选择技能列表条目并更新右侧详情，也可由蓝图主动调用。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI|详情", meta=(DisplayName="显示技能条目详情"))
	void ShowSkillDetails(UObject* SkillUIData);
	/** 全部分类点击后清除筛选条件。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI|分类", meta=(DisplayName="显示全部技能"))
	void ShowAllSkills() { SwitchSkillTag(FGameplayTag()); }
	/** 全部分类使用独立选中标记。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取全部技能分类显隐"))
	ESlateVisibility GetAllCategoryVisibility() const { return CurrentSkillTagFilter.IsValid() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible; }
	/** 当前筛选结果数量，供蓝图列表页眉绑定。 */
	UFUNCTION(BlueprintPure, Category="技能背包UI|分类", meta=(DisplayName="获取当前技能数量文本"))
	FText GetSkillCountText() const { return FText::FromString(FString::Printf(TEXT("%d 项技能"), SkillSlotList.Num())); }

	/** 从技能背包打开空白符文组装界面。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI|符文", DisplayName="新建自制技能")
	void OpenNewRuneSkill();

	/** 点击已封装的技能后打开对应的编辑草稿。 */
	UFUNCTION(BlueprintCallable, Category="技能背包UI|符文", DisplayName="编辑自制技能")
	bool EditRuneSkill(FGuid RuneSkillId);

protected:
	/** 符文组装界面的布局蓝图，由技能背包蓝图提供。 */
	UPROPERTY(EditDefaultsOnly, Category="技能背包UI|符文", meta=(DisplayName="符文组装界面"))
	TSubclassOf<ULxRuneAssemblerWidget> RuneAssemblerClass;

private:
	/** 在现有角色窗口层显示组装页。 */
	bool OpenRuneAssembler(FGuid Id);

	/** 记住当前组装窗口，防止重复打开。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<ULxRuneAssemblerWidget> ActiveRuneAssembler;

	/** 列表选择变化时转交给详情组件。 */
	void HandleSkillSelectionChanged(UObject* Item);
	/** 列表重建后按槽位恢复选择；筛选移除当前项时清空详情。 */
	void RestoreSkillSelection();
	/** 当前选择的槽位不会随着列表包装对象重建而丢失。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="技能背包UI|详情", meta=(DisplayName="当前详情槽位"))
	TObjectPtr<ULxItemSlotData> SelectedSkillSlot;
	/** 列表重建期间忽略临时空选择事件。 */
	bool bRestoringSkillSelection = false;
	/** 将投射物分类点击转交给已有的标签筛选流程。 */
	UFUNCTION(Category="技能背包UI|分类", meta=(DisplayName="处理投射物分类点击"))
	void HandleProjectileCategoryClicked();
	/** 将范围分类点击转交给已有的标签筛选流程。 */
	UFUNCTION(Category="技能背包UI|分类", meta=(DisplayName="处理范围分类点击"))
	void HandleAreaCategoryClicked();
	/** 将光环分类点击转交给已有的标签筛选流程。 */
	UFUNCTION(Category="技能背包UI|分类", meta=(DisplayName="处理光环分类点击"))
	void HandleAuraCategoryClicked();

	/** 分类装饰直接读取原有筛选状态，未筛选时不伪造某个分类已选中。 */
	ESlateVisibility GetCategoryVisibility(FGameplayTag CategoryTag) const
	{
		return CategoryTag.IsValid() && CurrentSkillTagFilter.MatchesTagExact(CategoryTag)
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}

	/** 绑定当前角色的事务接口组件并立即拉取一次技能数据。 */
	void UpdateSkillBackpack();

	/** 绑定角色数据事务接口组件，技能背包 UI 的数据获取和事件刷新都从这里进入。 */
	void BindTransaction(ULxCharacterDataTransactionComponent* InTransaction);

	/** 解绑角色数据事务接口组件事件，避免 UI 销毁后残留监听。 */
	void UnbindTransaction();

	UFUNCTION()
	void HandleSkillSlotsChanged(const TArray<ULxItemSlotData*>& SkillSlots);

	/** 当前 UI 展示用的技能槽位缓存，来源于角色数据事务接口组件。 */
	UPROPERTY()
	TArray<TObjectPtr<ULxItemSlotData>> SkillSlotList;

	/** 当前技能标签筛选条件，空标签表示显示全部。 */
	UPROPERTY()
	FGameplayTag CurrentSkillTagFilter;
};
