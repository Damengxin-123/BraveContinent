#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LxAICharacterInfoWidget.generated.h"

class UProgressBar;

/** 放置在游戏场景中的 AI 角色生命条，保留旧版组合蓝图接口。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="AI角色信息界面")
class LXARPG_API ULxAICharacterInfoWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 接收AI当前行为文本，并通知UI蓝图刷新行为显示。 */
	UFUNCTION(BlueprintCallable, Category="场景UI|AI角色信息", DisplayName="更新AI行为文本")
	void UpdateAIBehaviorText(const FString& InBehaviorText);

	/** 接收AI当前生命值百分比，并通知UI蓝图刷新生命值显示。 */
	UFUNCTION(BlueprintCallable, Category="场景UI|AI角色信息", DisplayName="更新AI生命值百分比")
	void UpdateAIHealthPercent(float InHealthPercent);

	/** 根据本地玩家的敌我关系切换头顶血条颜色。 */
	void SetFriendlyHealthBar(bool bFriendly);

	/** 旧版组合蓝图切换为仅显示原生命条。 */
	void SetHealthOnly();

	/** 接收AI受到的伤害数值文本，并通知UI蓝图显示本次伤害。 */
	UFUNCTION(BlueprintCallable, Category="场景UI|AI角色信息", DisplayName="显示AI受到的伤害文本")
	void ShowAIReceivedDamageText(const FString& InDamageText);

protected:
	/** 没有蓝图布局时创建默认生命条。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 行为文本更新时由UI蓝图实现具体文本控件刷新。 */
	UFUNCTION(BlueprintImplementableEvent, Category="场景UI|AI角色信息|事件", DisplayName="AI行为文本更新事件")
	void OnAIBehaviorTextUpdated(const FString& BehaviorText);

	/** 生命值百分比更新时由UI蓝图实现进度条或文本刷新。 */
	UFUNCTION(BlueprintImplementableEvent, Category="场景UI|AI角色信息|事件", DisplayName="AI生命值百分比更新事件")
	void OnAIHealthPercentUpdated(float HealthPercent);

	/** 收到伤害文本时由UI蓝图实现飘字、日志或固定文本显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="场景UI|AI角色信息|事件", DisplayName="AI受到伤害文本事件")
	void OnAIReceivedDamageText(const FString& DamageText);

private:
	/** 仅生命条模式下保留旧蓝图接口，但停用状态和伤害事件。 */
	bool bHealthOnly = false;

	/** 供没有旧版生命条资产的怪物使用的进度条。 */
	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> DefaultHealthBar;

	/** 已应用友方颜色时保留原画刷色，离队后恢复蓝图配色。 */
	TOptional<FSlateColor> OriginalFillTint;

	/** 切换前的进度条颜色乘数，兼容原生和蓝图血条。 */
	FLinearColor OriginalFillColor = FLinearColor::White;

	/** 在界面重建前保存最新生命比例。 */
	float CurrentHealthPercent = 1.00f;
};
