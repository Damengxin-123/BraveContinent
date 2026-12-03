#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxItemTooltipWidget.generated.h"

class ULxItemBase;
class ULxUITextData;
class UDataTable;
class ULxItemTooltipWidget;

/** 物品弹窗鼠标进入或离开的通知，供管理器保持可滚动弹窗的停留状态。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLxTooltipPointerEvent);

/** 物品弹窗主动关闭的通知，用于移除独立保留的对比窗口。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTooltipClosedEvent, ULxItemTooltipWidget*, Tooltip);

/** 按词条逻辑类型拆分后的词条显示数据。 */
struct FLxItemEntryDisplayDataByLogicType
{
	TArray<ULxUITextData*> NormalEntryDataList;
	TArray<ULxUITextData*> BaseEntryDataList;
	TArray<ULxUITextData*> LockedEntryDataList;
	TArray<ULxUITextData*> SpecialEntryDataList;
};

UCLASS(BlueprintType, Blueprintable, DisplayName="物品悬浮信息控件")
class LXARPG_API ULxItemTooltipWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

public:
	/** 用同一稀有度配置同步外边框、内层细边及渐变底色，供子类蓝图预览样式。 */
	UFUNCTION(BlueprintCallable, Category="物品悬浮信息|样式", meta=(DisplayName="刷新物品图标稀有度样式"))
	void RefreshItemIconRarityStyle(ELxItemRarityType InRarity);

	/** 固定状态只开放标题栏拖动及关闭，物品内容和当前滚动位置保持不变。 */
	UFUNCTION(BlueprintCallable, Category="物品悬浮信息|固定", meta=(DisplayName="设置物品弹窗固定状态"))
	void SetTooltipPinned(bool bInPinned);

	/** 查询弹窗是否已被玩家保留用于对比。 */
	UFUNCTION(BlueprintPure, Category="物品悬浮信息|固定", meta=(DisplayName="物品弹窗是否已固定"))
	bool IsTooltipPinned() const { return bTooltipPinned; }

	/** 手动关闭时结束拖动，并通知管理器释放该窗口。 */
	virtual void CloseUIDisplay() override;

	/** 通过项目现有稀有度表驱动图标边框，与原稀有度名称使用相同配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品悬浮信息|样式", meta=(DisplayName="稀有度显示信息表"))
	TObjectPtr<UDataTable> RarityInfoTable = nullptr;

	/** 手动关闭弹窗时广播，不受鼠标离开或延迟隐藏影响。 */
	UPROPERTY(BlueprintAssignable, Category="物品悬浮信息|固定", meta=(DisplayName="物品弹窗已关闭"))
	FLxTooltipClosedEvent OnTooltipClosed;

	/** 蓝图可按固定状态补充动效或提示，布局继续由子类蓝图负责。 */
	UFUNCTION(BlueprintImplementableEvent, Category="物品悬浮信息|固定", meta=(DisplayName="物品弹窗固定状态更新"))
	void OnTooltipPinnedChanged(bool bPinned);

	UFUNCTION(BlueprintCallable, Category="ItemTooltip", DisplayName="设置显示物品信息")
	bool SetDisplayItemLogic(ULxItemBase* InItem);

	UFUNCTION(BlueprintCallable, Category="ItemTooltip", DisplayName="设置显示物品信息和价值")
	bool SetDisplayItemLogicWithValue(ULxItemBase* InItem, int32 InItemValue, bool bInShowItemValue);

	UFUNCTION(BlueprintCallable, Category="ItemTooltip", DisplayName="设置悬浮窗口屏幕位置")
	void SetTooltipScreenPosition(FVector2D InScreenPosition);

	/** 按当前物品的词条分类刷新可见词条和滚动区域。 */
	UFUNCTION(BlueprintCallable, Category="物品悬浮信息|滚动", DisplayName="刷新物品详情滚动内容")
	void RefreshScrollableContent(bool bResetScrollPosition = true);

	/** 按视口可用逻辑高度约束弹窗，固定保留图标、名称与底部售价。 */
	UFUNCTION(BlueprintCallable, Category="物品悬浮信息|滚动", DisplayName="设置物品弹窗高度上限")
	void SetTooltipHeightLimit(float InMaximumHeight);

	/** 鼠标进入弹窗时通知管理器取消延迟隐藏。 */
	UPROPERTY(BlueprintAssignable, Category="物品悬浮信息|交互", meta=(DisplayName="鼠标进入物品弹窗"))
	FLxTooltipPointerEvent OnTooltipMouseEntered;

	/** 鼠标离开弹窗时通知管理器重新判断是否隐藏。 */
	UPROPERTY(BlueprintAssignable, Category="物品悬浮信息|交互", meta=(DisplayName="鼠标离开物品弹窗"))
	FLxTooltipPointerEvent OnTooltipMouseLeft;

	UFUNCTION(BlueprintImplementableEvent, Category="ItemTooltip", DisplayName="显示词条信息")
	void OnItemEntryDisplayUpdated(bool bHasEntry, const TArray<ULxUITextData*>& ItemEntryDataList);

	/** 按普通、基础、锁定、特殊四种词条逻辑类型显示词条信息。 */
	UFUNCTION(BlueprintImplementableEvent, Category="物品悬浮信息", DisplayName="按词条逻辑类型显示词条信息")
	void OnItemEntryDisplayUpdatedByLogicType(
		bool bHasEntry,
		const TArray<ULxUITextData*>& NormalEntryDataList,
		const TArray<ULxUITextData*>& BaseEntryDataList,
		const TArray<ULxUITextData*>& LockedEntryDataList,
		const TArray<ULxUITextData*>& SpecialEntryDataList);

	UFUNCTION(BlueprintImplementableEvent, Category="ItemTooltip", DisplayName="显示物品基础信息")
	void OnItemBaseInformationUpdated(const FLxItemInformationBase& ItemInformation);

	UFUNCTION(BlueprintImplementableEvent, Category="ItemTooltip", DisplayName="更新物品价值")
	void OnItemValueUpdated(int32 ItemValue, bool bShowItemValue);

	UFUNCTION(BlueprintImplementableEvent, Category="ItemTooltip", DisplayName="显示装备信息")
	void OnEquipmentInformationUpdated(const FLxEquipmentInformation& EquipmentInformation);

protected:
	/** 在蓝图控件构造后恢复此前准备的非虚拟词条行。 */
	virtual void NativeConstruct() override;

	/** 固定窗口点击后在其他固定窗口之上显示，便于重叠时阅读及拖动。 */
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 进入弹窗时保持原鼠标事件并广播停留通知。 */
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 离开弹窗时保持原鼠标事件并广播离开通知。 */
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	/** 中段滚动区域最多占用的 Slate 逻辑高度，不随词条数量增长。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="物品悬浮信息|滚动", meta=(DisplayName="滚动区域最大高度", ClampMin="0.00", UIMin="80.00"))
	float MaximumScrollableContentHeight = 280.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="ItemTooltip", DisplayName="当前物品", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxItemBase> m_pCurrentItem = nullptr;

private:
	/** 当前是否保留为独立对比窗口；初始悬浮提示没有关闭按钮且不可拖动。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="物品悬浮信息|固定", meta=(DisplayName="已固定物品弹窗", AllowPrivateAccess="true"))
	bool bTooltipPinned = false;

	/** 同步物品稀有度边框、装备专属区域、描述与售价分隔线。 */
	void RefreshItemPresentation(bool bShowItemValue);

	/** 更新分类词条、分类分隔线和内容滚动范围。 */
	void ApplyEntryPresentation(const FLxItemEntryDisplayDataByLogicType& Entries, bool bResetScrollPosition);

	/** 将当前固定状态同步到复用的通用标题栏。 */
	void RefreshTooltipTitleBar();

	/** 管理器最近提供的视口可用逻辑高度，未提供时使用默认弹窗上限。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="物品悬浮信息|滚动", meta=(DisplayName="当前物品弹窗高度上限", AllowPrivateAccess="true"))
	float CurrentTooltipHeightLimit = 680.0f;

	/** 将分类数据交给蓝图预设的行布局，并根据词条数量切换分区显隐。 */
	void RefreshEntryRows(const TCHAR* SectionName, const TCHAR* SourceListName, const TCHAR* DisplayBoxName,
		const TArray<ULxUITextData*>& Entries);

    /** 更新已有蓝图中的强化文本并隐藏停用的锻造潜能。 */
    void RefreshCraftingInformation();
	/** 构建兼容旧显示事件的完整词条文本列表。 */
	TArray<ULxUITextData*> BuildItemEntryUITextDataList();

	/** 按词条逻辑类型构建词条文本列表。 */
	FLxItemEntryDisplayDataByLogicType BuildItemEntryUITextDataByLogicType();
};
