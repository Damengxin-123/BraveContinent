#include "LxEquipmentCraftingWidget.h"

#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Internationalization/Regex.h"
#include "LxCraftingEntryWidget.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemDragInfo.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    /** 复用蓝图中已有按钮的文本与版式。 */
    bool SetCraftButtonLabel(UWidget* Widget, const FText& Label)
    {
        if (auto* Text = Cast<UTextBlock>(Widget))
        {
            Text->SetText(Label);
            return true;
        }
        if (const auto* Panel = Cast<UPanelWidget>(Widget))
            for (UWidget* Child : Panel->GetAllChildren())
                if (SetCraftButtonLabel(Child, Label)) return true;
        return false;
    }
}

void ULxCraftingGridWidget::SetManufacturingComponent(ULxManagedManufacturingModule* Component)
{
    Manufacturing = Component;
    SetItemSlotData(Component ? Component->GetSelectedSlot() : nullptr);
    if (EquipmentIcon)
    {
        EquipmentIcon->SetBrushFromTexture(GetCurrentItem() ? GetDisplayIcon() : nullptr);
        EquipmentIcon->SetVisibility(GetCurrentItem() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
    if (EmptyHint) EmptyHint->SetVisibility(GetCurrentItem() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void ULxCraftingGridWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetManufacturingComponent(Manufacturing);
}

bool ULxCraftingGridWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    SetDragHoverSelected(false);
    const ULxItemDragInfo* Drag = Cast<ULxItemDragInfo>(Operation);
    return Manufacturing && Drag && Manufacturing->SelectEquipment(Drag->SourceSlot);
}

FReply ULxCraftingGridWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) { return FReply::Handled(); }
FReply ULxCraftingGridWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) { return FReply::Handled(); }
void ULxCraftingGridWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& Operation) { Operation = nullptr; }

void ULxEquipmentCraftingWidget::SetManufacturingComponent(ULxManagedManufacturingModule* Component)
{
    if (Manufacturing)
    {
        Manufacturing->OnManufacturingChanged.RemoveAll(this);
        Manufacturing->OnEquipmentCrafted.RemoveAll(this);
    }
    Manufacturing = Component;
    if (Manufacturing)
    {
        Manufacturing->OnManufacturingChanged.AddUObject(this, &ULxEquipmentCraftingWidget::RefreshCrafting);
        Manufacturing->OnEquipmentCrafted.AddDynamic(this, &ULxEquipmentCraftingWidget::HandleCompleted);
    }
    RefreshCrafting();
}

bool ULxEquipmentCraftingWidget::GetQuickItemContainer_Implementation(FLxItemContainerAddress& OutContainer) const
{
    OutContainer = FLxItemContainerAddress();
    return false;
}

ULxItemTransferTicket* ULxEquipmentCraftingWidget::PrepareQuickItemTransfer_Implementation(ULxItemSlotData* SourceSlot, FText& OutReason)
{
    OutReason = NSLOCTEXT("LxItemOperations", "CraftingExtractDenied", "打造格子仅显示装备链接，不能从这里提取物品");
    return nullptr;
}

bool ULxEquipmentCraftingWidget::CanReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket, FText& OutReason) const
{
    if (!IsVisible() || !GetIsEnabled() || !Manufacturing)
    {
        OutReason = NSLOCTEXT("LxItemOperations", "CraftingWindowInvalid", "装备打造窗口已失效");
        return false;
    }
    if (!IsValid(Ticket) || Ticket->IsCompleted() || !IsValid(Ticket->SourceSlot)
        || Ticket->SourceSlot->GetSlotType() != ELxItemSlotType::Backpack
        || Ticket->SourceSlot->GetItem() != Ticket->Item || Ticket->Count != 1
        || !Cast<ULxEquipment>(Ticket->Item)
        || !LxSafeItemOperations::MatchesExpectedRecord(Ticket->SourceSlot, Ticket->ExpectedItem))
    {
        OutReason = NSLOCTEXT("LxItemOperations", "CraftingLinkInvalid", "只能从背包快速链接完整装备，来源物品不能发生变化");
        return false;
    }
    return Manufacturing->CanSelectEquipment(Ticket->SourceSlot, OutReason);
}

bool ULxEquipmentCraftingWidget::ReceiveQuickItemTransfer_Implementation(ULxItemTransferTicket* Ticket,
    const FLxItemOperationRequest& Request, ULxUIBaseObject* SourceWindow, FText& OutReason)
{
    if (!CanReceiveQuickItemTransfer_Implementation(Ticket, OutReason)) return false;
    // 装备选择及蓝图结果事件可能关闭页面或触发回收，整个同步交接保持相关对象存活。
    TStrongObjectPtr<ULxItemTransferTicket> ProtectedTicket(Ticket);
    TStrongObjectPtr<ULxEquipmentCraftingWidget> ProtectedWindow(this);
    TStrongObjectPtr<ULxUIBaseObject> ProtectedSource(SourceWindow);
    if (Request.Kind != ELxItemOperationKind::QuickTransfer || Request.Source.Kind != ELxItemContainerKind::Backpack
        || Request.SourceSlotIndex != Ticket->SourceSlot->GetSlotIndex()
        || !LxSafeItemOperations::MatchesExpectedRecord(Ticket->SourceSlot, Request.ExpectedItem)
        || !Manufacturing->SelectEquipment(Ticket->SourceSlot))
    {
        OutReason = NSLOCTEXT("LxItemOperations", "CraftingLinkFailed", "装备来源或打造状态已变化，未修改物品");
        return false;
    }
    // 选择只保存原装备身份与槽位引用，终结凭证不移除来源，也不消耗金币。
    Ticket->Cancel();
    FLxItemOperationResult Result;
    Result.RequestId = Request.RequestId;
    Result.Kind = ELxItemOperationKind::QuickTransfer;
    Result.bSucceeded = true;
    Result.Message = NSLOCTEXT("LxItemOperations", "CraftingLinked", "装备已链接到打造格子");
    ILxItemQuickTransferInterface::Execute_NotifyQuickItemOperationResult(this, Result);
    if (IsValid(SourceWindow) && SourceWindow->GetClass()->ImplementsInterface(ULxItemQuickTransferInterface::StaticClass()))
        ILxItemQuickTransferInterface::Execute_NotifyQuickItemOperationResult(SourceWindow, Result);
    return true;
}

void ULxEquipmentCraftingWidget::NotifyQuickItemOperationResult_Implementation(const FLxItemOperationResult& Result)
{
    LastItemOperationResult = Result;
    if (ResultText) ResultText->SetText(Result.Message);
    OnItemOperationCompleted(Result);
}

void ULxEquipmentCraftingWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (EnhanceButton) EnhanceButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleEnhance);
    if (AdjustButton) AdjustButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleAdjust);
    if (AddButton) AddButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleAdd);
    if (RemoveButton) RemoveButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleRemove);
    if (ClearButton) ClearButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleClear);
    if (CloseButton) CloseButton->OnClicked.AddUniqueDynamic(this, &ULxEquipmentCraftingWidget::HandleClose);
    RefreshCrafting();
}

void ULxEquipmentCraftingWidget::NativeDestruct()
{
    SetManufacturingComponent(nullptr);
    Super::NativeDestruct();
}

void ULxEquipmentCraftingWidget::SelectNormalEntry(int32 EntryIndex)
{
    if (Manufacturing) Manufacturing->SelectNormalEntry(EntryIndex);
}

void ULxEquipmentCraftingWidget::RefreshEntryLists(ULxEquipment* Equipment)
{
    const FGuid EquipmentID = Equipment ? Equipment->GetInstanceID() : FGuid();
    const float ScrollOffset = NormalEntriesList && EquipmentID == DisplayedEquipmentID ? NormalEntriesList->GetScrollOffset() : 0.f;
    TArray<UObject*> BaseItems, NormalItems;
    if (Equipment)
    {
        const TArray<FLxEquipmentEntry> NormalEntries = Equipment->GetNormalEntries();
        int32 NormalIndex = 0;
        for (const FLxItemEntryRuntimeInfo& Entry : Equipment->GetItemEntryRuntimeInfoList())
        {
            if (!Entry.EntryObject) continue;
            auto* Data = NewObject<ULxCraftingEntryViewData>(this);
            FString Description = Entry.EntryObject->GetDisplayNameWithScale(Equipment->GetItemEntryEffectMultiplier()).ToString();
            // 沿用装备效果的实际显示数值，去除富文本标记后交给统一字体显示。
            int32 Begin = Description.Find(TEXT("<"));
            while (Begin != INDEX_NONE)
            {
                const int32 End = Description.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Begin);
                if (End == INDEX_NONE) break;
                Description.RemoveAt(Begin, End - Begin + 1);
                Begin = Description.Find(TEXT("<"));
            }
            Data->Label = FText::FromString(Description);
            Data->Description = Data->Label;
            // 简单属性只有一个数值时分列展示，复杂词条保留完整语义。
            if (Entry.EntryObject->GetEntryType() == ELxEntryType::AttributeGain)
            {
                const FRegexPattern Pattern(TEXT("[+＋\\-－]?[0-9]+(?:\\.[0-9]+)?[%％]?"));
                FRegexMatcher Matcher(Pattern, Description);
                if (Matcher.FindNext())
                {
                    const FString Value = Matcher.GetCaptureGroup(0);
                    const int32 BeginValue = Matcher.GetMatchBeginning(), EndValue = Matcher.GetMatchEnding();
                    if (!Matcher.FindNext())
                    {
                        FString Label = Description.Left(BeginValue) + Description.Mid(EndValue);
                        Label.TrimStartAndEndInline();
                        if (!Label.IsEmpty()) { Data->Label = FText::FromString(Label); Data->Value = FText::FromString(Value); }
                    }
                }
            }
            Data->OwnerWindow = this;
            Data->EquipmentID = EquipmentID;
            // 基础词条也提供原始生效比例，行内属性数值继续使用装备强化后的效果。
            Data->Proportion = Entry.EntryObject->GetEntryQuote().EntryProportion;
            if (Entry.EntryLogicType == ELxEntryLogicType::Normal && NormalEntries.IsValidIndex(NormalIndex))
            {
                Data->NormalIndex = NormalIndex;
                Data->NormalCount = NormalEntries.Num();
                Data->EntryID = NormalEntries[NormalIndex].EntryID;
                Data->Proportion = NormalEntries[NormalIndex].Proportion;
                Data->bSelected = Manufacturing && Manufacturing->GetSelectedNormalEntryIndex() == NormalIndex;
                Data->Description = FText::FromString(Description + FString::Printf(TEXT("\n生效比例 %.0f%%"), Data->Proportion * 100.f));
                NormalItems.Add(Data);
                ++NormalIndex;
            }
            else if (Entry.EntryLogicType == ELxEntryLogicType::Base) BaseItems.Add(Data);
        }
    }
    if (BaseEntriesList) BaseEntriesList->SetListItems(BaseItems);
    if (BaseEntriesHintText)
    {
        BaseEntriesHintText->SetText(FText::FromString(Equipment ? TEXT("此装备没有基础词条") : TEXT("放入装备后显示基础词条")));
        BaseEntriesHintText->SetVisibility(BaseItems.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    }
    if (NormalEntriesList)
    {
        NormalEntriesList->SetListItems(NormalItems);
        NormalEntriesList->SetScrollOffset(ScrollOffset);
    }
    DisplayedEquipmentID = EquipmentID;
}

void ULxEquipmentCraftingWidget::RefreshCrafting()
{
	RequestUIRefresh();
}

void ULxEquipmentCraftingWidget::HandleEnhance() { if (Manufacturing) Manufacturing->RequestCraft(ELxEquipmentCraftOperation::Enhance); }
void ULxEquipmentCraftingWidget::HandleAdjust()
{
    if (!Manufacturing) return;
    if (Manufacturing->IsGemService()) Manufacturing->CycleGem();
    else Manufacturing->RequestCraft(ELxEquipmentCraftOperation::AdjustEntries);
}
void ULxEquipmentCraftingWidget::HandleAdd()
{
    if (Manufacturing) Manufacturing->RequestCraft(Manufacturing->IsGemService()
        ? ELxEquipmentCraftOperation::SocketGem : ELxEquipmentCraftOperation::AddEntry);
}
void ULxEquipmentCraftingWidget::HandleRemove()
{
    if (Manufacturing) Manufacturing->RequestCraft(Manufacturing->IsGemService()
        ? ELxEquipmentCraftOperation::RemoveGem : ELxEquipmentCraftOperation::RemoveEntry);
}
void ULxEquipmentCraftingWidget::HandleClear() { if (Manufacturing) Manufacturing->ClearSelection(); }
void ULxEquipmentCraftingWidget::HandleClose() { CloseUIDisplay(); }
void ULxEquipmentCraftingWidget::HandleCompleted(const FLxEquipmentCraftResult& Result) {
	PresentCraftResult(Result);
	CompletionSnapshot = Result;
	bCompletionPending = true;
	RequestUIRefresh();
}

void ULxEquipmentCraftingWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
    if (bCompletionPending)
    {
        bCompletionPending = false;
        OnCraftingCompleted(CompletionSnapshot);
    }
    // 同步已有蓝图布局中的固定提示，避免继续显示旧的快速转移快捷键。
    if (UTextBlock* QuickTransferHint = Cast<UTextBlock>(GetWidgetFromName(TEXT("装备拖入说明"))))
        QuickTransferHint->SetText(FText::FromString(TEXT("将背包装备放入打造格\nCtrl＋左键可快速链接")));
    if (EquipmentGrid) { EquipmentGrid->SetOwningUIManager(GetOwningUIManager()); EquipmentGrid->SetManufacturingComponent(Manufacturing); }
    ULxEquipment* Equipment = Manufacturing ? Manufacturing->GetSelectedEquipment() : nullptr;
    RefreshEntryLists(Equipment);
    if (EquipmentNameText) EquipmentNameText->SetText(Equipment ? Equipment->ItemDisplayName() : FText::FromString(TEXT("尚未放入装备")));
    if (EquipmentRarityText) EquipmentRarityText->SetText(Equipment ? StaticEnum<ELxItemRarityType>()->GetDisplayNameTextByValue(int64(Equipment->ItemRarity())) : FText::FromString(TEXT("—")));
    if (EquipmentEnhancementText) EquipmentEnhancementText->SetText(FText::FromString(Equipment ? FString::Printf(TEXT("%.0f%%"), Equipment->GetEnhancement() * 100.f) : TEXT("—")));
    if (EquipmentEntryCountText) EquipmentEntryCountText->SetText(FText::FromString(Equipment ? FString::Printf(TEXT("%d / 20"), Equipment->GetNormalEntries().Num()) : TEXT("0 / 20")));
    if (CraftEntryHintText) CraftEntryHintText->SetText(FText::FromString(Manufacturing && Manufacturing->GetSelectedNormalEntryIndex() != INDEX_NONE
        ? TEXT("已选中普通词条，可调整或移除。") : TEXT("先选择需要调整或移除的普通词条。")));
    if (EquipmentSummary)
    {
        EquipmentSummary->SetText(Equipment ? FText::FromString(FString::Printf(TEXT("%s  ·  %s\n强化度 %.0f%%  ·  普通词条 %d / 20%s"),
            *Equipment->ItemDisplayName().ToString(), *StaticEnum<ELxItemRarityType>()->GetDisplayNameTextByValue(int64(Equipment->ItemRarity())).ToString(),
            Equipment->GetEnhancement() * 100.f, Equipment->GetNormalEntries().Num(), Equipment->HasFixedEntries() ? TEXT("  ·  固定词条") : TEXT("")))
            : FText::FromString(TEXT("拖入背包或装备栏中的装备，或在背包按Ctrl＋左键快速链接")));
    }
    if (GoldText) GoldText->SetText(FText::FromString(FString::Printf(TEXT("持有金币  %d"), Manufacturing ? Manufacturing->GetGoldCount() : 0)));
    if (ResultText) ResultText->SetText(Manufacturing && !Manufacturing->GetLastResult().Message.IsEmpty()
        ? Manufacturing->GetLastResult().Message : FText::FromString(TEXT("选择装备后，可查看每项操作的金币费用与成功率")));
    if (EntriesText)
    {
        FString Text;
        if (Equipment)
        {
            for (ELxEntryLogicType Type : { ELxEntryLogicType::Base, ELxEntryLogicType::Normal })
            {
                Text += Type == ELxEntryLogicType::Base ? TEXT("基础词条（静态）\n") : TEXT("\n普通词条\n");
                int32 NormalIndex = 0;
                const TArray<FLxEquipmentEntry> NormalEntries = Equipment->GetNormalEntries();
                for (const FLxItemEntryRuntimeInfo& Entry : Equipment->GetItemEntryRuntimeInfoList())
                {
                    if (Entry.EntryLogicType != Type || !Entry.EntryObject) continue;
                    // 打造页面与装备物品信息使用相同的强化显示倍率，原始生效比例仍独立展示。
                    Text += Entry.EntryObject->GetDisplayNameWithScale(Equipment->GetItemEntryEffectMultiplier()).ToString();
                    if (Type == ELxEntryLogicType::Normal && NormalEntries.IsValidIndex(NormalIndex))
                        Text += FString::Printf(TEXT("  [生效比例 %.0f%%]"), NormalEntries[NormalIndex++].Proportion * 100.f);
                    Text += TEXT("\n");
                }
            }
            // 普通文本控件去除富文本标记，保留本地化后的实际数值。
            int32 Begin = Text.Find(TEXT("<"));
            while (Begin != INDEX_NONE)
            {
                const int32 End = Text.Find(TEXT(">"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Begin);
                if (End == INDEX_NONE) break;
                Text.RemoveAt(Begin, End - Begin + 1);
                Begin = Text.Find(TEXT("<"));
            }
        }
        EntriesText->SetText(FText::FromString(Text));
    }
    UButton* Buttons[] = { EnhanceButton, AdjustButton, AddButton, RemoveButton };
    UTextBlock* Labels[] = { EnhanceQuote, AdjustQuote, AddQuote, RemoveQuote };
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FLxEquipmentCraftQuote Quote = Manufacturing ? Manufacturing->GetQuote(ELxEquipmentCraftOperation(Index)) : FLxEquipmentCraftQuote();
        if (Buttons[Index]) Buttons[Index]->SetIsEnabled(Quote.bAvailable);
        if (Labels[Index])
        {
            FString Text = FString::Printf(TEXT("金币费用  %d    |    成功率 %.2f%%"), Quote.GoldCost, Quote.SuccessChance * 100.f);
            if (!Quote.Reason.IsEmpty()) Text += TEXT("\n") + Quote.Reason.ToString();
            Labels[Index]->SetText(FText::FromString(Text));
        }
    }
    const bool bGemService = Manufacturing && Manufacturing->IsGemService();
    if (EnhanceButton) EnhanceButton->SetVisibility(bGemService ? ESlateVisibility::Hidden : ESlateVisibility::Visible);
    if (EnhanceQuote) EnhanceQuote->SetVisibility(bGemService ? ESlateVisibility::Hidden : ESlateVisibility::Visible);
    SetCraftButtonLabel(AdjustButton, bGemService ? NSLOCTEXT("GemSocket", "ChooseButton", "切换宝石") : NSLOCTEXT("GemSocket", "AdjustButton", "调整词条"));
    SetCraftButtonLabel(AddButton, bGemService ? NSLOCTEXT("GemSocket", "SocketButton", "镶嵌宝石") : NSLOCTEXT("GemSocket", "AddButton", "增加词条"));
    SetCraftButtonLabel(RemoveButton, bGemService ? NSLOCTEXT("GemSocket", "ExtractButton", "卸除宝石") : NSLOCTEXT("GemSocket", "RemoveButton", "移除词条"));
    if (bGemService)
    {
        if (CraftEntryHintText) CraftEntryHintText->SetText(FText::Format(NSLOCTEXT("GemSocket", "Current", "当前镶嵌：{0}"),
            ULxEquipment::GetSocketGemName(Equipment ? Equipment->GetSocketGem() : FGameplayTag())));
        if (AdjustButton) AdjustButton->SetIsEnabled(Equipment && !Manufacturing->IsRequestPending());
        if (AdjustQuote) AdjustQuote->SetText(ULxEquipment::GetSocketGemName(Manufacturing->GetSelectedGem()));
        const auto Install = Manufacturing->GetQuote(ELxEquipmentCraftOperation::SocketGem);
        const auto Remove = Manufacturing->GetQuote(ELxEquipmentCraftOperation::RemoveGem);
        if (AddButton) AddButton->SetIsEnabled(Install.bAvailable);
        if (RemoveButton) RemoveButton->SetIsEnabled(Remove.bAvailable);
        if (AddQuote) AddQuote->SetText(Install.bAvailable ? NSLOCTEXT("GemSocket", "UsesOne", "消耗 1 枚所选宝石") : Install.Reason);
        if (RemoveQuote) RemoveQuote->SetText(Remove.bAvailable ? NSLOCTEXT("GemSocket", "ReturnsOne", "退回镶嵌宝石") : Remove.Reason);
        if (GoldText) GoldText->SetText(NSLOCTEXT("GemSocket", "ServiceTitle", "珠宝工坊 · 宝石镶嵌"));
    }
    if (ClearButton) ClearButton->SetIsEnabled(Equipment && Manufacturing && !Manufacturing->IsRequestPending());
    OnCraftingDisplayUpdated();
}
