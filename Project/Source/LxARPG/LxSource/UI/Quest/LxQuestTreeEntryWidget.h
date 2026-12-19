#pragma once

#include "CoreMinimal.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxQuestTreeEntryWidget.generated.h"

class ULxQuestTreeItemData;

/** 任务树复用行，只刷新真实数据和交互状态，大小与布局均由中文子蓝图维护。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="任务树条目控件")
class LXARPG_API ULxQuestTreeEntryWidget : public ULxScreenWidget, public IUserObjectListEntry
{
	GENERATED_BODY()
public:
	/** 虚拟列表分配任务或系列数据。 */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
	/** 列表选中状态变化后重读业务选中标记。 */
	virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;
	/** 展开变化时更新系列箭头。 */
	virtual void NativeOnItemExpansionChanged(bool bIsExpanded) override;
	/** 归还虚拟行时清除旧数据和表现。 */
	virtual void NativeOnEntryReleased() override;
	/** 同步蓝图提供的文字、色点、选中底色及可选图标。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|任务树", DisplayName="刷新任务树条目")
	void RefreshQuestTreeItem();
	/** 可选行按钮主动触发对应条目，普通行继续使用 TreeView 原生点击。 */
	UFUNCTION(BlueprintCallable, Category="任务UI|任务树", DisplayName="触发当前任务树条目")
	void TriggerQuestTreeItem();
	/** 获取当前复用行绑定的数据。 */
	UFUNCTION(BlueprintPure, Category="任务UI|任务树", DisplayName="获取任务树条目数据")
	ULxQuestTreeItemData* GetQuestTreeItem() const { return ItemData; }

	/** 每一级树层级增加的界面缩进，以 Slate 布局单位配置，不属于物理世界长度。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="任务UI|任务树|外观", DisplayName="单级缩进", meta=(ClampMin="0.0", UIMin="0.0"))
	float DepthIndentation = 18.f;
	/** 可提交任务的状态文字及色点颜色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="任务UI|任务树|外观", DisplayName="可提交状态颜色")
	FLinearColor ReadyStateColor = FLinearColor::FromSRGBColor(FColor(0x60, 0x94, 0x5D));
	/** 进行中任务的状态文字及色点颜色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="任务UI|任务树|外观", DisplayName="进行中状态颜色")
	FLinearColor ProgressStateColor = FLinearColor::FromSRGBColor(FColor(0x43, 0x86, 0xB5));
	/** 已完成任务的状态文字及色点颜色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="任务UI|任务树|外观", DisplayName="已完成状态颜色")
	FLinearColor CompletedStateColor = FLinearColor::FromSRGBColor(FColor(0x87, 0x77, 0x5F));
	/** 未接取静态任务的状态文字及色点颜色。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="任务UI|任务树|外观", DisplayName="未接取状态颜色")
	FLinearColor NotAcceptedStateColor = FLinearColor::FromSRGBColor(FColor(0x99, 0x86, 0x6B));
protected:
	/** 绑定可选行按钮，保留蓝图布局与事件。 */
	virtual void NativeConstruct() override;
	/** 蓝图可补充条目状态动画，原生显示在此事件之后同步。 */
	UFUNCTION(BlueprintImplementableEvent, Category="任务UI|任务树", DisplayName="任务树条目已更新")
	void OnQuestTreeItemUpdated(ULxQuestTreeItemData* Item);
private:
	/** 当前复用行的数据对象，归还复用池后清空。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="任务UI|任务树", DisplayName="当前任务树条目", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxQuestTreeItemData> ItemData;
};
