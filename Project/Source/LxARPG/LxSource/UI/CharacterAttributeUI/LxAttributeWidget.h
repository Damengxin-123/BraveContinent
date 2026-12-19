#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxAttributeUIData.h"
#include "LxAttributeWidget.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxUITextData;
class ULxAttributeRowWidget;
class UImage;
class UTextBlock;


/**
 * @class ULxAttributeWidget
 * @brief 角色属性全显示界面，用于展示角色的各种属性。
 * 该类继承自ULxUIBaseObject，提供了初始化、重置和更新UI组件的功能。
 * 同时，它还处理属性变化事件，并能够显示角色的属性列表。
 */
UCLASS(Blueprintable, DisplayName="角色属性全显示界面")
class LXARPG_API ULxAttributeWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

public:
	// 更新界面属性，当新角色传入时
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction) override;
	virtual void NativeDestruct() override;

	/** 接收角色数据事务接口组件转发的角色属性变化事件。 */
	UFUNCTION()
	void HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot);

	/** 按属性标签ID获取包含属性名称、分类格式化数值和富文本样式标签的完整可视化文本。 */
	UFUNCTION(BlueprintPure, Category="角色属性", DisplayName="获取属性可视化字符串", meta=(Categories="属性"))
	FText GetAttributeValueStringByIDTag(FGameplayTag InAttributeIDTag) const;

	/** 按属性标签ID获取只读显示数据，供蓝图界面使用。 */
	UFUNCTION(BlueprintCallable, Category="角色属性", DisplayName="获取属性显示数据", meta=(Categories="属性"))
	bool GetAttributeDisplayDataByIDTag(FGameplayTag InAttributeIDTag, FLxAttributeDisplayData& OutAttributeData) const;

	/** 可直接显示在列表中的属性刷新时调用，蓝图中负责更新列表显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="Attribute", DisplayName="属性列表显示更新")
	void OnAttributeListUpdated(const TArray<ULxUITextData*>& AttributeUIDataList);

	/** 主动重新读取已绑定角色的身份和属性数据。 */
	UFUNCTION(BlueprintCallable, Category="角色属性|刷新", meta=(DisplayName="刷新角色属性界面"))
	void RefreshCharacterPresentation();

	/** 获取已分类的详情，不包含上方能力值。 */
	UFUNCTION(BlueprintPure, Category="角色属性|查询", meta=(DisplayName="获取属性分类列表"))
	TArray<FLxAttributeUIGroup> GetAttributeGroups() const { return AttributeGroups; }

	/** 获取上方四项能力值的实际展示内容。 */
	UFUNCTION(BlueprintPure, Category="角色属性|查询", meta=(DisplayName="获取角色能力值列表"))
	TArray<FLxAttributeUIRow> GetAbilityRows() const { return AbilityRows; }

	/** 获取当前角色的种族和性别说明。 */
	UFUNCTION(BlueprintPure, Category="角色属性|查询", meta=(DisplayName="获取角色身份文本"))
	FText GetCharacterIdentityText() const { return IdentityText; }

	/** 子类蓝图可以在更新后添加动画或扩展显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色属性|事件", meta=(DisplayName="角色属性分类更新"))
	void OnAttributeGroupsUpdated(const TArray<FLxAttributeUIRow>& Abilities, const TArray<FLxAttributeUIGroup>& Groups);

	/** 角色身份已从实际角色更新后通知子类蓝图。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色属性|事件", meta=(DisplayName="角色身份显示更新"))
	void OnCharacterIdentityUpdated(const FText& InIdentityText);

	/** 新增属性条目使用的布局蓝图；已有条目保留设计器布局。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色属性|样式", meta=(DisplayName="属性行控件类型"))
	TSubclassOf<ULxAttributeRowWidget> AttributeRowClass;

protected:
	/** 只在面板显示时生成分组、可视属性文本和兼容列表。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 重开或重新挂载时恢复事件订阅并读取最新角色状态。 */
	virtual void NativeConstruct() override;
	/** 角色头像由当前角色提供。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色属性|绑定", meta=(BindWidgetOptional, DisplayName="角色头像图像"))
	TObjectPtr<UImage> CharacterPortraitImage;
	/** 当前角色的种族与性别。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="角色属性|绑定", meta=(BindWidgetOptional, DisplayName="角色身份文本"))
	TObjectPtr<UTextBlock> CharacterIdentityText;

	
private:
	/** 替换数据源时解除旧订阅，再幂等绑定新角色。 */
	void BindTransaction(ULxCharacterDataTransactionComponent* InTransaction);
	/** 卸载时解除事件，不遗留旧角色回调。 */
	void UnbindTransaction();
	/** 通过统一角色数据事务接口取得真实属性快照。 */
	void RefreshAttributeListFromTransaction();
	/** 保留旧蓝图事件接口的兼容数据。 */
	TArray<ULxUITextData*> BuildAttributesUIDataList(const FLxTypedAttributeSnapshot& AttributeSnapshot);
	/** 将分组结果填入现有蓝图条目，只有新增标签才创建条目。 */
	void RefreshGroupedWidgets();
	/** 从数据源拥有者取得头像、种族和性别。 */
	void RefreshCharacterIdentity();
	/** 当前实际订阅的数据源，独立于基类中保留的界面数据源。 */
	UPROPERTY(Transient, VisibleInstanceOnly, meta=(DisplayName="已绑定数据源"), Category="角色属性|缓存")
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> BoundTransaction;
	/** 角色传来的最新原始属性，面板隐藏时也实时覆盖。 */
	UPROPERTY(Transient)
	FLxTypedAttributeSnapshot LatestAttributes;
	/** 角色最新头像。 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LatestPortrait;
	/** 原始属性快照已更新。 */
	bool bAttributeDisplayPending = false;
	/** 角色身份快照已更新。 */
	bool bIdentityDisplayPending = false;
	/** 当前详情分类结果。 */
	UPROPERTY(Transient, VisibleInstanceOnly, meta=(DisplayName="属性分类缓存"), Category="角色属性|缓存")
	TArray<FLxAttributeUIGroup> AttributeGroups;
	/** 当前能力值结果。 */
	UPROPERTY(Transient, VisibleInstanceOnly, meta=(DisplayName="能力值缓存"), Category="角色属性|缓存")
	TArray<FLxAttributeUIRow> AbilityRows;
	/** 当前角色身份文本缓存。 */
	UPROPERTY(Transient, VisibleInstanceOnly, meta=(DisplayName="身份文本缓存"), Category="角色属性|缓存")
	FText IdentityText;
};
