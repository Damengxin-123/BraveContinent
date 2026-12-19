#include "LxCompactBackpackWidget.h"

#include "Components/Button.h"
#include "Components/TileView.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"

void ULxCompactBackpackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (AllItemsButton) AllItemsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectAllItems);
	if (ConsumablesButton) ConsumablesButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectConsumables);
	if (MaterialsButton) MaterialsButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SelectMaterials);
	RefreshCategoryButtons();
}

void ULxCompactBackpackWidget::PresentBackpackItems(const TArray<UObject*>& Items)
{
	Super::PresentBackpackItems(Items);
	if (ItemTiles) ItemTiles->SetListItems(Items);
	RefreshCategoryButtons();
}

void ULxCompactBackpackWidget::PresentEquipmentSlots(const TArray<UObject*>& Slots)
{
	const FGameplayTag ExpansionTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.背包扩展"));
	const TPair<FName, FGameplayTag> EquipmentTiles[] = {
		{TEXT("主手"), LxTag_Item_Equipment_Weapon}, {TEXT("副手"), LxTag_Item_Equipment_Deputy},
		{TEXT("头盔"), LxTag_Item_Equipment_Helmet}, {TEXT("上衣"), LxTag_Item_Equipment_Armor},
		{TEXT("护腿"), LxTag_Item_Equipment_Leggings}, {TEXT("手套"), LxTag_Item_Equipment_Glove},
		{TEXT("腰带"), LxTag_Item_Equipment_Belt}, {TEXT("鞋子"), LxTag_Item_Equipment_Boots},
		{TEXT("首饰一"), LxTag_Item_Equipment_Jewelry}, {TEXT("首饰二"), LxTag_Item_Equipment_Jewelry},
		{TEXT("扩容一"), ExpansionTag}, {TEXT("扩容二"), ExpansionTag}
	};
	for (const auto& Tile : EquipmentTiles)
	{
		if (auto* Grid = Cast<ULxItemGridWidget>(GetWidgetFromName(Tile.Key)))
		{
			if (!BindEquipmentSlotToItemGrid(Grid, Tile.Value))
			{
				Grid->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
	}
	Super::PresentEquipmentSlots(Slots);
}

void ULxCompactBackpackWidget::SelectAllItems()
{
	SwitchItemType(ELxItemType::None);
}

void ULxCompactBackpackWidget::SelectConsumables()
{
	SwitchItemType(ELxItemType::Consumable);
}

void ULxCompactBackpackWidget::SelectMaterials()
{
	SwitchItemType(ELxItemType::Material);
}

void ULxCompactBackpackWidget::RefreshCategoryButtons()
{
	const TPair<UButton*, ELxItemType> Tabs[] = {
		{AllItemsButton, ELxItemType::None},
		{ConsumablesButton, ELxItemType::Consumable}, {MaterialsButton, ELxItemType::Material}
	};
	const FLinearColor SelectedColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FFE5A3")));
	const FLinearColor DefaultColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("F9F5E8")));
	for (const auto& Tab : Tabs)
	{
		if (UButton* Button = Tab.Key)
		{
			FButtonStyle Style = Button->GetStyle();
			Style.Normal.TintColor = CurrentItemType == Tab.Value ? SelectedColor : DefaultColor;
			Button->SetStyle(Style);
		}
	}
}
