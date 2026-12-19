#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "Types/SlateEnums.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"
#include "LxCharacterPanelWidget.generated.h"

class ULxMainMenuWidget;
class ULxCharacterEntryWidget;

/** 角色管理及共用创建窗口的业务基类，全部布局保存在各自子蓝图。 */
UCLASS(Blueprintable, BlueprintType, DisplayName="角色窗口逻辑")
class LXARPG_API ULxCharacterPanelWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 在角色管理窗口显示缓存角色档案和选中状态。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 角色目录变化时保存的最新档案。 */
	UPROPERTY(Transient)
	TArray<FLxSaveProfile> CharacterProfilesSnapshot;
	/** 角色目录当前生效的选择。 */
	FGuid SelectedCharacterSnapshot;

public:
	/** 统一标题栏关闭时执行原有取消流程，保留待选角色和创建窗口的返回来源。 */
	virtual void CloseUIDisplay() override;

	/** 每次打开重新同步列表或重置创建表单。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="打开角色窗口")
	void OpenPanel(ULxMainMenuWidget* Owner);
	/** 按目录刷新，不修改主菜单角色或地图。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="刷新角色窗口")
	void RefreshCharacters();
	/** 仅暂存窗口内待选角色。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="暂选角色")
	void SelectPending(const FGuid& CharacterID);
	/** 点击选择按钮后才提交角色切换。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="使用选中角色")
	void UseSelected();
	/** 管理窗口的新建按钮打开同一个创建窗口。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="请求新建角色")
	void RequestCreate();
	/** 固定本次待删除身份并显示通用二次确认。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="请求删除角色")
	void RequestDelete();
	/** 校验名称和种族后创建，成功由主菜单自动选中新角色。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="提交创建角色")
	void SubmitCreate();
	/** 取消返回来源窗口，不提交待选身份或名称。 */
	UFUNCTION(BlueprintCallable, Category="主菜单|角色窗口", DisplayName="取消角色窗口")
	void Cancel();
	/** 窗口重绘通知，子蓝图可增加动画。 */
	UFUNCTION(BlueprintImplementableEvent, Category="主菜单|角色窗口", DisplayName="角色窗口已更新")
	void ReceiveCharactersChanged();
	/** 同一逻辑基类为管理、创建两个子蓝图服务。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="主菜单|角色窗口", DisplayName="是否创建窗口")
	bool bCreationMode = false;
	/** 管理列表条目的蓝图类型。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="主菜单|角色窗口", DisplayName="角色条目类型")
	TSubclassOf<ULxCharacterEntryWidget> EntryWidgetClass;
	/** 获取窗口内暂选身份，便于蓝图自定义列表。 */
	UFUNCTION(BlueprintPure, Category="主菜单|角色窗口", DisplayName="获取暂选角色身份")
	FGuid GetPendingCharacterID() const { return PendingCharacterID; }
protected:
	/** 绑定布局中已有按钮，不在运行时构造固定布局。 */
	virtual void NativeConstruct() override;
	/** Esc 取消顶层窗口。 */
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
	/** 处理通用弹窗的用户决定。 */
	UFUNCTION(Category="主菜单|角色窗口", DisplayName="处理删除确认")
	void HandleDeleteResponse(bool bConfirmed);
	/** 根据实际种族选项更新创建表单中的占位头像标签。 */
	UFUNCTION(Category="主菜单|角色窗口", DisplayName="处理种族选择改变")
	void HandleRaceChanged(FString SelectedItem, ESelectInfo::Type SelectionType);
	/** 当前菜单宿主。 */
	TWeakObjectPtr<ULxMainMenuWidget> Menu;
	/** 列表内暂选身份，与主菜单当前角色分离。 */
	FGuid PendingCharacterID;
	/** 确认框打开时固定的删除身份。 */
	FGuid PendingDeleteID;
};
