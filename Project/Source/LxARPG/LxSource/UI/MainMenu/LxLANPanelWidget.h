#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxLANPanelWidget.generated.h"

class ULxLANEntryWidget;
class ULxLANSubsystem;
class ULxAccountSyncSubsystem;
class UEditableTextBox;
class UWidget;

/** 局域网窗口业务基类，面板、按钮和排版全部由中文控件蓝图提供。 */
UCLASS(Abstract, Blueprintable, DisplayName="局域网窗口界面")
class LXARPG_API ULxLANPanelWidget : public ULxUIBaseObject
{
    GENERATED_BODY()

private:
	/** 根据联机及好友系统的最新状态刷新房间列表。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
    /** 读取主机和访客快照并实例化蓝图条目，保持原生层不创建布局。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="刷新局域网窗口")
    void RefreshPanel();
    /** 刷新可加入的局域网主机列表。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="刷新可加入主机")
    void RefreshHosts();
    /** 将输入框中的账号名提交为好友邀请。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="发送好友邀请")
    void InviteFriend();
    /** 开放当前地图，菜单中设置后在正式进入时启动。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="开放本机联机")
    void EnableHosting();
    /** 保存所有访客后关闭本机房间。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="关闭本机联机")
    void DisableHosting();
    /** 客户端请求回传存档并离开。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机", DisplayName="保存并离开主机")
    void LeaveHost();
    /** 统一标题栏关闭入口。 */
    virtual void CloseUIDisplay() override;
    /** 由子类蓝图提供列表条目的视觉布局。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="界面|联机", DisplayName="联机条目类型")
    TSubclassOf<ULxLANEntryWidget> EntryWidgetClass;
    /** 数据更新后供子类蓝图补充动画或额外信息。 */
    UFUNCTION(BlueprintImplementableEvent, Category="界面|联机", DisplayName="局域网数据已更新")
    void ReceiveLANChanged();
protected:
    /** 绑定已有设计器按钮并监听会话变化。 */
    virtual void NativeConstruct() override;
    /** 解除会话变化监听，允许窗口重新打开。 */
    virtual void NativeDestruct() override;
    /** Esc 关闭窗口，等待最终保存时保留状态。 */
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
    /** 当前本地游戏实例的局域网流程。 */
    TWeakObjectPtr<ULxLANSubsystem> LAN;
    /** 账号子系统提供好友状态和邀请。 */
    TWeakObjectPtr<ULxAccountSyncSubsystem> Account;
    /** 由蓝图提供或挂入旧版联机列表的账号输入框。 */
    UPROPERTY(Transient)
    TObjectPtr<UEditableTextBox> FriendInput;
    /** 兼容未设置好友输入控件的原联机蓝图。 */
    UPROPERTY(Transient)
    TObjectPtr<UWidget> FriendInputRow;
    /** 间隔轮询仅在窗口打开时刷新。 */
    FTSTicker::FDelegateHandle FriendsTicker;
    /** 列表内容不变时保留原条目，避免刷新打断悬停、焦点或按下中的按钮。 */
    FString DisplayedRows;
};
