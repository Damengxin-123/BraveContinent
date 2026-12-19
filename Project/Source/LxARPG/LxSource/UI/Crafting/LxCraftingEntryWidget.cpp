#include "LxCraftingEntryWidget.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "LxEquipmentCraftingWidget.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"

bool ULxCraftingEntryViewData::TriggerSelection()
{
    ULxEquipmentCraftingWidget* Window = OwnerWindow.Get();
    ULxManagedManufacturingModule* Manufacturing = Window ? Window->GetManufacturingComponent() : nullptr;
    ULxEquipment* Equipment = Manufacturing ? Manufacturing->GetSelectedEquipment() : nullptr;
    if (!Equipment || Equipment->GetInstanceID() != EquipmentID || Manufacturing->IsRequestPending()) return false;
    const TArray<FLxEquipmentEntry> Entries = Equipment->GetNormalEntries();
    if (Entries.Num() == NormalCount && Entries.IsValidIndex(NormalIndex)
        && Entries[NormalIndex].EntryID == EntryID && Entries[NormalIndex].Proportion == Proportion)
    {
        Window->SelectNormalEntry(NormalIndex);
        return true;
    }
    return false;
}

void ULxCraftingEntryWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
    EntryData = Cast<ULxCraftingEntryViewData>(ListItemObject);
    RefreshEntryPresentation();
}

void ULxCraftingEntryWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("调整")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::AdjustRow);
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("移除")))) Button->OnClicked.AddUniqueDynamic(this, &ThisClass::RemoveRow);
    RefreshEntryPresentation();
}

void ULxCraftingEntryWidget::NativeOnEntryReleased()
{
    EntryData = nullptr;
    RefreshEntryPresentation();
    IUserObjectListEntry::NativeOnEntryReleased();
}

void ULxCraftingEntryWidget::AdjustRow()
{
    auto* Module = EntryData && EntryData->OwnerWindow.IsValid() ? EntryData->OwnerWindow->GetManufacturingComponent() : nullptr;
    if (Module && EntryData->TriggerSelection()) Module->RequestCraft(ELxEquipmentCraftOperation::AdjustEntries);
}

void ULxCraftingEntryWidget::RemoveRow()
{
    auto* Module = EntryData && EntryData->OwnerWindow.IsValid() ? EntryData->OwnerWindow->GetManufacturingComponent() : nullptr;
    if (Module && EntryData->TriggerSelection()) Module->RequestCraft(ELxEquipmentCraftOperation::RemoveEntry);
}

void ULxCraftingEntryWidget::TriggerEntrySelection()
{
    if (EntryData) EntryData->TriggerSelection();
}

FReply ULxCraftingEntryWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && EntryData && EntryData->NormalIndex != INDEX_NONE)
    {
        TriggerEntrySelection();
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void ULxCraftingEntryWidget::RefreshEntryPresentation()
{
    if (CraftEntryLabel) CraftEntryLabel->SetText(EntryData ? EntryData->Label : FText::GetEmpty());
    if (CraftEntryValue) CraftEntryValue->SetText(EntryData ? EntryData->Value : FText::GetEmpty());
    if (CraftEntryProportion)
    {
        // 比例按百分数保留最多两位小数，不截断超过 100% 的结果。
        FNumberFormattingOptions Format;
        Format.SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(2).SetUseGrouping(false);
        CraftEntryProportion->SetText(EntryData
            ? FText::Format(NSLOCTEXT("LxEquipmentCraftingUI", "EntryProportion", "生效 {0}"), FText::AsPercent(EntryData->Proportion, &Format))
            : FText::GetEmpty());
    }
    if (CraftEntryGlyph) CraftEntryGlyph->SetText(EntryData ? FText::FromString(EntryData->NormalIndex == INDEX_NONE ? TEXT("◆") : TEXT("◇")) : FText::GetEmpty());
    if (CraftEntrySelection) CraftEntrySelection->SetVisibility(EntryData && EntryData->bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    SetToolTipText(EntryData ? EntryData->Description : FText::GetEmpty());
}
