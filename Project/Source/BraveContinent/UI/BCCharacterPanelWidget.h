#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "UI/BCCharacterPanelTypes.h"
#include "BCCharacterPanelWidget.generated.h"

class ABCCharacter;
class UBCCharacterContentComponent;
class UBCCharacterDataRowWidget;
class UButton;
class UTextBlock;
class UScrollBox;

/** 本地角色六页业务面板；只管理展示、订阅和命令路由。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="角色功能面板"))
class BRAVECONTINENT_API UBCCharacterPanelWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 在角色面板可见时应用最新页面与角色数据。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 设置可接收键盘焦点和默认数据行蓝图。 */
	UBCCharacterPanelWidget(const FObjectInitializer& ObjectInitializer);
	/** 更换数据来源时先解绑旧对象，再主动查询。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色面板", meta=(DisplayName="绑定面板角色"))
	void BindCharacter(ABCCharacter* InCharacter);
	/** 统一控制面板生命周期，输入模式由控制器维护。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色面板", meta=(DisplayName="设置角色面板打开"))
	void SetPanelOpen(bool bOpen);
	/** 切换业务页并恢复该页滚动位置。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色面板", meta=(DisplayName="切换角色面板页面"))
	void SelectPage(EBCCharacterPage Page);
	/** 主动查询当前业务数据，不写入角色状态。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色面板", meta=(DisplayName="刷新角色面板"))
	void RefreshView();
	/** 按逻辑身份和绑定版本执行一个界面命令。 */
	UFUNCTION(BlueprintCallable, Category="界面|角色面板", meta=(DisplayName="提交面板操作"))
	FBCOperationResult ExecuteRowAction(FName Key, EBCPanelAction Action, int32 ExpectedBindingVersion);
	/** 当前页面，仅用于展示状态。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="界面|角色面板", meta=(DisplayName="当前页面"))
	EBCCharacterPage CurrentPage = EBCCharacterPage::Backpack;
	/** 当前完整列表快照，不作为业务数据所有者。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="界面|角色面板", meta=(DisplayName="当前展示行"))
	TArray<FBCCharacterPanelRow> CurrentRows;
	/** 最近一次操作的实际结果。 */
	UPROPERTY(BlueprintReadOnly, Transient, Category="界面|角色面板", meta=(DisplayName="最近操作结果"))
	FBCOperationResult LastResult;
	/** 蓝图可以追加操作后的视觉反馈。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面|面板事件", meta=(DisplayName="面板操作已完成"))
	void OnOperationCompleted(const FBCOperationResult& Result);
protected:
	/** 建立页签和关闭按钮绑定。 */
	virtual void NativeConstruct() override;
	/** 释放订阅和数据行。 */
	virtual void NativeDestruct() override;
	/** 每 0.10 秒刷新动态数据，复用未变化的列表控件。 */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	/** 面板及其子按钮持有焦点时，Tab 与 Esc 仍能关闭窗口。 */
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	/** 吸收面板区域的鼠标按下，防止穿透到场景操作。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	/** 行的布局由此蓝图控制。 */
	UPROPERTY(EditDefaultsOnly, Category="界面|布局", meta=(DisplayName="数据行控件类"))
	TSoftClassPtr<UBCCharacterDataRowWidget> RowWidgetClass;
	/** 页面主标题。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> PageTitle;
	/** 角色资源和当前页面摘要。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> SummaryText;
	/** 空数据提示。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> EmptyText;
	/** 操作成功或失败原因。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> ResultText;
	/** 可滚动的数据行容器。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UScrollBox> RowsBox;
	/** 背包页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> BackpackTab;
	/** 装备页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> EquipmentTab;
	/** 属性页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> AttributesTab;
	/** 增益页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> BuffsTab;
	/** 技能页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> SkillsTab;
	/** 职业页签按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> ProfessionsTab;
	/** 通过控制器关闭窗口的按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> CloseButton;
private:
	/** 将当前角色数据整理成纯展示行。 */
	TArray<FBCCharacterPanelRow> BuildRows() const;
	/** 处理内容变化，等待下一次统一刷新。 */
	void HandleContentChanged();
	/** 数据行将按钮意图转交此处。 */
	void HandleRowAction(const FBCCharacterPanelRow& Row, EBCPanelAction Action);
	/** 只在列表身份改变时重建控件。 */
	void ReconcileRows(const TArray<FBCCharacterPanelRow>& Rows);
	/** 清理行回调和控件。 */
	void ClearRows();
	/** 精确解绑当前内容通知。 */
	void UnbindContent();
	/** 显示一条真实操作结果。 */
	void PresentResult(const FBCOperationResult& Result);
	/** 打开背包页。 */
	UFUNCTION()
	void OpenBackpack();
	/** 打开装备页。 */
	UFUNCTION()
	void OpenEquipment();
	/** 打开属性页。 */
	UFUNCTION()
	void OpenAttributes();
	/** 打开增益页。 */
	UFUNCTION()
	void OpenBuffs();
	/** 打开技能页。 */
	UFUNCTION()
	void OpenSkills();
	/** 打开职业页。 */
	UFUNCTION()
	void OpenProfessions();
	/** 通过控制器还原光标、焦点与游戏输入。 */
	UFUNCTION()
	void ClosePanel();
	/** 当前角色弱引用，不延长角色生命周期。 */
	TWeakObjectPtr<ABCCharacter> ObservedCharacter;
	/** 当前已订阅的内容组件弱引用。 */
	TWeakObjectPtr<UBCCharacterContentComponent> BoundContent;
	/** 本面板的内容订阅句柄。 */
	FDelegateHandle ContentChangedHandle;
	/** 当前绑定版本，换角色后旧行请求自动失效。 */
	int32 BindingVersion = 0;
	/** 控制器维护的打开状态。 */
	bool bPanelOpen = false;
	/** 是否需要读取新的业务状态。 */
	bool bDataDirty = true;
	/** 动态时间数据的刷新累计秒数。 */
	float RefreshElapsed = 0.00f;
	/** 各页上次的滚动位置，单位为 Slate 逻辑像素。 */
	TMap<EBCCharacterPage, float> ScrollOffsets;
	/** 当前控件顺序与 CurrentRows 一一对应。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UBCCharacterDataRowWidget>> RowWidgets;
};
