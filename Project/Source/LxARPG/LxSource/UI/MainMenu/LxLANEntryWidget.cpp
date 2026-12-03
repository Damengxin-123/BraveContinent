#include "LxLANEntryWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"

void ULxLANEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("条目操作")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Activate);
    UpdatePresentation();
}

void ULxLANEntryWidget::SetHost(const FLxLANHost& Host)
{
    HostData = Host; FriendData = {}; bPlayerEntry = false; UpdatePresentation();
}

void ULxLANEntryWidget::SetPlayer(const FLxLANPlayer& Player)
{
    PlayerData = Player; FriendData = {}; bPlayerEntry = true; UpdatePresentation();
}

void ULxLANEntryWidget::SetFriend(const FLxAccountFriend& Friend)
{
    FriendData = Friend; bPlayerEntry = false; UpdatePresentation();
}

void ULxLANEntryWidget::UpdatePresentation()
{
    const auto SetText = [this](const TCHAR* Name, const FString& Value)
    { if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(FText::FromString(Value)); };
    if (!FriendData.ID.IsEmpty())
    {
        const bool bIncoming = FriendData.State == TEXT("incoming");
        const bool bCanJoin = FriendData.bOnline && !FriendData.Endpoint.IsEmpty();
        SetText(TEXT("条目名称"), FriendData.Name);
        SetText(TEXT("条目详情"), bCanJoin ? FriendData.Map : bIncoming ? TEXT("收到好友邀请")
            : FriendData.State == TEXT("outgoing") ? TEXT("等待对方接受") : FriendData.bOnline ? TEXT("在线 · 地图未开放") : TEXT("离线"));
        SetText(TEXT("操作文字"), bIncoming ? TEXT("接受邀请") : bCanJoin ? TEXT("前往好友地图") : TEXT("暂不可加入"));
        if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("条目操作")))) Button->SetIsEnabled(bIncoming || bCanJoin);
        ReceiveEntryChanged();
        return;
    }
    SetText(TEXT("条目名称"), bPlayerEntry ? PlayerData.Name : HostData.Name);
    SetText(TEXT("条目详情"), bPlayerEntry ? (PlayerData.bLeaving ? TEXT("正在回传并保存角色数据…") : TEXT("已连接 · 个人进度独立保存"))
        : FString::Printf(TEXT("%s   ·   %d / %d 人"), *HostData.World, HostData.Players, HostData.Capacity));
    SetText(TEXT("操作文字"), bPlayerEntry ? (PlayerData.bLeaving ? TEXT("保存中") : TEXT("移出房间"))
        : HostData.Players >= HostData.Capacity ? TEXT("人数已满") : TEXT("加入世界"));
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("条目操作"))))
    {
        auto* LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr;
        Button->SetIsEnabled(LAN && !LAN->IsBusy() && (bPlayerEntry ? LAN->IsHosting() && !PlayerData.bLeaving
            : !HostData.ID.IsEmpty() && HostData.Players < HostData.Capacity));
    }
    ReceiveEntryChanged();
}

void ULxLANEntryWidget::Activate()
{
    if (auto* LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr)
    {
        if (!FriendData.ID.IsEmpty())
        {
            if (FriendData.State == TEXT("incoming"))
            {
                if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>()) Account->AcceptFriend(FriendData.ID);
            }
            else if (!LAN->JoinFriend(FriendData.ID))
                if (auto* Account = GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>()) Account->RefreshFriends();
        }
        else if (bPlayerEntry) LAN->KickPlayer(PlayerData.ID);
        else LAN->JoinHost(HostData.ID);
    }
}
