#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxRestWidget.generated.h"

class UButton;
class UTextBlock;

/** 休息加速入口的逻辑基类，位置和样式由界面蓝图布置。 */
UCLASS(Blueprintable, meta=(DisplayName="休息界面", Category="交互"))
class LXARPG_API ULxRestWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 最近一次休息状态是否加速时间。 */
	bool bAccelerationSnapshot = false;
	/** 改键事件发生时的交互键。 */
	FKey InteractionKeySnapshot;


private:
	/** 显示休息倍率和当前交互键。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


public:
	/** 绑定角色休息事务，不依赖旧组件。 */
	void SetRestData(class ULxCharacterDataTransactionComponent* Data);
	/** 根据最新倍率和改键状态更新按钮文案。 */
	void RefreshRestStatus();
	/** 注册交互键并绑定布局中的按钮。 */
	virtual void NativeConstruct() override;
	/** 清理改键监听和按钮事件。 */
	virtual void NativeDestruct() override;
	/** 接收现有可改键的交互操作。 */
	virtual bool HandleInputEvent(ELxInputActionID InputID, const FLxInputValue& Value) override;

protected:
	/** 蓝图可根据当前加速状态更新其他表现。 */
	UFUNCTION(BlueprintImplementableEvent, Category="休息|界面", meta=(DisplayName="休息加速状态更新"))
	void OnRestStatusChanged(bool bAccelerated);

	/** 由布局蓝图提供的加速按钮。 */
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget, DisplayName="加速按钮"), Category="休息|界面")
	TObjectPtr<UButton> AccelerationButton;
	/** 由布局蓝图提供的按钮文案。 */
	UPROPERTY(BlueprintReadOnly, meta=(BindWidget, DisplayName="加速提示"), Category="休息|界面")
	TObjectPtr<UTextBlock> AccelerationLabel;

private:
	/** 鼠标点击和键盘提交共用同一入口。 */
	UFUNCTION(BlueprintCallable, Category="休息|界面", meta=(DisplayName="切换时间加速"))
	void ToggleAcceleration();
	/** 接收当前交互操作的玩家休息组件。 */
	TWeakObjectPtr<class ULxCharacterDataTransactionComponent> RestData;
};
