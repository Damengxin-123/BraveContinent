#include "LxItemCraftingWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxItemTransferInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/UI/ItemGrid/LxItemGridWidget.h"

#define LOCTEXT_NAMESPACE "LxItemCrafting"

namespace
{
	/** 浅色行上标出数量不足。 */
	const FSlateColor CraftShortageColor(FLinearColor(0.418f, 0.034f, 0.023f));

	/** 只接受正整数，避免截断小数、负数或溢出的粘贴内容。 */
	int32 ParseCraftQuantity(const FString& Input)
	{
		if (Input.Len() > 10) return 0;
		int64 Value = 0;
		for (const TCHAR Digit : Input)
		{
			if (Digit < TEXT('0') || Digit > TEXT('9')) return 0;
			Value = Value * 10 + Digit - TEXT('0');
		}
		return Value > MAX_int32 ? 0 : static_cast<int32>(Value);
	}

	/** 仅移除多余行，刷新时保留现有格子。 */
	void TrimCraftRows(UScrollBox* List, int32 Count)
	{
		while (List->GetChildrenCount() > Count) List->RemoveChildAt(List->GetChildrenCount() - 1);
	}
}

void ULxItemCraftingRowWidget::SetItem(FGameplayTag ItemID, ULxItemCraftingWidget* Window,
	ULxItemTransferInteractionComponent* Recipe)
{
	if (!OwnerWindow.IsValid())
	{
		CountColor = CountText->GetColorAndOpacity();
		SelectButton->OnClicked.AddUniqueDynamic(this, &ULxItemCraftingRowWidget::HandleSelect);
		Grid->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	OwnerWindow = Window;
	RowRecipe = Recipe;
	SetVisibility(Recipe ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
	if (DisplayedItem != ItemID)
	{
		DisplayedItem = ItemID;
		Grid->SetStaticItemPreview(ItemID, 1, false);
		const FText Name = Grid->GetItemDisplayName();
		NameText->SetText(Name.IsEmpty() ? LOCTEXT("Unknown", "未知物品") : Name);
	}
}

void ULxItemCraftingRowWidget::UpdateCount(const FText& Count, bool bShortage, bool bSelected)
{
	CountText->SetText(Count);
	CountText->SetColorAndOpacity(bShortage ? CraftShortageColor : CountColor);
	SelectedMarker->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

FText ULxItemCraftingRowWidget::GetItemName() const
{
	return NameText->GetText();
}

void ULxItemCraftingRowWidget::HandleSelect()
{
	if (OwnerWindow.IsValid() && RowRecipe.IsValid()) OwnerWindow->SelectRecipe(RowRecipe.Get());
}

void ULxItemCraftingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (GoldText) GoldColor = GoldText->GetColorAndOpacity();
	if (QuantityInput) QuantityInput->OnTextChanged.AddUniqueDynamic(this, &ULxItemCraftingWidget::HandleQuantityChanged);
	if (CraftButton) CraftButton->OnClicked.AddUniqueDynamic(this, &ULxItemCraftingWidget::CraftSelectedRecipe);
}

void ULxItemCraftingWidget::NativeDestruct()
{
	SetCraftingPlayer(nullptr);
	Super::NativeDestruct();
}

void ULxItemCraftingWidget::SetCraftingPlayer(ULxPlayerInteractionModule* Player)
{
	if (CraftingPlayer.IsValid()) CraftingPlayer->OnCurrentInteractionOptionsUpdated.RemoveAll(this);
	if (Inventory.IsValid()) Inventory->OnBackpackItemChanged.RemoveAll(this);
	if (Controller.IsValid()) Controller->OnRecipeCraftCompleted.RemoveAll(this);
	CraftingPlayer = Player;
	const ALxPlayerCharacter* Character = Player ? Player->GetPlayerCharacter() : nullptr;
	Inventory = Character ? Character->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	Controller = Player ? Cast<ALxPlayerController>(GetOwningPlayer()) : nullptr;
	if (Player) Player->OnCurrentInteractionOptionsUpdated.AddUObject(this, &ULxItemCraftingWidget::HandleOptionsChanged);
	if (Inventory.IsValid()) Inventory->OnBackpackItemChanged.AddUObject(this, &ULxItemCraftingWidget::HandleBackpackChanged);
	if (Controller.IsValid()) Controller->OnRecipeCraftCompleted.AddUObject(this, &ULxItemCraftingWidget::HandleCompleted);
	Recipes.Reset();
	SelectedRecipe = nullptr;
	Feedback = FText::GetEmpty();
	if (Player) RefreshCrafting();
}

ULxItemCraftingRowWidget* ULxItemCraftingWidget::GetRow(UScrollBox* List, int32 Index)
{
	if (Index < List->GetChildrenCount()) return Cast<ULxItemCraftingRowWidget>(List->GetChildAt(Index));
	auto* Row = CreateWidget<ULxItemCraftingRowWidget>(this, RowClass);
	if (Row) List->AddChild(Row);
	return Row;
}

void ULxItemCraftingWidget::RefreshCrafting()
{
	RequestUIRefresh();
}

void ULxItemCraftingWidget::SelectRecipe(ULxItemTransferInteractionComponent* Recipe)
{
	if (!IsValid(Recipe) || !Recipes.Contains(Recipe) || Recipe == SelectedRecipe) return;
	SelectedRecipe = Recipe;
	MaterialList->ScrollToStart();
	SetCraftQuantity(1);
}

void ULxItemCraftingWidget::SetCraftQuantity(int32 Quantity)
{
	CraftQuantity = FMath::Max(Quantity, 0);
	if (QuantityInput) QuantityInput->SetText(FText::AsNumber(CraftQuantity, &FNumberFormattingOptions::DefaultNoGrouping()));
	Feedback = FText::GetEmpty();
	RefreshQuote();
}

void ULxItemCraftingWidget::HandleQuantityChanged(const FText& Text)
{
	const int32 Value = ParseCraftQuantity(Text.ToString());
	if (Value == CraftQuantity) return;
	CraftQuantity = Value;
	Feedback = FText::GetEmpty();
	RefreshQuote();
}

void ULxItemCraftingWidget::RefreshQuote()
{
	if (!CraftingPlayer.IsValid()) return;
	FText Product;
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		auto* Row = CastChecked<ULxItemCraftingRowWidget>(RecipeList->GetChildAt(Index));
		const bool bSelected = Recipes[Index] == SelectedRecipe;
		Row->UpdateCount(FText::Format(LOCTEXT("Yield", "×{0}"),
			FText::AsNumber(Recipes[Index]->GetRecipeReward().ItemCount)), false, bSelected);
		if (bSelected) Product = Row->GetItemName();
	}

	// 合并背包中的多堆同类材料，金币单独显示在操作区。
	TMap<FGameplayTag, int64> Owned;
	TArray<ULxItemSlotData*> Slots;
	if (Inventory.IsValid()) Inventory->GetAllBackpackItems(Slots);
	for (ULxItemSlotData* ItemSlot : Slots)
		if (ItemSlot && ItemSlot->IsValid()) Owned.FindOrAdd(ItemSlot->GetItem()->ItemIDTag()) += ItemSlot->GetItem()->ItemCount();

	TArray<FLxItemQuote> Costs;
	FLxItemQuote Reward;
	const auto* Crafter = CraftingPlayer.IsValid() ? CraftingPlayer->GetPlayerCharacter() : nullptr;
	const bool bValid = IsValid(SelectedRecipe) && SelectedRecipe->GetRecipeTotals(CraftQuantity, Costs, Reward, Crafter);
	// 输入暂时为空或超出上限时保留材料名和持有量，不显示上一份报价。
	if (SelectedRecipe && !bValid) SelectedRecipe->GetRecipeTotals(1, Costs, Reward, Crafter);
	const FText Missing = LOCTEXT("MissingCount", "—");
	int32 Gold = 0;
	int32 MaterialCount = 0;
	for (const FLxItemQuote& Cost : Costs)
	{
		if (Cost.ItemIDTag == LxTag_Item_Material_Currency_Gold)
		{
			Gold = Cost.ItemCount;
			continue;
		}
		if (auto* Row = GetRow(MaterialList, MaterialCount++))
		{
			const int64 Have = Owned.FindRef(Cost.ItemIDTag);
			Row->SetItem(Cost.ItemIDTag, this, nullptr);
			Row->UpdateCount(FText::Format(LOCTEXT("Cost", "{0} / {1}"),
				bValid ? FText::AsNumber(Cost.ItemCount) : Missing, FText::AsNumber(Have)), bValid && Have < Cost.ItemCount, false);
		}
	}
	TrimCraftRows(MaterialList, MaterialCount);
	ProductText->SetText(bValid ? FText::Format(LOCTEXT("Product", "{0} ×{1}"), Product, FText::AsNumber(Reward.ItemCount)) : Product);
	const int64 Balance = Owned.FindRef(LxTag_Item_Material_Currency_Gold);
	GoldText->SetText(FText::Format(LOCTEXT("Gold", "所需金币  {0}    持有  {1}"),
		bValid ? FText::AsNumber(Gold) : Missing, FText::AsNumber(Balance)));
	FText Reputation;
	bool bEnoughReputation = true;
	if (SelectedRecipe && SelectedRecipe->GetReputationQuote(Crafter, CraftQuantity, Reputation, bEnoughReputation))
		GoldText->SetText(Reputation);
	GoldText->SetColorAndOpacity(bValid && (Balance < Gold || !bEnoughReputation) ? CraftShortageColor : GoldColor);

	FText Reason;
	bool bReady = false;
	const bool bPending = Controller.IsValid() && Controller->IsRecipeCraftPending();
	if (!SelectedRecipe) Reason = LOCTEXT("Empty", "当前没有可制作的物品");
	else if (bPending) Reason = LOCTEXT("Pending", "正在制作…");
	else if (!CraftQuantity) Reason = LOCTEXT("EnterCount", "制作数量请输入正整数");
	else if (!bValid) Reason = LOCTEXT("InvalidCount", "制作数量过大或配方无效");
	else if (!Inventory.IsValid() || !Controller.IsValid()) Reason = LOCTEXT("NoPlayer", "角色数据暂不可用");
	else bReady = SelectedRecipe->CanCraft(CraftingPlayer.Get(), CraftQuantity, Reason);
	CraftButton->SetIsEnabled(bReady);
	CraftButton->SetToolTipText(Reason);
	QuantityInput->SetIsEnabled(SelectedRecipe && !bPending);
	StatusText->SetText(bPending || !bValid || Feedback.IsEmpty() ? Reason : Feedback);
	OnCraftingUpdated(bReady);
}

void ULxItemCraftingWidget::CraftSelectedRecipe()
{
	// 蓝图直接设置输入框文本时可能没有变化通知，先同步报价，避免按旧数量扣费。
	if (QuantityInput && ParseCraftQuantity(QuantityInput->GetText().ToString()) != CraftQuantity)
	{
		HandleQuantityChanged(QuantityInput->GetText());
		return;
	}
	if (!IsValid(SelectedRecipe) || !CraftingPlayer.IsValid() || !CraftButton || !CraftButton->GetIsEnabled()) return;
	Feedback = FText::GetEmpty();
	SelectedRecipe->RequestRecipeCraft(CraftingPlayer.Get(), CraftQuantity);
	// 单机可能同步返回，异步请求则立即禁用按钮。
	if (Controller.IsValid() && Controller->IsRecipeCraftPending()) RefreshQuote();
}

void ULxItemCraftingWidget::HandleBackpackChanged(const TArray<ULxItemSlotData*>& Slots)
{
	RefreshCrafting();
}

void ULxItemCraftingWidget::HandleOptionsChanged(const TArray<FLxInteractionOption>& Options)
{
	RefreshCrafting();
}

void ULxItemCraftingWidget::HandleCompleted(ULxItemTransferInteractionComponent* Recipe, bool bSuccess, const FText& Message)
{
	if (Recipe && Recipe == SelectedRecipe)
	{
		Feedback = Message;
		CompletionSuccess = bSuccess;
	}
	RefreshCrafting();
}

#undef LOCTEXT_NAMESPACE

void ULxItemCraftingWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (CompletionSuccess.IsSet())
	{
		const bool bSuccess = CompletionSuccess.GetValue();
		CompletionSuccess.Reset();
		OnCraftingCompleted(bSuccess, Feedback);
	}
	if (!CraftingPlayer.IsValid() || !RowClass || !RecipeList) return;
	Recipes.Reset();
	for (ULxItemTransferInteractionComponent* Recipe : CraftingPlayer->GetCraftingRecipes())
	{
		if (!IsValid(Recipe)) continue;
		if (auto* Row = GetRow(RecipeList, Recipes.Num()))
		{
			Recipes.Add(Recipe);
			Row->SetItem(Recipe->GetRecipeReward().ItemIDTag, this, Recipe);
		}
	}
	TrimCraftRows(RecipeList, Recipes.Num());
	if (!Recipes.Contains(SelectedRecipe))
	{
		SelectedRecipe = nullptr;
		if (!Recipes.IsEmpty())
		{
			RecipeList->ScrollToStart();
			SelectRecipe(Recipes[0]);
			return;
		}
	}
	RefreshQuote();
}
