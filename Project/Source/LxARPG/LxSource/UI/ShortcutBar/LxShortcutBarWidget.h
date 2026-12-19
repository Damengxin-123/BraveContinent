#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputEnum.h"
#include "LxShortcutBarWidget.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxItemGridWidget;
class ULxSkillItem;
class ULxItemSlotData;
class ULxItemBase;
class UButton;

/** 快捷栏界面，负责快捷栏格子初始化、选中切换和当前选中格子的使用。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="快捷栏界面")
class LXARPG_API ULxShortcutBarWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 根据当前武器快照更新普通攻击快捷格。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;


public:
	/** 暂停、改键或退出时取消按住动作，保留快捷栏选择但不执行松开释放。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", meta=(DisplayName="取消快捷栏使用"))
	void CancelShortcutUse();
	/** 控制角色改变时，把已布局的格子重新绑定到新角色快捷槽。 */
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction) override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue) override;

	/** 绑定一个快捷栏格子和输入行为，使快捷栏能统一管理对应快捷键。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="绑定快捷栏格子输入")
	bool BindShortcutItemGridInput(ULxItemGridWidget* InItemGridWidget, ELxInputActionID InInputActionID);

	/** 选择指定快捷栏格子，并取消其他快捷格子的选中状态。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="选择快捷栏格子")
	bool SelectShortcutGrid(ULxItemGridWidget* InItemGridWidget);

	/** 选择独立的武器普攻槽，并取消尚在按住的技能。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏|普攻", meta=(DisplayName="选择武器普攻"))
	void SelectBasicAttack();
	/** 持械或拥有同骨架拳击动作时可选择普攻格。 */
	bool HasBasicAttack() const;

	/** 取消当前快捷栏选中格子。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="取消快捷栏选择")
	void ClearShortcutSelection();

	/** 根据鼠标滚轮方向切换选中的快捷栏格子。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="切换快捷栏选择")
	bool SelectShortcutByWheel(float InWheelValue);

	/** 开始使用当前选中的快捷栏格子。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="开始使用选中快捷格")
	bool BeginUseSelectedShortcut();

	/** 结束使用当前选中的快捷栏格子。 */
	UFUNCTION(BlueprintCallable, Category="快捷栏", DisplayName="结束使用选中快捷格")
	bool EndUseSelectedShortcut();

	/** 初始化快捷栏格子的槽位数据。 */
	static bool SetupShortcutItemGrid(ULxItemGridWidget* InItemGridWidget, ELxInputActionID InInputActionID);

protected:
	/** 配置的使用鼠标键按下时使用当前选中的快捷栏格子。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 配置的使用鼠标键抬起时结束当前选中快捷栏格子的使用。 */
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 捕获被其他界面夺走时，结束快捷栏正在接收的普攻输入。 */
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

	/** 鼠标滚轮滚动时切换当前选中的快捷栏格子。 */
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	/** 重新绑定当前角色的主手装备变化事件，并同步武器图标。 */
	void BindBasicAttackSlot();
	/** 同步主手武器静态预览，换武器时默认回到普攻。 */
	void HandleEquipmentChanged(const TArray<ULxItemSlotData*>& Slots);
	/** 蓝图布局的固定展示格，没有拖拽来源和存档槽。 */
	UPROPERTY(Transient) TObjectPtr<ULxItemGridWidget> BasicGrid;
	/** 包裹普攻图标的选择按钮。 */
	UPROPERTY(Transient) TObjectPtr<UButton> BasicButton;
	/** 当前在普攻格中展示的主手武器。 */
	TWeakObjectPtr<ULxItemBase> BasicWeapon;
	/** 获取当前玩家的快捷栏使用按键，没有玩家设置时读取默认配置表。 */
	FKey GetShortcutUseKey() const;

	/** 提交一次按住普攻，并记录接收输入的角色组件。 */
	bool StartHeldBasicAttack(ULxCharacterDataTransactionComponent* Actions, FGameplayTag Skill);
	/** 松开或取消时，通知原角色停止续招。 */
	void StopHeldBasicAttack();
	void RegisterShortcutInputActions();
	bool HandleShortcutPressed(ELxInputActionID InInputActionID);
	bool SelectShortcutByOffset(int32 InOffset);
	/** 向施法模块提交一次按住开始或技能切换，后续供能和连发由角色模块驱动。 */
	bool StartOrSwitchHeldSkill(ULxSkillItem* InSkillItem, bool bSwitchSkill);
	ULxItemGridWidget* GetShortcutGridByInputAction(ELxInputActionID InInputActionID) const;
	int32 GetShortcutGridIndex(ULxItemGridWidget* InItemGridWidget) const;
	static bool IsShortcutInputActionID(ELxInputActionID InInputActionID);

	/** 输入行为到快捷栏格子的映射。 */
	UPROPERTY(Transient)
	TMap<ELxInputActionID, TObjectPtr<ULxItemGridWidget>> ShortcutGridMap;

	/** 按快捷栏顺序保存的格子列表，用于滚轮切换。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxItemGridWidget>> OrderedShortcutGrids;

	/** 当前选中的快捷栏格子。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxItemGridWidget> SelectedShortcutGrid = nullptr;

	/** 当前是否正通过鼠标使用选中快捷格。 */
	UPROPERTY(Transient)
	bool bUsingSelectedShortcut = false;

	/** 本次按住开始时使用的普攻组件，切换角色或界面销毁时用于结束原输入。 */
	TWeakObjectPtr<ULxCharacterDataTransactionComponent> ActiveBasicAttack;
	/** 本次按住开始时使用的角色施法模块，换角色或销毁界面时仍可结束旧角色输入。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="快捷栏|技能使用", DisplayName="当前按住施法模块", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxCharacterDataTransactionComponent> ActiveHeldCastModule = nullptr;

};
