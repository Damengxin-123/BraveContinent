#include "LxTradeItemWidget.h"

#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemUIData.h"

void ULxTradeItemWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	Super::NativeOnListItemObjectSet(ListItemObject);
	const auto* Data = Cast<ULxItemUIData>(ListItemObject);
	GoodsSlot = Data ? Data->m_pSlotData.Get() : nullptr;
	RefreshGoodsCard();
}

void ULxTradeItemWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshGoodsCard();
}

void ULxTradeItemWidget::RefreshGoodsCard()
{
	const bool Valid = GoodsSlot && GoodsSlot->IsValid();
	if (ItemSelectionBorder) ItemSelectionBorder->SetVisibility(IsListItemSelected() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (GoodsIcon) GoodsIcon->SetBrushFromTexture(Valid ? GetDisplayIcon() : nullptr);
	if (GoodsName) GoodsName->SetText(Valid ? GetItemDisplayName() : FText::GetEmpty());
	if (GoodsPrice)
	{
		GoodsPrice->SetText(FText::GetEmpty());
		GoodsPrice->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (GoodsCount)
	{
		const int32 Count = Valid ? static_cast<int32>(GoodsSlot->GetItem()->ItemCount()) : 0;
		GoodsCount->SetText(Count > 1 ? FText::AsNumber(Count) : FText::GetEmpty());
	}
}
