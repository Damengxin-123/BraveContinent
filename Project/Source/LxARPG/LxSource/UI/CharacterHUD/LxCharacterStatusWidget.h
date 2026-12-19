#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxCharacterStatusWidget.generated.h"

class ULxCharacterDataTransactionComponent;

/** 角色状态栏界面，负责显示血量、魔力等角色状态数值。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="角色状态栏界面")
class LXARPG_API ULxCharacterStatusWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

public:
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction) override;
	virtual void NativeDestruct() override;

	/** 血量和魔力百分比变化时通知蓝图刷新进度条。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色状态栏", DisplayName="状态属性百分比更新")
	void OnHUDAttributeValueUpdated(const float HealthPercent, const float ManaPercent);

	/** 血量和魔力文本变化时通知蓝图刷新数值显示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="角色状态栏", DisplayName="状态属性文本更新")
	void OnHUDAttributeTextUpdated(const FText& HealthText, const FText& ManaText);

protected:
	/** 把最新生命与魔力值应用到现有蓝图 HUD。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 接收角色属性列表变化，并提取状态栏需要的数值。 */
	UFUNCTION()
	void HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot);

private:
	/** 绑定角色数据传递组件，用于监听属性变化。 */
	void BindTransaction(ULxCharacterDataTransactionComponent* InTransaction);

	/** 解除角色数据传递组件监听，避免界面销毁后继续接收事件。 */
	void UnbindTransaction();

	/** 从当前数据传递组件主动刷新一次状态栏显示。 */
	void RefreshAttributeTextFromTransaction();

	/** 生命快照，分别保存当前值和上限。 */
	TOptional<FVector2D> HealthSnapshot;
	/** 魔力快照，分别保存当前值和上限。 */
	TOptional<FVector2D> ManaSnapshot;

	/** 构造当前值/上限形式的属性文本。 */
	static FText BuildResourceAttributeText(const TOptional<FVector2D>& Resource);

	/** 构造属性进度条需要的 0 到 1 百分比。 */
	static float BuildProgressPercent(const TOptional<FVector2D>& Resource);
};
