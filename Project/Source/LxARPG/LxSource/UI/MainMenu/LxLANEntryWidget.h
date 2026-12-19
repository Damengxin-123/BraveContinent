#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxLANEntryWidget.generated.h"

/** 主机发现条目与访客管理条目共用业务基类，布局由蓝图制作。 */
UCLASS(Abstract, Blueprintable, DisplayName="局域网列表条目")
class LXARPG_API ULxLANEntryWidget : public ULxScreenWidget
{
    GENERATED_BODY()
public:
    /** 以稳定会话身份绑定可加入主机。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机条目", DisplayName="绑定可加入主机")
    void SetHost(const FLxLANHost& Host);
    /** 以角色档案身份绑定可踢出的远端玩家。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机条目", DisplayName="绑定远端玩家")
    void SetPlayer(const FLxLANPlayer& Player);
    /** 在相同蓝图条目中展示好友、邀请和开放地图。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机条目", DisplayName="绑定好友")
    void SetFriend(const FLxAccountFriend& Friend);
    /** 执行加入或保存后踢出，所有权限由联机流程再次校验。 */
    UFUNCTION(BlueprintCallable, Category="界面|联机条目", DisplayName="执行联机条目操作")
    void Activate();
    /** 蓝图可在原生显示更新后补充外观。 */
    UFUNCTION(BlueprintImplementableEvent, Category="界面|联机条目", DisplayName="联机条目已更新")
    void ReceiveEntryChanged();
protected:
    /** 绑定设计器已有的操作按钮，不在原生层构建控件。 */
    virtual void NativeConstruct() override;
private:
    /** 更新设计器内文字和按钮可用状态。 */
    void UpdatePresentation();
    /** 主机发现结果快照。 */
    FLxLANHost HostData;
    /** 访客管理结果快照。 */
    FLxLANPlayer PlayerData;
    /** 当前好友的状态和地图快照。 */
    FLxAccountFriend FriendData;
    /** 当前条目是否表示主机的访客。 */
    bool bPlayerEntry = false;
};
