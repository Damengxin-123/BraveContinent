// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputReceiveInterface.h"
#include "LxScreenWidget.h"
#include "LxUIBaseObject.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxUIManager;

UCLASS()
class LXARPG_API ULxUIBaseObject : public ULxScreenWidget, public ILxInputReceiveInterface
{
	GENERATED_BODY()

public:
	virtual void UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction);
	virtual void NativeDestruct() override;
	/** 普通点击通知所属角色窗口激活，Alt 快捷操作保留原目标顺序。 */
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	/** 子控件未处理的窗口点击在冒泡末端消费，避免传给场景输入。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	/** 窗口空白处的鼠标抬起不继续传给场景。 */
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	/** 窗口空白处的双击保留在界面内。 */
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	/** 子列表和滚动框优先处理滚轮，剩余事件由完整窗口消费。 */
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 判断本控件是否是需要阻挡场景鼠标的完整业务窗口，不把子格子视为输入屏障。 */
	UFUNCTION(BlueprintPure, Category="UI界面|输入", DisplayName="是否阻止鼠标穿透场景")
	bool BlocksSceneMouseInput() const;

	virtual bool HandleInputEvent(ELxInputActionID InputID, const FLxInputValue& Value){ return false; };
	virtual void HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue) override;

	UFUNCTION(BlueprintCallable, Category="Input", DisplayName="注册行为监听")
	void RegisterInputActionReceive(ELxInputActionID InInputActionID);

	UFUNCTION(BlueprintCallable, Category="Input", DisplayName="取消注册行为监听")
	void UnregisterInputActionReceive(ELxInputActionID InInputActionID);

	void UnregisterAllInputActionReceives();

	/** 设置当前 UI 所属的主 UI 管理器，用于关闭界面时同步鼠标显示状态。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|管理", DisplayName="设置所属UI管理器")
	void SetOwningUIManager(ULxUIManager* InOwningUIManager);

	/** 获取当前 UI 所属的主 UI 管理器。 */
	UFUNCTION(BlueprintPure, Category="UI界面|管理", DisplayName="获取所属UI管理器")
	ULxUIManager* GetOwningUIManager() const;

	/** 沿控件父级与控件树边界查找所属角色业务窗口。 */
	UFUNCTION(BlueprintPure, Category="UI界面|管理", DisplayName="获取所属角色窗口")
	ULxUIBaseObject* GetOwningRoleWindow() const;

	/** 开始拖动当前 UI，并记录鼠标屏幕位置。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|拖动", DisplayName="开始拖动界面")
	void BeginUIDrag(FVector2D InMouseScreenPosition);

	/** 根据当前鼠标屏幕位置更新 UI 拖动。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|拖动", DisplayName="更新界面拖动")
	void UpdateUIDrag(FVector2D InMouseScreenPosition);

	/** 按指定偏移量移动当前 UI。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|拖动", DisplayName="按偏移拖动界面")
	void DragUIByDelta(FVector2D InDragDelta);

	/** 结束当前 UI 的拖动状态。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|拖动", DisplayName="结束拖动界面")
	void EndUIDrag();

	/** 关闭当前 UI 显示，并优先通过主 UI 管理器同步鼠标状态；子类可覆写以执行取消草稿等完整关闭流程。 */
	UFUNCTION(BlueprintCallable, Category="UI界面|显示", DisplayName="关闭界面显示")
	virtual void CloseUIDisplay();

public:
	/** 独立弹窗等未挂载角色窗口可显式开启；挂载的业务窗口自动阻止鼠标穿透。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI界面|输入", meta=(DisplayName="阻止鼠标穿透场景"))
	bool bBlockSceneMouseInput = false;

	/** 是否正在拖动当前 UI。 */
	UPROPERTY(Transient, BlueprintReadOnly, Category="UI界面|拖动", meta=(DisplayName="是否正在拖动界面"))
	bool bIsUIDragging = false;

	/** 运行期绑定的角色数据事务接口，界面切换角色时重新赋值。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxCharacterDataTransactionComponent> CharacterTransaction = nullptr;

private:
	/** 上一次拖动时记录的鼠标屏幕位置。 */
	UPROPERTY(Transient)
	FVector2D LastUIDragMouseScreenPosition = FVector2D::ZeroVector;

	/** 当前 UI 所属的主 UI 管理器。 */
	UPROPERTY(Transient)
	TWeakObjectPtr<ULxUIManager> OwningUIManager;

	TSet<ELxInputActionID> RegisteredInputActionIDs;
};
