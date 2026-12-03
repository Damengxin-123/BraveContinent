#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "LxMonsterCombatWidgets.generated.h"

class UTextBlock;

/** 单独显示在生命条上方的怪物 AI 行为界面。 */
UCLASS(Blueprintable, meta=(DisplayName="怪物行为界面"))
class LXARPG_API ULxMonsterBehaviorWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 更新当前行为名称，并通知蓝图刷新。 */
	UFUNCTION(BlueprintCallable, Category="怪物界面|AI行为", meta=(DisplayName="更新怪物行为"))
	void SetBehaviorText(const FText& Text);

protected:
	/** 未配置蓝图布局时创建默认行为文本。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 供自定义布局同步当前行为名称。 */
	UFUNCTION(BlueprintImplementableEvent, Category="怪物界面|AI行为", meta=(DisplayName="怪物行为更新事件"))
	void OnBehaviorTextChanged(const FText& Text);

	/** 行为文本控件，蓝图可以提供同名控件。 */
	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> BehaviorText;

private:
	/** 保存界面重建时应显示的最新行为。 */
	FText CurrentBehavior;
};

/** 单条受击飘字界面，可由蓝图替换布局。 */
UCLASS(Blueprintable, meta=(DisplayName="怪物伤害飘字"))
class LXARPG_API ULxMonsterDamageWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 使用这次实际承伤的数值、类型和暴击标记刷新飘字。 */
	UFUNCTION(BlueprintCallable, Category="怪物界面|伤害飘字", meta=(DisplayName="更新怪物伤害飘字"))
	void SetDamage(float Amount, FGameplayTag DamageType, bool bCritical);

protected:
	/** 未配置蓝图布局时创建图标和伤害数值。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 供蓝图布局使用实际承伤和完整类型信息。 */
	UFUNCTION(BlueprintImplementableEvent, Category="怪物界面|伤害飘字", meta=(DisplayName="怪物伤害飘字更新事件"))
	void OnDamageChanged(float Amount, FGameplayTag DamageType, bool bCritical);

private:
	/** 将当前数值和配色应用到默认控件或蓝图同名控件。 */
	void RefreshDamageText();

	/** 暴击图标，在暴击时单独显示为金色。 */
	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CriticalIcon;

	/** 元素或特殊伤害图标。 */
	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DamageTypeIcon;

	/** 本次实际承伤数值。 */
	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DamageText;

	/** 保存复用或重建时显示的伤害总值。 */
	float CurrentAmount = 0.00f;

	/** 保存复用或重建时显示的主要特殊伤害类型。 */
	FGameplayTag CurrentDamageType;

	/** 保存复用或重建时显示的暴击标记。 */
	bool bCurrentCritical = false;
};
