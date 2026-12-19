#include "LxCharacterPanelWidget.h"
#include "LxMainMenuWidget.h"
#include "LxCharacterEntryWidget.h"
#include "LxConfirmDialogWidget.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"

void ULxCharacterPanelWidget::CloseUIDisplay()
{
	EndUIDrag();
	Cancel();
}

void ULxCharacterPanelWidget::NativeConstruct()
{
	Super::NativeConstruct(); SetIsFocusable(true);
	if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("RaceCombo")))) Combo->OnSelectionChanged.AddUniqueDynamic(this, &ThisClass::HandleRaceChanged);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("CreateButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestCreate);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("DeleteButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::RequestDelete);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("SelectButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::UseSelected);
	if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("SubmitButton")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitCreate);
	for (const TCHAR* Name : {TEXT("CancelButton"), TEXT("CloseButton")})
		if (auto* Button = Cast<UButton>(GetWidgetFromName(Name))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Cancel);
	if (auto* Dialog = Cast<ULxConfirmDialogWidget>(GetWidgetFromName(TEXT("删除确认"))))
		Dialog->OnResponse.AddUniqueDynamic(this, &ThisClass::HandleDeleteResponse);
}

void ULxCharacterPanelWidget::OpenPanel(ULxMainMenuWidget* Owner)
{
	Menu = Owner; PendingDeleteID.Invalidate();
	if (bCreationMode)
	{
		if (auto* Input = Cast<UEditableTextBox>(GetWidgetFromName(TEXT("NameInput")))) Input->SetText(FText::GetEmpty());
		if (auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("RaceCombo"))))
		{
			Combo->ClearOptions();
			if (Menu.IsValid()) for (const FString& Name : Menu->GetRaceOptions()) Combo->AddOption(Name);
			if (Combo->GetOptionCount() > 0) Combo->SetSelectedIndex(0);
		}
		if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("StatusText")))) Text->SetText(FText::GetEmpty());
	}
	else
	{
		FLxSaveProfile Profile; PendingCharacterID = Menu.IsValid() && Menu->GetSelectedCharacter(Profile) ? Profile.ID : FGuid();
		if (auto* Dialog = GetWidgetFromName(TEXT("删除确认"))) Dialog->SetVisibility(ESlateVisibility::Collapsed);
		if (auto* Host = GetWidgetFromName(TEXT("窗口定位"))) Host->SetIsEnabled(true);
	}
	SetVisibility(ESlateVisibility::Visible); RefreshCharacters();
	if (GetOwningLocalPlayer()) SetKeyboardFocus();
}

void ULxCharacterPanelWidget::RefreshCharacters()
{
	CharacterProfilesSnapshot = Menu.IsValid() ? Menu->GetCharacters() : TArray<FLxSaveProfile>();
	FLxSaveProfile Current;
	SelectedCharacterSnapshot = Menu.IsValid() && Menu->GetSelectedCharacter(Current) ? Current.ID : FGuid();
	RequestUIRefresh();
}

void ULxCharacterPanelWidget::SelectPending(const FGuid& CharacterID)
{
	if (!Menu.IsValid()) return;
	if (auto* Dialog = GetWidgetFromName(TEXT("删除确认")); Dialog && Dialog->GetVisibility() != ESlateVisibility::Collapsed) return;
	if (Menu->GetCharacters().ContainsByPredicate([&CharacterID](const FLxSaveProfile& P) { return P.ID == CharacterID; }))
	{ PendingCharacterID = CharacterID; RefreshCharacters(); }
}

void ULxCharacterPanelWidget::UseSelected()
{
	if (PendingDeleteID.IsValid()) return;
	if (Menu.IsValid() && Menu->SelectCharacterByID(PendingCharacterID)) Menu->CloseCharacterWindows();
}

void ULxCharacterPanelWidget::RequestCreate()
{
	if (PendingDeleteID.IsValid()) return;
	if (Menu.IsValid()) Menu->OpenCharacterPanel();
}

void ULxCharacterPanelWidget::RequestDelete()
{
	if (!Menu.IsValid() || !Menu->CanInteract()) return;
	const auto Profiles = Menu->GetCharacters();
	const auto* Profile = Profiles.FindByPredicate([this](const FLxSaveProfile& P) { return P.ID == PendingCharacterID; }); if (!Profile) return;
	PendingDeleteID = Profile->ID;
	if (auto* Host = GetWidgetFromName(TEXT("窗口定位"))) Host->SetIsEnabled(false);
	if (auto* Dialog = Cast<ULxConfirmDialogWidget>(GetWidgetFromName(TEXT("删除确认"))))
		Dialog->OpenDialog(FText::FromString(TEXT("删除角色")), FText::FromString(FString::Printf(TEXT("确定删除角色“%s”吗？\n\n该角色存档将被永久删除，此操作无法撤销。"), *Profile->Name)), FText::FromString(TEXT("删除角色")));
}

void ULxCharacterPanelWidget::HandleDeleteResponse(bool bConfirmed)
{
	const FGuid Target = PendingDeleteID; PendingDeleteID.Invalidate();
	if (auto* Host = GetWidgetFromName(TEXT("窗口定位"))) Host->SetIsEnabled(true);
	if (bConfirmed && Menu.IsValid() && !Menu->DeleteCharacterByID(Target))
		if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("StatusText")))) Text->SetText(Menu->GetStatusText());
	RefreshCharacters(); if (GetOwningLocalPlayer()) SetKeyboardFocus();
}

void ULxCharacterPanelWidget::SubmitCreate()
{
	if (!Menu.IsValid() || !Menu->CanInteract()) return;
	auto* Input = Cast<UEditableTextBox>(GetWidgetFromName(TEXT("NameInput")));
	auto* Combo = Cast<UComboBoxString>(GetWidgetFromName(TEXT("RaceCombo")));
	FString Error;
	const FString Name = Input ? Input->GetText().ToString().TrimStartAndEnd() : FString();
	if (Name.IsEmpty()) Error = TEXT("请输入角色名称。");
	else if (!Combo || Combo->GetSelectedIndex() < 0) Error = TEXT("请选择人类男性或人类女性。");
	else
	{
		const int32 PreviousCount = Menu->GetCharacterCount();
		Menu->CreateCharacterByRaceIndex(Name, Combo->GetSelectedIndex());
		if (Menu->GetCharacterCount() > PreviousCount) return;
		Error = Menu->GetStatusText().ToString();
	}
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("StatusText")))) Text->SetText(FText::FromString(Error));
}

void ULxCharacterPanelWidget::HandleRaceChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("RacePreviewText")))) Text->SetText(FText::FromString(SelectedItem.IsEmpty() ? TEXT("请选择角色类型") : SelectedItem));
}

void ULxCharacterPanelWidget::Cancel()
{
	if (auto* Dialog = Cast<ULxConfirmDialogWidget>(GetWidgetFromName(TEXT("删除确认"))); Dialog && Dialog->GetVisibility() != ESlateVisibility::Collapsed)
	{ Dialog->Cancel(); return; }
	if (Menu.IsValid()) Menu->CancelCharacterWindow();
}

FReply ULxCharacterPanelWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape) { Cancel(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(Geometry, Event);
}

void ULxCharacterPanelWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (!Menu.IsValid()) return;
	if (bCreationMode) { ReceiveCharactersChanged(); return; }
	const auto& Profiles = CharacterProfilesSnapshot;
	if (!Profiles.ContainsByPredicate([this](const FLxSaveProfile& P) { return P.ID == PendingCharacterID; }))
		PendingCharacterID = Profiles.IsEmpty() ? FGuid() : Profiles[0].ID;
	const FGuid SelectedID = SelectedCharacterSnapshot;
	if (auto* List = Cast<UVerticalBox>(GetWidgetFromName(TEXT("CharacterList"))); List && EntryWidgetClass)
	{
		// 只在条目数量改变时重建，点击选中不会在按钮回调期间销毁自身。
		if (List->GetChildrenCount() != Profiles.Num())
		{
			List->ClearChildren();
			for (int32 Index = 0; Index < Profiles.Num(); ++Index)
			{
				auto* Entry = NewObject<ULxCharacterEntryWidget>(this, EntryWidgetClass, NAME_None, RF_Transient); Entry->Initialize();
				List->AddChildToVerticalBox(Entry)->SetPadding(FMargin(2, 2));
			}
		}
		for (int32 Index = 0; Index < Profiles.Num(); ++Index)
			if (auto* Entry = Cast<ULxCharacterEntryWidget>(List->GetChildAt(Index)))
				Entry->SetEntry(this, Profiles[Index], Menu->GetCharacterRaceByID(Profiles[Index].ID), Profiles[Index].ID == PendingCharacterID, Profiles[Index].ID == SelectedID);
	}
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("CountText")))) Text->SetText(FText::FromString(FString::Printf(TEXT("%d 个角色"), Profiles.Num())));
	const auto* Selected = Profiles.FindByPredicate([this](const FLxSaveProfile& P) { return P.ID == PendingCharacterID; });
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("SelectionText")))) Text->SetText(FText::FromString(Selected ? TEXT("已选角色：") + Selected->Name : TEXT("尚未选择角色")));
	if (auto* Empty = GetWidgetFromName(TEXT("EmptyText"))) Empty->SetVisibility(Profiles.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	for (const TCHAR* Name : {TEXT("DeleteButton"), TEXT("SelectButton")})
		if (auto* Button = GetWidgetFromName(Name)) Button->SetIsEnabled(Selected && Menu->CanInteract());
	ReceiveCharactersChanged();
}
