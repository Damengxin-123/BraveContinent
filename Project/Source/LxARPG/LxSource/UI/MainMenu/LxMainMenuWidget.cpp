#include "LxMainMenuWidget.h"
#include "LxARPG/LxSource/Systems/LAN/LxLANSubsystem.h"


#include "Engine/GameInstance.h"
#include "LxSettingsWidget.h"
#include "LxCharacterPageWidget.h"
#include "LxCharacterPanelWidget.h"
#include "LxWorldSavePanelWidget.h"
#include "Components/PanelWidget.h"
#include "Components/Button.h"
#include "UObject/UnrealType.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"

void ULxMainMenuWidget::OpenLANPanel()
{
    if (auto* LAN = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxLANSubsystem>() : nullptr) LAN->OpenPanel(GetOwningPlayer());
}

void ULxMainMenuWidget::NativeConstruct()
{
	SetIsFocusable(true);
	if (MenuFlow.IsValid()) MenuFlow->OnMenuStateChanged.RemoveAll(this);
	MenuFlow = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (MenuFlow.IsValid()) MenuFlow->OnMenuStateChanged.AddUObject(this, &ThisClass::HandleMenuStateChanged);
	Super::NativeConstruct();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("局域网联机")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenLANPanel);
	SynchronizeExistingButtonStyles();
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("管理角色入口")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenCharacterManagement);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("新建角色入口")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenCharacterPanel);
	RefreshMenu();
	ReceivePanelChanged(ActivePanel);
}

void ULxMainMenuWidget::NativeDestruct()
{
	if (MenuFlow.IsValid()) MenuFlow->OnMenuStateChanged.RemoveAll(this);
	MenuFlow.Reset();
	RegisterSettingsWidget(nullptr);
	ActivePanel = ELxMainMenuPanel::MainMenu;
	Super::NativeDestruct();
}

void ULxMainMenuWidget::SynchronizeExistingButtonStyles()
{
	// 仅对本轮挂接角色窗口的原菜单启用兼容，不修改其他菜单子类。
	if (!GetWidgetFromName(TEXT("角色管理窗口"))) return;
	const auto* Normal = Cast<UButton>(GetWidgetFromName(TEXT("打开设置")));
	const auto* Selected = Cast<UButton>(GetWidgetFromName(TEXT("打开存档")));
	if (!Normal || !Selected) return;
	const FButtonStyle Styles[] = {Normal->GetStyle(), Selected->GetStyle()};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FName Name(Index == 0 ? TEXT("主按钮普通样式") : TEXT("主按钮选中样式"));
		if (auto* Field = FindFProperty<FStructProperty>(GetClass(), Name); Field && Field->Struct == FButtonStyle::StaticStruct())
			*Field->ContainerPtrToValuePtr<FButtonStyle>(this) = Styles[Index];
	}
}

void ULxMainMenuWidget::RegisterSettingsWidget(ULxSettingsWidget* InSettingsWidget)
{
	if (SettingsWidget == InSettingsWidget) return;
	if (SettingsWidget)
	{
		SettingsWidget->OnCloseRequested.RemoveDynamic(this, &ThisClass::HandleSettingsClosed);
		if (SettingsWidget->IsEditing()) SettingsWidget->CancelSettings();
	}
	SettingsWidget = InSettingsWidget;
	if (SettingsWidget)
	{
		SettingsWidget->OnCloseRequested.AddUniqueDynamic(this, &ThisClass::HandleSettingsClosed);
		if (ActivePanel == ELxMainMenuPanel::Settings) SettingsWidget->BeginEditing();
	}
}

void ULxMainMenuWidget::RefreshMenu()
{
	HandleMenuStateChanged();
}

void ULxMainMenuWidget::HandleMenuStateChanged()
{
	RequestUIRefresh();
}

void ULxMainMenuWidget::SetActivePanel(ELxMainMenuPanel Panel)
{
	if (ActivePanel == Panel) return;
	const ELxMainMenuPanel PreviousPanel = ActivePanel;
	ActivePanel = Panel;
	if (SettingsWidget)
	{
		if (PreviousPanel == ELxMainMenuPanel::Settings && SettingsWidget->IsEditing()) SettingsWidget->CancelSettings();
		if (ActivePanel == ELxMainMenuPanel::Settings) SettingsWidget->BeginEditing();
	}
	ReceivePanelChanged(ActivePanel);
	RefreshMenu();
	// 蓝图完成切页后再转移焦点，避免设置仍隐藏时请求焦点失效。
	if (ActivePanel == ELxMainMenuPanel::Settings && SettingsWidget) SettingsWidget->FocusSettings();
	if (ActivePanel == ELxMainMenuPanel::Worlds)
		if (auto* SavePanel = Cast<ULxWorldSavePanelWidget>(GetWidgetFromName(TEXT("地图存档界面")))) SavePanel->FocusSavePanel();
}

void ULxMainMenuWidget::OpenWorldPanel()
{
	if (CanInteract()) SetActivePanel(ELxMainMenuPanel::Worlds);
}

void ULxMainMenuWidget::OpenSettingsPanel()
{
	if (CanInteract()) SetActivePanel(ELxMainMenuPanel::Settings);
}

void ULxMainMenuWidget::OpenCharacterPanel()
{
	if (CanInteract()) if (auto* Panel = Cast<ULxCharacterPanelWidget>(GetWidgetFromName(TEXT("新建角色窗口"))))
	{
		auto* Manager = GetWidgetFromName(TEXT("角色管理窗口"));
		bReturnToCharacterManagement = bCharacterWindowOpen && Manager && Manager->IsVisible();
		if (Manager) Manager->SetVisibility(ESlateVisibility::Collapsed);
		bCharacterWindowOpen = true;
		if (auto* Home = GetWidgetFromName(TEXT("主界面"))) Home->SetIsEnabled(false);
		Panel->OpenPanel(this); return;
	}
	if (CanInteract()) SetActivePanel(ELxMainMenuPanel::CreateCharacter);
}

void ULxMainMenuWidget::OpenCharacterManagement()
{
	if (!CanInteract() || bCharacterWindowOpen) return;
	if (auto* Panel = Cast<ULxCharacterPanelWidget>(GetWidgetFromName(TEXT("角色管理窗口"))))
	{
		bCharacterWindowOpen = true; bReturnToCharacterManagement = false;
		if (auto* Home = GetWidgetFromName(TEXT("主界面"))) Home->SetIsEnabled(false);
		Panel->OpenPanel(this);
	}
}

void ULxMainMenuWidget::CancelCharacterWindow()
{
	if (bReturnToCharacterManagement)
	{
		bReturnToCharacterManagement = false;
		if (auto* Create = GetWidgetFromName(TEXT("新建角色窗口"))) Create->SetVisibility(ESlateVisibility::Collapsed);
		if (auto* Manager = Cast<ULxCharacterPanelWidget>(GetWidgetFromName(TEXT("角色管理窗口"))))
		{ Manager->SetVisibility(ESlateVisibility::Visible); Manager->RefreshCharacters(); if (GetOwningLocalPlayer()) Manager->SetKeyboardFocus(); }
		return;
	}
	CloseCharacterWindows();
}

void ULxMainMenuWidget::CloseCharacterWindows()
{
	bCharacterWindowOpen = false; bReturnToCharacterManagement = false;
	if (auto* Home = GetWidgetFromName(TEXT("主界面"))) Home->SetIsEnabled(true);
	for (const TCHAR* Name : {TEXT("角色管理窗口"), TEXT("新建角色窗口")})
		if (auto* Panel = GetWidgetFromName(Name)) Panel->SetVisibility(ESlateVisibility::Collapsed);
	RefreshMenu(); if (GetOwningLocalPlayer()) SetKeyboardFocus();
}

bool ULxMainMenuWidget::SelectCharacterByID(const FGuid& CharacterID)
{ return CanInteract() && MenuFlow->SelectCharacter(CharacterID); }

bool ULxMainMenuWidget::DeleteCharacterByID(const FGuid& CharacterID)
{ return CanInteract() && MenuFlow->DeleteCharacter(CharacterID); }

FText ULxMainMenuWidget::GetCharacterRaceByID(const FGuid& CharacterID) const
{ return FText::FromString(MenuFlow.IsValid() ? MenuFlow->GetCharacterRaceNameByID(CharacterID) : TEXT("未知种族")); }

void ULxMainMenuWidget::ClosePanel()
{
	if (bCharacterWindowOpen) { CancelCharacterWindow(); return; }
	SetActivePanel(ELxMainMenuPanel::MainMenu);
}

void ULxMainMenuWidget::HandleSettingsClosed(bool bApplied)
{
	if (ActivePanel == ELxMainMenuPanel::Settings) ClosePanel();
	if (GetOwningLocalPlayer() && GetCachedWidget().IsValid()) SetKeyboardFocus();
}

void ULxMainMenuWidget::SwitchCharacter(int32 Direction)
{
	if (Direction != 0 && CanSwitchCharacter()) MenuFlow->SwitchCharacter(Direction);
}

void ULxMainMenuWidget::SelectWorld(const FGuid& WorldID)
{
	if (CanInteract()) MenuFlow->SelectWorld(WorldID);
}

void ULxMainMenuWidget::SelectWorldByIndex(int32 Index)
{
	if (MenuFlow.IsValid() && MenuFlow->GetWorlds().IsValidIndex(Index)) SelectWorld(MenuFlow->GetWorlds()[Index].ID);
}

void ULxMainMenuWidget::CreateWorld(const FString& Name)
{
	if (CanInteract()) MenuFlow->CreateWorld(Name);
}

void ULxMainMenuWidget::DeleteSelectedWorld()
{
	if (CanInteract()) MenuFlow->DeleteSelectedWorld();
}

void ULxMainMenuWidget::CreateCharacter(const FString& Name, FGameplayTag CharacterConfigID)
{
	if (!CanInteract()) return;
	const int32 PreviousCount = MenuFlow->GetCharacters().Num();
	MenuFlow->CreateCharacter(Name, CharacterConfigID);
	if (MenuFlow.IsValid() && MenuFlow->GetCharacters().Num() > PreviousCount) { CloseCharacterWindows(); ClosePanel(); }
}

void ULxMainMenuWidget::CreateCharacterByRaceIndex(const FString& Name, int32 RaceIndex)
{
	const TArray<FLxCharacterRaceConfig> Races = GetAvailableCharacterRaces();
	if (Races.IsValidIndex(RaceIndex)) CreateCharacter(Name, Races[RaceIndex].CharacterConfigID);
}

void ULxMainMenuWidget::EnterGame()
{
	if (CanEnterGame()) MenuFlow->EnterGame();
}

void ULxMainMenuWidget::ContinueGame()
{
	if (CanContinueGame()) MenuFlow->ContinueGame();
}

void ULxMainMenuWidget::QuitGame()
{
	if (CanInteract()) MenuFlow->QuitGame();
}

TArray<FLxSaveProfile> ULxMainMenuWidget::GetCharacters() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetCharacters() : TArray<FLxSaveProfile>();
}

int32 ULxMainMenuWidget::GetCharacterCount() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetCharacters().Num() : 0;
}

int32 ULxMainMenuWidget::GetSelectedCharacterIndex() const
{
	const FLxSaveProfile* Selected = MenuFlow.IsValid() ? MenuFlow->GetSelectedCharacter() : nullptr;
	return Selected ? MenuFlow->GetCharacters().IndexOfByPredicate([Selected](const FLxSaveProfile& Profile)
		{ return Profile.ID == Selected->ID; }) : INDEX_NONE;
}

void ULxMainMenuWidget::RefreshCharacterPages()
{
	auto* Panel = Cast<UPanelWidget>(GetWidgetFromName(CharacterPageContainerName));
	if (!Panel || !CharacterPageWidgetClass) return;
	const int32 Count = GetCharacterCount();
	bool bRebuild = Panel->GetChildrenCount() != Count;
	for (int32 Index = 0; !bRebuild && Index < Count; ++Index)
		bRebuild = !Panel->GetChildAt(Index)->IsA(CharacterPageWidgetClass);
	if (bRebuild)
	{
		Panel->ClearChildren();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// 标记只依赖父控件数据，无本地玩家的离屏预览也可正常创建。
			auto* Page = NewObject<ULxCharacterPageWidget>(this, CharacterPageWidgetClass, NAME_None, RF_Transient);
			Page->Initialize();
			Panel->AddChild(Page);
		}
	}
	const int32 SelectedIndex = GetSelectedCharacterIndex();
	for (int32 Index = 0; Index < Count; ++Index)
		CastChecked<ULxCharacterPageWidget>(Panel->GetChildAt(Index))->SetPageState(Index, Index == SelectedIndex);
}

TArray<FLxSaveProfile> ULxMainMenuWidget::GetWorlds() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetWorlds() : TArray<FLxSaveProfile>();
}

bool ULxMainMenuWidget::GetSelectedCharacter(FLxSaveProfile& Profile) const
{
	const FLxSaveProfile* Selected = MenuFlow.IsValid() ? MenuFlow->GetSelectedCharacter() : nullptr;
	Profile = Selected ? *Selected : FLxSaveProfile();
	return Selected != nullptr;
}

FGuid ULxMainMenuWidget::GetSelectedWorldID() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetSelectedWorldID() : FGuid();
}

TArray<FLxCharacterRaceConfig> ULxMainMenuWidget::GetAvailableCharacterRaces() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetAvailableCharacterRaces() : TArray<FLxCharacterRaceConfig>();
}

TArray<FString> ULxMainMenuWidget::GetWorldOptions() const
{
	TArray<FString> Options;
	for (const FLxSaveProfile& Profile : GetWorlds())
	{
		const FString Label = Profile.Name + TEXT("  ") + Profile.SavedAt.ToString(TEXT("%Y-%m-%d %H:%M UTC"));
		FString UniqueLabel = Label;
		for (int32 Suffix = 2; Options.Contains(UniqueLabel); ++Suffix)
		{
			UniqueLabel = FString::Printf(TEXT("%s (%d)"), *Label, Suffix);
		}
		Options.Add(MoveTemp(UniqueLabel));
	}
	return Options;
}

int32 ULxMainMenuWidget::GetSelectedWorldIndex() const
{
	return MenuFlow.IsValid() ? MenuFlow->GetWorlds().IndexOfByPredicate([this](const FLxSaveProfile& Profile)
		{ return Profile.ID == MenuFlow->GetSelectedWorldID(); }) : INDEX_NONE;
}

TArray<FString> ULxMainMenuWidget::GetRaceOptions() const
{
	TArray<FString> Options;
	for (const FLxCharacterRaceConfig& Race : GetAvailableCharacterRaces()) Options.Add(Race.RaceName.ToString());
	return Options;
}

FText ULxMainMenuWidget::GetCharacterNickname() const
{
	const FLxSaveProfile* Selected = MenuFlow.IsValid() ? MenuFlow->GetSelectedCharacter() : nullptr;
	return Selected ? FText::FromString(Selected->Name) : NSLOCTEXT("LxMainMenu", "NoCharacter", "暂无角色");
}

FText ULxMainMenuWidget::GetCharacterRaceText() const
{
	return MenuFlow.IsValid() ? FText::FromString(MenuFlow->GetCharacterRaceName()) : NSLOCTEXT("LxMainMenu", "UnknownRace", "未知");
}

FText ULxMainMenuWidget::GetStatusText() const
{
	return MenuFlow.IsValid() ? FText::FromString(MenuFlow->GetStatus()) : NSLOCTEXT("LxMainMenu", "NotReady", "菜单尚未就绪");
}

bool ULxMainMenuWidget::IsMenuBusy() const
{
	return MenuFlow.IsValid() && MenuFlow->IsBusy();
}

bool ULxMainMenuWidget::CanInteract() const
{
	return MenuFlow.IsValid() && !MenuFlow->IsBusy() && !MenuFlow->HasSession();
}

bool ULxMainMenuWidget::CanSwitchCharacter() const
{
	return CanInteract() && !bCharacterWindowOpen && ActivePanel == ELxMainMenuPanel::MainMenu && MenuFlow->GetCharacters().Num() > 1;
}

bool ULxMainMenuWidget::CanEnterGame() const
{
	return CanInteract() && MenuFlow->CanEnterGame();
}

bool ULxMainMenuWidget::CanContinueGame() const
{
	return CanInteract() && !bCharacterWindowOpen && ActivePanel == ELxMainMenuPanel::MainMenu && MenuFlow->CanContinueGame();
}

ESlateVisibility ULxMainMenuWidget::GetMenuSelectionVisibility(FName ButtonName) const
{
	const auto* Button = Cast<UButton>(GetWidgetFromName(ButtonName));
	if (!Button) return ESlateVisibility::Hidden;
	const FButtonStyle& Style = Button->GetStyle();
	return Style.Normal == Style.Hovered ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
}

ESlateVisibility ULxMainMenuWidget::GetContinueSelectionVisibility() const
{
	return GetMenuSelectionVisibility(TEXT("继续游戏"));
}

ESlateVisibility ULxMainMenuWidget::GetWorldSelectionVisibility() const
{
	return GetMenuSelectionVisibility(TEXT("打开存档"));
}

ESlateVisibility ULxMainMenuWidget::GetSettingsSelectionVisibility() const
{
	return GetMenuSelectionVisibility(TEXT("打开设置"));
}

ESlateVisibility ULxMainMenuWidget::GetQuitSelectionVisibility() const
{
	return GetMenuSelectionVisibility(TEXT("退出游戏"));
}

void ULxMainMenuWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	ReceiveMenuChanged();
	RefreshCharacterPages();
	if (auto* Panel = Cast<ULxCharacterPanelWidget>(GetWidgetFromName(TEXT("角色管理窗口"))); Panel && Panel->IsVisible()) Panel->RefreshCharacters();
	if (auto* SavePanel = Cast<ULxWorldSavePanelWidget>(GetWidgetFromName(TEXT("地图存档界面"))))
	{
		SavePanel->SetMenuOwner(this); SavePanel->RefreshSaves();
	}
}
