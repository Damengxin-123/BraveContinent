#include "LxItemTooltipWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/RichTextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "InputCoreTypes.h"

#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/UI/UICore/LxUITextData.h"
#include "LxARPG/LxSource/UI/UICore/LxTextUI.h"
#include "LxARPG/LxSource/UI/UICore/LxUITitleBarWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/UI/Manager/LxTooltipUIManager.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxItemShowInfoConfigFunctionLibrary.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxRarityInfoData.h"

bool ULxItemTooltipWidget::SetDisplayItemLogic(ULxItemBase* InItem)
{
	return SetDisplayItemLogicWithValue(InItem, 0, false);
}

bool ULxItemTooltipWidget::SetDisplayItemLogicWithValue(ULxItemBase* InItem, int32 InItemValue, bool bInShowItemValue)
{
	if (!InItem || !InItem->ItemIsValid())
	{
		return false;
	}

	const bool bChangedItem = m_pCurrentItem != InItem;
	m_pCurrentItem = InItem;

	OnItemBaseInformationUpdated(m_pCurrentItem->ItemInformation());
	const bool bShouldShowItemValue = bInShowItemValue
		&& m_pCurrentItem->ItemType() != ELxItemType::Buff
		&& m_pCurrentItem->ItemType() != ELxItemType::Skill;
	OnItemValueUpdated(InItemValue, bShouldShowItemValue);

	if (ULxEquipment* Equipment = Cast<ULxEquipment>(m_pCurrentItem))
	{
		OnEquipmentInformationUpdated(Equipment->EquipmentInformation());
	}

	TArray<ULxUITextData*> EntryUIDataList = BuildItemEntryUITextDataList();
	OnItemEntryDisplayUpdated(EntryUIDataList.Num() > 0, EntryUIDataList);

	FLxItemEntryDisplayDataByLogicType EntryUIDataByLogicType = BuildItemEntryUITextDataByLogicType();
	const bool bHasTypedEntry = EntryUIDataByLogicType.NormalEntryDataList.Num() > 0
		|| EntryUIDataByLogicType.BaseEntryDataList.Num() > 0
		|| EntryUIDataByLogicType.LockedEntryDataList.Num() > 0
		|| EntryUIDataByLogicType.SpecialEntryDataList.Num() > 0;
	OnItemEntryDisplayUpdatedByLogicType(
		bHasTypedEntry,
		EntryUIDataByLogicType.NormalEntryDataList,
		EntryUIDataByLogicType.BaseEntryDataList,
		EntryUIDataByLogicType.LockedEntryDataList,
		EntryUIDataByLogicType.SpecialEntryDataList);
	RefreshItemPresentation(bShouldShowItemValue);
	ApplyEntryPresentation(EntryUIDataByLogicType, bChangedItem);

	return true;
}

void ULxItemTooltipWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshTooltipTitleBar();
	RefreshScrollableContent(false);
}

void ULxItemTooltipWidget::SetTooltipPinned(bool bInPinned)
{
	const bool bChanged = bTooltipPinned != bInPinned;
	bTooltipPinned = bInPinned;
	RefreshTooltipTitleBar();
	if (bChanged) OnTooltipPinnedChanged(bTooltipPinned);
}

void ULxItemTooltipWidget::RefreshTooltipTitleBar()
{
	if (auto* Title = Cast<ULxUITitleBarWidget>(GetWidgetFromName(TEXT("物品窗口标题栏"))))
	{
		Title->SetTargetUIObject(this);
		Title->SetTitleCloseButtonVisible(bTooltipPinned);
		Title->SetTitleDragEnabled(bTooltipPinned);
	}
}

void ULxItemTooltipWidget::CloseUIDisplay()
{
	EndUIDrag();
	SetVisibility(ESlateVisibility::Collapsed);
	OnTooltipClosed.Broadcast(this);
	if (ULxUIManager* Manager = GetOwningUIManager()) Manager->RefreshCursorState();
}

FReply ULxItemTooltipWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bTooltipPinned && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (ULxUIManager* Manager = GetOwningUIManager())
		{
			if (ULxTooltipUIManager* Tooltips = Manager->GetTooltipUIManager()) Tooltips->ActivatePinnedTooltip(this);
		}
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

void ULxItemTooltipWidget::RefreshItemIconRarityStyle(ELxItemRarityType InRarity)
{
	FLxRarityInfo Rarity;
	const FLinearColor RarityColor = ULxItemShowInfoConfigFunctionLibrary::QueryItemRarityInfoByEnum(
		InRarity, RarityInfoTable, Rarity)
		? Rarity.RarityColor : FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("96918A")));
	// 保持项目稀有度色相，轻微柔化高饱和描边，底板使用独立的透明渐变层。
	const FLinearColor BorderColor = RarityColor.Desaturate(0.10f).CopyWithNewOpacity(1.0f);
	if (auto* Border = Cast<UBorder>(GetWidgetFromName(TEXT("图标边框"))))
	{
		FSlateBrush Brush = Border->Background;
		Brush.OutlineSettings.Color = FSlateColor(BorderColor);
		Brush.TintColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FAFBFD")));
		Border->SetBrush(Brush);
		Border->SetBrushColor(FLinearColor::White);
	}
	if (auto* Inner = Cast<UBorder>(GetWidgetFromName(TEXT("图标内框"))))
	{
		FSlateBrush Brush = Inner->Background;
		Brush.OutlineSettings.Color = FMath::Lerp(FLinearColor::White, BorderColor, 0.24f);
		Inner->SetBrush(Brush);
		Inner->SetBrushColor(FLinearColor::White);
	}
	if (auto* Gradient = Cast<UImage>(GetWidgetFromName(TEXT("图标渐变底色"))))
		Gradient->SetColorAndOpacity(BorderColor.CopyWithNewOpacity(0.55f));
}

void ULxItemTooltipWidget::RefreshItemPresentation(bool bShowItemValue)
{
	if (!m_pCurrentItem) return;
	const FLxItemInformationBase Information = m_pCurrentItem->ItemInformation();
	RefreshItemIconRarityStyle(Information.ItemRarity);
	const bool bEquipment = Information.ItemType == ELxItemType::Equipment;
	for (const TCHAR* Name : {TEXT("装备强度框"), TEXT("类型分隔符")})
	{
		if (UWidget* Widget = GetWidgetFromName(Name))
			Widget->SetVisibility(bEquipment ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (UWidget* Count = GetWidgetFromName(TEXT("数量")))
		Count->SetVisibility(bEquipment || Information.ItemType == ELxItemType::Skill || Information.ItemType == ELxItemType::Buff
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	FText Details = Information.ItemDisplayDescription;
	if (const auto* Equipment = Cast<ULxEquipment>(m_pCurrentItem); Equipment && Equipment->GetSocketGem().IsValid())
		Details = FText::Format(NSLOCTEXT("GemSocket", "Tooltip", "{0}\n镶嵌：{1}"), Details,
			ULxEquipment::GetSocketGemName(Equipment->GetSocketGem()));
	const bool bHasDescription = !Details.IsEmptyOrWhitespace();
	if (auto* Description = Cast<UTextBlock>(GetWidgetFromName(TEXT("详细信息"))))
		Description->SetText(Details);
	for (const TCHAR* Name : {TEXT("描述框"), TEXT("描述分隔尺寸")})
	{
		if (UWidget* Widget = GetWidgetFromName(Name))
			Widget->SetVisibility(bHasDescription ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (UWidget* Rule = GetWidgetFromName(TEXT("售价分隔尺寸")))
		Rule->SetVisibility(bShowItemValue ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	RefreshCraftingInformation();
}

void ULxItemTooltipWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	OnTooltipMouseEntered.Broadcast();
}

void ULxItemTooltipWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	OnTooltipMouseLeft.Broadcast();
}

void ULxItemTooltipWidget::RefreshEntryRows(const TCHAR* SectionName, const TCHAR* SourceListName,
	const TCHAR* DisplayBoxName, const TArray<ULxUITextData*>& Entries)
{
	UDynamicEntryBox* Display = Cast<UDynamicEntryBox>(GetWidgetFromName(FName(DisplayBoxName)));
	if (!Display) return;
	if (UWidget* Source = GetWidgetFromName(FName(SourceListName)))
		Source->SetVisibility(ESlateVisibility::Collapsed);
	if (UWidget* Section = GetWidgetFromName(FName(SectionName)))
		Section->SetVisibility(Entries.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	Display->Reset();
	for (ULxUITextData* ItemData : Entries)
	{
		if (ULxTextUI* Row = Display->CreateEntry<ULxTextUI>())
		{
			// 复用原富文本行的公开数据入口，保留词条颜色、图标和蓝图文本事件。
			Row->NativeOnListItemObjectSet(ItemData);
			if (Row->WidgetTree)
			{
				Row->WidgetTree->ForEachWidgetAndDescendants([](UWidget* Widget)
				{
					if (URichTextBlock* Text = Cast<URichTextBlock>(Widget))
					{
						Text->SetAutoWrapText(true);
						Text->SetWrapTextAt(296.0f);
						Text->SetMinDesiredWidth(0.0f);
					}
				});
			}
		}
	}
}

void ULxItemTooltipWidget::RefreshScrollableContent(bool bResetScrollPosition)
{
	ApplyEntryPresentation(BuildItemEntryUITextDataByLogicType(), bResetScrollPosition);
}

void ULxItemTooltipWidget::ApplyEntryPresentation(const FLxItemEntryDisplayDataByLogicType& Entries, bool bResetScrollPosition)
{
	TArray<ULxUITextData*> AdditionalEntries = Entries.NormalEntryDataList;
	AdditionalEntries.Append(Entries.LockedEntryDataList);
	RefreshEntryRows(TEXT("基础词条"), TEXT("基础词条显示"), TEXT("基础词条内容"), Entries.BaseEntryDataList);
	RefreshEntryRows(TEXT("普通扩展词条"), TEXT("普通扩展词条显示"), TEXT("普通词条内容"), AdditionalEntries);
	RefreshEntryRows(TEXT("特殊词条"), TEXT("特殊词条显示"), TEXT("特殊词条内容"), Entries.SpecialEntryDataList);
	if (UWidget* Rule = GetWidgetFromName(TEXT("词条分隔尺寸")))
	{
		const bool bShowRule = !Entries.BaseEntryDataList.IsEmpty()
			&& (!AdditionalEntries.IsEmpty() || !Entries.SpecialEntryDataList.IsEmpty());
		Rule->SetVisibility(bShowRule ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (UScrollBox* Scroll = Cast<UScrollBox>(GetWidgetFromName(TEXT("详情滚动框"))))
	{
		if (bResetScrollPosition) Scroll->ScrollToStart();
	}
	SetTooltipHeightLimit(CurrentTooltipHeightLimit);
}

void ULxItemTooltipWidget::SetTooltipHeightLimit(float InMaximumHeight)
{
	CurrentTooltipHeightLimit = FMath::Max(0.0f, InMaximumHeight);
	USizeBox* Viewport = Cast<USizeBox>(GetWidgetFromName(TEXT("滚动区域尺寸")));
	if (!Viewport) return;
	// 先测量固定头尾的真实高度，再将剩余空间留给同一个滚动区域。
	Viewport->SetMaxDesiredHeight(MaximumScrollableContentHeight);
	ForceLayoutPrepass();
	const float FixedHeight = FMath::Max(0.0f, static_cast<float>(GetDesiredSize().Y - Viewport->GetDesiredSize().Y));
	Viewport->SetMaxDesiredHeight(FMath::Clamp(CurrentTooltipHeightLimit - FixedHeight, 0.0f,
		FMath::Max(0.0f, MaximumScrollableContentHeight)));
	ForceLayoutPrepass();
}

void ULxItemTooltipWidget::RefreshCraftingInformation()
{
    const auto* Equipment = Cast<ULxEquipment>(m_pCurrentItem);
    if (!Equipment) return;
    FNumberFormattingOptions Formatting;
    Formatting.SetMinimumFractionalDigits(0).SetMaximumFractionalDigits(2);
    const FText Value = FText::Format(NSLOCTEXT("LxItemTooltip", "Enhancement", "强化度：{0}%"),
        FText::AsNumber(Equipment->GetEnhancement() * 100.f, &Formatting));
    UWidget* Strength = GetWidgetFromName(TEXT("强化强度"));
    if (auto* Text = Cast<UTextBlock>(Strength)) Text->SetText(Value);
    else if (auto* RichText = Cast<URichTextBlock>(Strength)) RichText->SetText(Value);
    if (UWidget* Potential = GetWidgetFromName(TEXT("锻造潜能"))) Potential->SetVisibility(ESlateVisibility::Collapsed);
}

void ULxItemTooltipWidget::SetTooltipScreenPosition(FVector2D InScreenPosition)
{
	SetPositionInViewport(InScreenPosition, false);
}

TArray<ULxUITextData*> ULxItemTooltipWidget::BuildItemEntryUITextDataList()
{
	TArray<ULxUITextData*> Result;
	if (!m_pCurrentItem || !m_pCurrentItem->ItemIsValid())
	{
		return Result;
	}

	// 装备强化只参与本次文本计算；其他物品的倍率为1，不改变后端词条对象。
	const float DisplayScale = m_pCurrentItem->GetItemEntryEffectMultiplier();
	bool bIsDarkColor = true;
	for (ULxEntryObjectBase* EntryObject : m_pCurrentItem->GetItemEntryList())
	{
		if (!EntryObject)
		{
			continue;
		}

		ULxUITextData* TextData = NewObject<ULxUITextData>(this);
		if (!TextData)
		{
			continue;
		}

		TextData->DisplayText = EntryObject->GetDisplayNameWithScale(DisplayScale);
		TextData->IsDarkColor = bIsDarkColor;
		Result.Add(TextData);
		bIsDarkColor = !bIsDarkColor;
	}

	return Result;
}

FLxItemEntryDisplayDataByLogicType ULxItemTooltipWidget::BuildItemEntryUITextDataByLogicType()
{
	FLxItemEntryDisplayDataByLogicType Result;
	if (!m_pCurrentItem || !m_pCurrentItem->ItemIsValid())
	{
		return Result;
	}

	// 分类词条沿用装备效果倍率；武器基础伤害直接取战斗使用的武器配置。
	const float DisplayScale = m_pCurrentItem->GetItemEntryEffectMultiplier();
	if (const auto* Equipment = Cast<ULxEquipment>(m_pCurrentItem);
		Equipment && Equipment->GetHandSlotTag() == LxTag_Item_Equipment_Weapon)
	{
		const ULxEquipmentVisualDefinition* Weapon = Equipment->EquipmentInformation().VisualDefinition.LoadSynchronous();
		// 只有物品数据行的旧武器也使用战斗组件的默认武器伤害。
		const float BaseDamage = (Weapon ? Weapon : GetDefault<ULxEquipmentVisualDefinition>())->Damage;
		ULxUITextData* Damage = NewObject<ULxUITextData>(this);
		Damage->DisplayText = FText::Format(NSLOCTEXT("LxItemTooltip", "WeaponDamage", "基础攻击伤害：{0}"),
			FText::AsNumber(BaseDamage));
		Damage->IsDarkColor = true;
		Result.BaseEntryDataList.Add(Damage);
	}
	bool bIsDarkColor = Result.BaseEntryDataList.IsEmpty();
	for (const FLxItemEntryRuntimeInfo& EntryRuntimeInfo : m_pCurrentItem->GetItemEntryRuntimeInfoList())
	{
		if (!EntryRuntimeInfo.EntryObject)
		{
			continue;
		}

		ULxUITextData* TextData = NewObject<ULxUITextData>(this);
		if (!TextData)
		{
			continue;
		}

		TextData->DisplayText = EntryRuntimeInfo.EntryObject->GetDisplayNameWithScale(DisplayScale);
		TextData->IsDarkColor = bIsDarkColor;

		switch (EntryRuntimeInfo.EntryLogicType)
		{
		case ELxEntryLogicType::Base:
			Result.BaseEntryDataList.Add(TextData);
			break;
		case ELxEntryLogicType::Locked:
			Result.LockedEntryDataList.Add(TextData);
			break;
		case ELxEntryLogicType::Special:
			Result.SpecialEntryDataList.Add(TextData);
			break;
		case ELxEntryLogicType::Normal:
		default:
			Result.NormalEntryDataList.Add(TextData);
			break;
		}

		bIsDarkColor = !bIsDarkColor;
	}

	return Result;
}
