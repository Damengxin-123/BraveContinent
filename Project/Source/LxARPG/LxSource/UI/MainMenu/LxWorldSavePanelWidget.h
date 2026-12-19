#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"
#include "LxWorldSavePanelWidget.generated.h"

class UButton;
class UEditableTextBox;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class ULxMainMenuWidget;
class ULxWorldSaveEntryWidget;

/** 地图存档窗口的业务状态，布局全部由控件蓝图子类提供。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="地图存档选择逻辑")
class LXARPG_API ULxWorldSavePanelWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 最新地图存档目录的快照。 */
	UPROPERTY(Transient)
	TArray<FLxSaveProfile> ProfilesSnapshot;
	/** 最新选中的存档唯一标识。 */
	FGuid SelectedSaveID;
	/** 改变读取或选择状态时显示的文字。 */
	FText SaveStatusSnapshot;
	/** 存档页面当前允许操作。 */
	bool bSaveSelectionEnabled = false;
	/** 当前配置允许从选中存档启动。 */
	bool bStartFromSaveEnabled = false;


private:
	/** 应用地图存档列表及当前选择。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 连接主菜单流程并同步地图列表，不暴露任何角色管理入口。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|数据", DisplayName="连接主菜单存档流程")
	void SetMenuOwner(ULxMainMenuWidget* InMenu);
	/** 原生通知或蓝图主动请求时刷新卡片、计数、选择与按钮可操作状态。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|数据", DisplayName="刷新地图存档列表")
	void RefreshSaves();
	/** 将键盘焦点交给窗口，支持 Esc 关闭弹窗或返回主菜单。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="聚焦地图存档窗口")
	void FocusSavePanel();
	/** 打开新建存档命名弹窗，不立即写盘。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="请求新建地图存档")
	void RequestCreateSave();
	/** 对当前选中的地图显示删除确认，不改变角色文件。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="请求删除选中地图存档")
	void RequestDeleteSave();
	/** 确认当前命名或删除弹窗；失败时保留输入与错误信息。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="确认地图存档操作")
	void ConfirmDialog();
	/** 取消当前弹窗，保留存档列表与选择。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="取消地图存档操作")
	void CancelDialog();
	/** 从所选地图档案进入现有正式游戏流程。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="从选中地图存档开始游戏")
	void StartSelectedSave();
	/** 取消选择并返回主菜单，不修改目录。 */
	UFUNCTION(BlueprintCallable, Category="存档界面|交互", DisplayName="取消并返回主菜单")
	void ReturnToMainMenu();
	/** 数据变化时为蓝图提供追加动画和提示的通知。 */
	UFUNCTION(BlueprintImplementableEvent, Category="存档界面|通知", DisplayName="地图存档界面已更新")
	void ReceiveSavesChanged();
	/** 每行卡片的蓝图类型，便于继续在设计器调整卡片布局。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="存档界面|布局", DisplayName="地图存档条目类型")
	TSubclassOf<ULxWorldSaveEntryWidget> EntryWidgetClass;

protected:
	/** 控件构造后连接原生按钮回调，不在 C++ 中创建布局。 */
	virtual void NativeConstruct() override;
	/** 清除回调和弹窗状态，避免重开后保留旧操作。 */
	virtual void NativeDestruct() override;
	/** 仅处理 Esc，其余按键交给控件正常导航。 */
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	/** 列表卡片容器由蓝图 ScrollBox 内的纵向面板提供。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="地图存档列表", meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> SaveList;
	/** 新建按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="新建存档按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> CreateButton;
	/** 删除按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="删除存档按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> DeleteButton;
	/** 开始游戏按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="开始游戏按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> StartButton;
	/** 返回主菜单按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="取消按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> CancelButton;
	/** 标题栏关闭按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="关闭按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> CloseButton;
	/** 底部当前选择文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="当前选择文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectionText;
	/** 列表条目计数。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档数量文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CountText;
	/** 零存档状态提示。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="空列表提示", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> EmptyStateText;
	/** 操作失败文字，内容来自主菜单现有状态。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档操作提示", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;
	/** 蓝图绘制的命名与确认共用遮罩。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="存档操作弹窗层", meta=(BindWidgetOptional))
	TObjectPtr<UOverlay> DialogLayer;
	/** 新存档名称输入框。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="新存档名称输入框", meta=(BindWidgetOptional))
	TObjectPtr<UEditableTextBox> NewNameInput;
	/** 弹窗标题。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="操作弹窗标题", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogTitle;
	/** 弹窗说明与错误信息。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="操作弹窗说明", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DialogMessage;
	/** 弹窗确认按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="确认操作按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> ConfirmButton;
	/** 弹窗确认按钮文字。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="确认操作文字", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ConfirmText;
	/** 弹窗取消按钮。 */
	UPROPERTY(BlueprintReadOnly, Category="存档界面|控件", DisplayName="取消操作按钮", meta=(BindWidgetOptional))
	TObjectPtr<UButton> DialogCancelButton;

private:
	/** 当前主菜单，弱引用避免窗口持有流程宿主。 */
	TWeakObjectPtr<ULxMainMenuWidget> Menu;
	/** 删除确认时固定地图身份，防止外部刷新后误删其他条目。 */
	FGuid PendingDeleteID;
	/** 真表示命名弹窗，假表示删除确认；是否打开由遮罩可见性决定。 */
	bool bCreatingSave = false;
};
