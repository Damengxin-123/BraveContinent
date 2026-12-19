#include "LxWorldSavePanelWidget.h"

#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Overlay.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "LxMainMenuWidget.h"
#include "LxWorldSaveEntryWidget.h"

void ULxWorldSavePanelWidget::NativeConstruct()
{
	SetIsFocusable(true);
	Super::NativeConstruct();
	if (!Menu.IsValid()) Menu = GetTypedOuter<ULxMainMenuWidget>();
	if (CreateButton) CreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestCreateSave);
	if (DeleteButton) DeleteButton->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestDeleteSave);
	if (StartButton) StartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::StartSelectedSave);
	if (CancelButton) CancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToMainMenu);
	if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToMainMenu);
	if (ConfirmButton) ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmDialog);
	if (DialogCancelButton) DialogCancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::CancelDialog);
	if (DialogLayer) DialogLayer->SetVisibility(ESlateVisibility::Collapsed);
	RefreshSaves();
}

void ULxWorldSavePanelWidget::NativeDestruct()
{
	for (UButton* Button : {CreateButton.Get(), DeleteButton.Get(), StartButton.Get(), CancelButton.Get(), CloseButton.Get(), ConfirmButton.Get(), DialogCancelButton.Get()})
		if (Button) Button->OnClicked.RemoveAll(this);
	PendingDeleteID.Invalidate(); Menu.Reset();
	Super::NativeDestruct();
}

void ULxWorldSavePanelWidget::SetMenuOwner(ULxMainMenuWidget* InMenu)
{
	Menu = InMenu;
}

void ULxWorldSavePanelWidget::RefreshSaves()
{
	ProfilesSnapshot = Menu.IsValid() ? Menu->GetWorlds() : TArray<FLxSaveProfile>();
	SelectedSaveID = Menu.IsValid() ? Menu->GetSelectedWorldID() : FGuid();
	SaveStatusSnapshot = Menu.IsValid() ? Menu->GetStatusText() : FText::GetEmpty();
	bSaveSelectionEnabled = Menu.IsValid() && Menu->CanInteract();
	bStartFromSaveEnabled = bSaveSelectionEnabled && Menu->CanEnterGame();
	RequestUIRefresh();
}

void ULxWorldSavePanelWidget::FocusSavePanel()
{
	if (DialogLayer) DialogLayer->SetVisibility(ESlateVisibility::Collapsed);
	if (GetOwningLocalPlayer() && GetCachedWidget().IsValid()) SetKeyboardFocus();
}

void ULxWorldSavePanelWidget::RequestCreateSave()
{
	if (!Menu.IsValid() || !Menu->CanInteract() || !DialogLayer) return;
	bCreatingSave = true; PendingDeleteID.Invalidate();
	if (DialogTitle) DialogTitle->SetText(FText::FromString(TEXT("新建地图存档")));
	if (DialogMessage) DialogMessage->SetText(FText::FromString(TEXT("为这段新的旅程取一个名称。")));
	if (ConfirmText) ConfirmText->SetText(FText::FromString(TEXT("创建存档")));
	DialogLayer->SetVisibility(ESlateVisibility::Visible);
	if (NewNameInput)
	{
		NewNameInput->SetVisibility(ESlateVisibility::Visible); NewNameInput->SetText(FText::FromString(TEXT("新的旅程")));
		if (GetOwningLocalPlayer()) NewNameInput->SetKeyboardFocus();
	}
}

void ULxWorldSavePanelWidget::RequestDeleteSave()
{
	if (!Menu.IsValid() || !Menu->CanInteract() || !DialogLayer) return;
	PendingDeleteID = Menu->GetSelectedWorldID();
	const TArray<FLxSaveProfile> Profiles = Menu->GetWorlds();
	const FLxSaveProfile* Selected = Profiles.FindByPredicate([this](const FLxSaveProfile& Profile) { return Profile.ID == PendingDeleteID; });
	if (!Selected) return;
	bCreatingSave = false;
	if (DialogTitle) DialogTitle->SetText(FText::FromString(TEXT("删除地图存档")));
	if (DialogMessage) DialogMessage->SetText(FText::FromString(FString::Printf(TEXT("确定删除“%s”吗？"), *Selected->Name)));
	if (ConfirmText) ConfirmText->SetText(FText::FromString(TEXT("删除存档")));
	if (NewNameInput) NewNameInput->SetVisibility(ESlateVisibility::Collapsed);
	DialogLayer->SetVisibility(ESlateVisibility::Visible);
	if (DialogCancelButton && GetOwningLocalPlayer()) DialogCancelButton->SetKeyboardFocus();
}

void ULxWorldSavePanelWidget::ConfirmDialog()
{
	if (!Menu.IsValid() || !Menu->CanInteract() || !DialogLayer || DialogLayer->GetVisibility() == ESlateVisibility::Collapsed) return;
	const int32 BeforeCount = Menu->GetWorlds().Num();
	if (bCreatingSave)
	{
		const FString Name = NewNameInput ? NewNameInput->GetText().ToString().TrimStartAndEnd() : FString();
		if (Name.IsEmpty()) { if (DialogMessage) DialogMessage->SetText(FText::FromString(TEXT("请输入存档名称。"))); return; }
		Menu->CreateWorld(Name);
	}
	else
	{
		if (Menu->GetSelectedWorldID() != PendingDeleteID) { CancelDialog(); return; }
		Menu->DeleteSelectedWorld();
	}
	if (BeforeCount != Menu->GetWorlds().Num()) CancelDialog();
	else if (DialogMessage) DialogMessage->SetText(Menu->GetStatusText());
}

void ULxWorldSavePanelWidget::CancelDialog()
{
	if (DialogLayer) DialogLayer->SetVisibility(ESlateVisibility::Collapsed);
	PendingDeleteID.Invalidate();
	if (GetOwningLocalPlayer() && GetCachedWidget().IsValid()) SetKeyboardFocus();
}

void ULxWorldSavePanelWidget::StartSelectedSave()
{
	if (Menu.IsValid() && Menu->CanEnterGame()) Menu->EnterGame();
}

void ULxWorldSavePanelWidget::ReturnToMainMenu()
{
	if (!Menu.IsValid() || !Menu->CanInteract()) return;
	CancelDialog(); Menu->ClosePanel();
}

FReply ULxWorldSavePanelWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape)
	{
		if (DialogLayer && DialogLayer->GetVisibility() != ESlateVisibility::Collapsed) CancelDialog();
		else ReturnToMainMenu();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

void ULxWorldSavePanelWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (!SaveList) return;
	const TArray<FLxSaveProfile>& Profiles = ProfilesSnapshot;
	const FGuid SelectedID = SelectedSaveID;
	bool bRebuild = SaveList->GetChildrenCount() != Profiles.Num();
	for (int32 Index = 0; !bRebuild && Index < Profiles.Num(); ++Index)
	{
		auto* Entry = Cast<ULxWorldSaveEntryWidget>(SaveList->GetChildAt(Index));
		bRebuild = !Entry || Entry->GetWorldID() != Profiles[Index].ID;
	}
	if (bRebuild)
	{
		SaveList->ClearChildren();
		if (EntryWidgetClass) for (int32 Index = 0; Index < Profiles.Num(); ++Index)
		{
			auto* Entry = NewObject<ULxWorldSaveEntryWidget>(this, EntryWidgetClass, NAME_None, RF_Transient);
			Entry->Initialize(); Entry->SetSaveProfile(Menu.Get(), Profiles[Index], Profiles[Index].ID == SelectedID);
			auto* EntrySlot = SaveList->AddChildToVerticalBox(Entry);
			EntrySlot->SetHorizontalAlignment(HAlign_Fill); EntrySlot->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
		}
	}
	for (int32 Index = 0; Index < SaveList->GetChildrenCount() && Profiles.IsValidIndex(Index); ++Index)
		if (auto* Entry = Cast<ULxWorldSaveEntryWidget>(SaveList->GetChildAt(Index))) Entry->SetSaveProfile(Menu.Get(), Profiles[Index], Profiles[Index].ID == SelectedID);
	const FLxSaveProfile* Selected = Profiles.FindByPredicate([&SelectedID](const FLxSaveProfile& Profile) { return Profile.ID == SelectedID; });
	if (SelectionText) SelectionText->SetText(FText::FromString(Selected ? TEXT("已选择：") + Selected->Name : TEXT("尚未选择存档")));
	if (CountText) CountText->SetText(FText::FromString(FString::Printf(TEXT("共 %d 个存档"), Profiles.Num())));
	if (EmptyStateText) EmptyStateText->SetVisibility(Profiles.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (StatusText) StatusText->SetText(SaveStatusSnapshot);
	const bool bCanInteract = bSaveSelectionEnabled;
	if (CreateButton) CreateButton->SetIsEnabled(bCanInteract);
	if (DeleteButton) DeleteButton->SetIsEnabled(bCanInteract && Selected);
	if (StartButton) StartButton->SetIsEnabled(bStartFromSaveEnabled && Selected);
	if (CancelButton) CancelButton->SetIsEnabled(bCanInteract);
	if (CloseButton) CloseButton->SetIsEnabled(bCanInteract);
	for (UWidget* Entry : SaveList->GetAllChildren()) Entry->SetIsEnabled(bCanInteract);
	ReceiveSavesChanged();
}
