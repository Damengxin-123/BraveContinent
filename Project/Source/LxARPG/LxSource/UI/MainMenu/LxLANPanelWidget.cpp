#include "LxLANPanelWidget.h"

#include "Components/Button.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "LxLANEntryWidget.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"

void ULxLANPanelWidget::NativeConstruct()
{
    bBlockSceneMouseInput = true; SetIsFocusable(true);
    Super::NativeConstruct();
    LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr;
    Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>() : nullptr;
    if (LAN.IsValid()) LAN->OnChanged.AddUObject(this, &ThisClass::RefreshPanel);
    if (Account.IsValid())
    {
        Account->OnFriendsChanged.AddUObject(this, &ThisClass::RefreshPanel);
        FriendsTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
        {
            if (Account.IsValid() && LAN.IsValid() && !LAN->IsRemoteSession() && !LAN->IsHosting()) Account->RefreshFriends();
            return true;
        }), 5.00f);
        Account->RefreshFriends();
    }
    if (!FriendInput)
    {
        FriendInput = Cast<UEditableTextBox>(GetWidgetFromName(TEXT("好友账号输入")));
        auto* Invite = Cast<UButton>(GetWidgetFromName(TEXT("添加好友")));
        if (!FriendInput && WidgetTree)
        {
            auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
            FriendInputRow = Row;
            FriendInput = WidgetTree->ConstructWidget<UEditableTextBox>();
            FriendInput->SetHintText(FText::FromString(TEXT("输入好友账号名")));
            auto* InputSlot = Row->AddChildToHorizontalBox(FriendInput);
            InputSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            Invite = WidgetTree->ConstructWidget<UButton>();
            auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
            Label->SetText(FText::FromString(TEXT("添加好友")));
            Invite->AddChild(Label);
            Row->AddChildToHorizontalBox(Invite);
        }
        if (Invite) Invite->OnClicked.AddUniqueDynamic(this, &ThisClass::InviteFriend);
    }
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("刷新主机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::RefreshHosts);
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("开放联机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::EnableHosting);
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("关闭联机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::DisableHosting);
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("离开主机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::LeaveHost);
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("关闭")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseUIDisplay);
    RefreshPanel();
}

void ULxLANPanelWidget::NativeDestruct()
{
    if (LAN.IsValid()) LAN->OnChanged.RemoveAll(this);
    if (Account.IsValid()) Account->OnFriendsChanged.RemoveAll(this);
    FTSTicker::RemoveTicker(FriendsTicker);
    Account.Reset();
    LAN.Reset(); Super::NativeDestruct();
}

void ULxLANPanelWidget::RefreshPanel()
{
	RequestUIRefresh();
}

void ULxLANPanelWidget::RefreshHosts()
{
    if (LAN.IsValid()) LAN->RefreshHosts();
    if (Account.IsValid()) Account->RefreshFriends();
}

void ULxLANPanelWidget::InviteFriend()
{
    if (Account.IsValid() && FriendInput) Account->AddFriend(FriendInput->GetText().ToString());
}
void ULxLANPanelWidget::EnableHosting() { if (LAN.IsValid()) LAN->SetHostingEnabled(true); }
void ULxLANPanelWidget::DisableHosting() { if (LAN.IsValid()) LAN->SetHostingEnabled(false); }
void ULxLANPanelWidget::LeaveHost() { if (LAN.IsValid()) LAN->RequestLeave(); }
void ULxLANPanelWidget::CloseUIDisplay() { EndUIDrag(); if (LAN.IsValid()) LAN->ClosePanel(); }

FReply ULxLANPanelWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() == EKeys::Escape) { CloseUIDisplay(); return FReply::Handled(); }
    return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void ULxLANPanelWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
    if (!LAN.IsValid()) return;
    const bool bHost = LAN->IsHosting(), bRemote = LAN->IsRemoteSession(), bBusy = LAN->IsBusy();
    const auto SetText = [this](const TCHAR* Name, const FString& Value)
    { if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(Name))) Text->SetText(FText::FromString(Value)); };
    const bool bFriends = !bHost && !bRemote && Account.IsValid() && Account->IsLoggedIn();
    const FString FriendHint = bFriends ? Account->GetFriendStatus() : FString();
    SetText(TEXT("联机提示"), FriendHint.IsEmpty() || bBusy ? LAN->GetStatus() : FriendHint);
    SetText(TEXT("列表标题"), bHost ? TEXT("房间中的玩家") : bRemote ? TEXT("当前连接") : bFriends ? TEXT("好友与局域网主机") : TEXT("可加入的局域网主机"));
    if (FriendInput && !FriendInputRow) FriendInput->SetVisibility(bFriends ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (auto* Invite = GetWidgetFromName(TEXT("添加好友"))) Invite->SetVisibility(bFriends ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    SetText(TEXT("主机状态"), bHost ? TEXT("已开放 · 最多4人") : LAN->IsHostingEnabled() ? TEXT("进入地图后开放") : TEXT("未开放"));
    auto* Menu = GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    const auto* Character = Menu ? Menu->GetSelectedCharacter() : nullptr;
    SetText(TEXT("当前角色"), TEXT("当前角色：") + (Character ? Character->Name : TEXT("未选择")));
    const auto ButtonState = [this](const TCHAR* Name, bool bVisible, bool bEnabled)
    {
        if (auto* Button = Cast<UButton>(GetWidgetFromName(Name)))
        { Button->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); Button->SetIsEnabled(bEnabled); }
    };
    ButtonState(TEXT("刷新主机"), !bHost && !bRemote, !bBusy && !LAN->IsSearching());
    ButtonState(TEXT("开放联机"), !bRemote && !LAN->IsHostingEnabled(), !bBusy);
    ButtonState(TEXT("关闭联机"), !bRemote && LAN->IsHostingEnabled(), !bBusy);
    ButtonState(TEXT("离开主机"), bRemote, !bBusy);
    ButtonState(TEXT("关闭"), true, !bBusy);
    auto* List = Cast<UPanelWidget>(GetWidgetFromName(TEXT("联机列表")));
    int32 Count = 0;
    const auto Players = LAN->GetPlayers();
    FString RowKey = FString::Printf(TEXT("%d:%d:%d:%d"), bHost, bRemote, bBusy, bFriends);
    if (bFriends)
        for (const auto& Friend : Account->GetFriends())
            RowKey += FString::Printf(TEXT("|%s|%s|%s|%s|%s|%d"), *Friend.ID, *Friend.Name, *Friend.State, *Friend.Map, *Friend.Endpoint, Friend.bOnline);
    if (bHost)
        for (const auto& Player : Players) RowKey += Player.ID.ToString() + Player.Name + (Player.bLeaving ? TEXT(":保存") : TEXT(":在线"));
    else if (!bRemote)
        for (const auto& Host : LAN->GetHosts()) RowKey += Host.ID + Host.Name + Host.World + FString::FromInt(Host.Players);
    if (List && EntryWidgetClass && RowKey != DisplayedRows)
    {
        DisplayedRows = RowKey;
        List->ClearChildren();
        if (bHost)
        {
            for (const auto& Player : Players)
                if (auto* Entry = CreateWidget<ULxLANEntryWidget>(GetOwningPlayer(), EntryWidgetClass))
                { List->AddChild(Entry); Entry->SetPlayer(Player); ++Count; }
        }
        else if (!bRemote)
        {
            if (bFriends)
            {
                if (FriendInputRow) List->AddChild(FriendInputRow);
                for (const auto& Friend : Account->GetFriends())
                    if (auto* Entry = CreateWidget<ULxLANEntryWidget>(GetOwningPlayer(), EntryWidgetClass))
                    { List->AddChild(Entry); Entry->SetFriend(Friend); ++Count; }
            }
            for (const auto& Host : LAN->GetHosts())
                if (auto* Entry = CreateWidget<ULxLANEntryWidget>(GetOwningPlayer(), EntryWidgetClass))
                { List->AddChild(Entry); Entry->SetHost(Host); ++Count; }
        }
    }
    if (List) Count = List->GetChildrenCount();
    SetText(TEXT("空列表提示"), bHost ? TEXT("暂无访客。好友可从主菜单的联机窗口找到你的世界。")
        : bRemote ? TEXT("正在主机世界中游玩。离开时会保存当前角色，主机地图进度保留在主机。")
        : LAN->IsSearching() ? TEXT("正在查找同一局域网内的主机…") : TEXT("暂无可加入主机，请确认朋友已进入地图并开放联机。"));
    if (auto* Empty = GetWidgetFromName(TEXT("空列表提示"))) Empty->SetVisibility(Count == 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    ReceiveLANChanged();
}
