#pragma once

#include "CoreMinimal.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "GameplayTagContainer.h"
#include "LxCraftingEntryWidget.generated.h"

class UBorder;
class UTextBlock;
class ULxEquipmentCraftingWidget;

/** 打造词条行的只读展示与选中快照，基础词条的下标始终为-1。 */
UCLASS(BlueprintType, meta=(DisplayName="打造词条行数据", Category="装备打造|词条"))
class LXARPG_API ULxCraftingEntryViewData : public UObject
{
    GENERATED_BODY()
public:
    /** 已解析真实数值后的词条名称或完整描述。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="词条名称")
    FText Label;
    /** 可以独立显示的真实属性数值，复杂描述保留在名称中。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="词条数值")
    FText Value;
    /** 原始比例与完整描述用于悬浮说明。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="词条说明")
    FText Description;
    /** 普通词条在真实数组中的下标，不使用筛选或排序后的行号。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="普通词条下标")
    int32 NormalIndex = INDEX_NONE;
    /** 当前行是否为业务选中的普通词条。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="是否选中")
    bool bSelected = false;
    /** 当前装备身份，拒绝其他装备遗留的行点击。 */
    FGuid EquipmentID;
    /** 显示时的词条标识，防止数组变动后选错行。 */
    FGameplayTag EntryID;
    /** 显示时的普通词条总数。 */
    int32 NormalCount = 0;
    /** 词条未经装备强化的生效比例，1.00 表示 100%。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条", DisplayName="词条生效比例")
    float Proportion = 0.f;
    /** 所属窗口不由行数据延长生命周期。 */
    TWeakObjectPtr<ULxEquipmentCraftingWidget> OwnerWindow;
    /** 校验当前装备与行快照后提交选择，不执行打造或扣款。 */
    bool TriggerSelection();
};

/** 普通词条支持点击高亮，基础词条只读；所有布局由子蓝图提供。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="打造词条行", Category="装备打造|词条"))
class LXARPG_API ULxCraftingEntryWidget : public ULxUIBaseObject, public IUserObjectListEntry
{
    GENERATED_BODY()
public:
    /** 列表复用时绑定真实词条的显示数据。 */
    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    /** 初次构造后恢复可选控件的文本和选中状态。 */
    virtual void NativeConstruct() override;
    /** 回收行时清空快照，避免残留点击选项。 */
    virtual void NativeOnEntryReleased() override;
    /** 蓝图按钮或测试可以通过同一入口选择当前普通词条。 */
    UFUNCTION(BlueprintCallable, Category="装备打造|词条", DisplayName="选择本行普通词条")
    void TriggerEntrySelection();
protected:
    /** 普通左键点击仅选择本行，不执行调整或移除。 */
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    /** 子蓝图中的词条名称。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条布局", DisplayName="词条名称文本", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> CraftEntryLabel = nullptr;
    /** 子蓝图中的真实属性值。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条布局", DisplayName="词条数值文本", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> CraftEntryValue = nullptr;
    /** 直接在词条行中显示生效比例，支持超过 100% 的词条。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条布局", DisplayName="词条生效比例文本", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> CraftEntryProportion = nullptr;
    /** 使用同一图形区分静态词条和可选普通词条。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条布局", DisplayName="词条标记", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> CraftEntryGlyph = nullptr;
    /** 当前业务选择的浅金色高亮。 */
    UPROPERTY(BlueprintReadOnly, Category="装备打造|词条布局", DisplayName="选中词条底板", meta=(BindWidgetOptional))
    TObjectPtr<UBorder> CraftEntrySelection = nullptr;
private:
    /** 调整本行显示的真实词条。 */
    UFUNCTION()
    void AdjustRow();
    /** 移除本行显示的真实词条。 */
    UFUNCTION()
    void RemoveRow();
    /** 当前列表绑定的只读快照。 */
    UPROPERTY(Transient, VisibleInstanceOnly, Category="装备打造|运行时", DisplayName="当前词条行数据")
    TObjectPtr<ULxCraftingEntryViewData> EntryData = nullptr;
    /** 根据快照刷新可选控件，不在此创建布局。 */
    void RefreshEntryPresentation();
};
