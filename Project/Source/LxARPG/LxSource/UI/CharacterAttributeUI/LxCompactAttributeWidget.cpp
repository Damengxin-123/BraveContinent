#include "LxCompactAttributeWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

namespace
{
	/** 七类详情的蓝图命名及遍历顺序，与属性分类数据一致。 */
	const TCHAR* const Categories[] = {TEXT("资源"), TEXT("战斗"), TEXT("判定"), TEXT("掉落"), TEXT("行动"), TEXT("元素"), TEXT("信仰")};

	/** 根据面板所用的分类名取得项目已有的属性标签。 */
	FGameplayTag CategoryTag(const TCHAR* Category)
	{
		return FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("属性.")) + Category)), false);
	}
}

void ULxCompactAttributeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!SelectedCategory.IsValid()) SelectedCategory = CategoryTag(TEXT("战斗"));
	const auto Bind = [this](const FName Name, void (ThisClass::*Callback)(), const FName FunctionName)
	{
		if (UButton* Button = Cast<UButton>(GetWidgetFromName(Name)))
		{
			Button->OnClicked.__Internal_AddUniqueDynamic(this, Callback, FunctionName);
		}
	};
	Bind(TEXT("资源"), &ThisClass::SelectResources, TEXT("SelectResources"));
	Bind(TEXT("战斗"), &ThisClass::SelectCombat, TEXT("SelectCombat"));
	Bind(TEXT("判定"), &ThisClass::SelectChecks, TEXT("SelectChecks"));
	Bind(TEXT("掉落"), &ThisClass::SelectLoot, TEXT("SelectLoot"));
	Bind(TEXT("行动"), &ThisClass::SelectMovement, TEXT("SelectMovement"));
	Bind(TEXT("元素"), &ThisClass::SelectElements, TEXT("SelectElements"));
	Bind(TEXT("信仰"), &ThisClass::SelectFaith, TEXT("SelectFaith"));
	Bind(TEXT("关闭"), &ThisClass::ClosePanel, TEXT("ClosePanel"));
	RefreshCategory();
}

void ULxCompactAttributeWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (UTextBlock* Nickname = Cast<UTextBlock>(GetWidgetFromName(TEXT("角色昵称"))))
	{
		const ALxBaseCharacter* Character = CharacterTransaction
			? Cast<ALxBaseCharacter>(CharacterTransaction->GetOwner()) : nullptr;
		const FText Name = Character ? Character->GetCharacterNamingText() : FText::GetEmpty();
		Nickname->SetText(Name.IsEmpty() ? NSLOCTEXT("LxAttributeUI", "UnnamedAdventurer", "冒险者") : Name);
	}
	RefreshCategory();
}

void ULxCompactAttributeWidget::SelectCategory(FGameplayTag Category)
{
	for (const TCHAR* Name : Categories)
	{
		if (Category.IsValid() && Category == CategoryTag(Name))
		{
			SelectedCategory = Category;
			RefreshCategory();
			if (UScrollBox* Details = Cast<UScrollBox>(GetWidgetFromName(TEXT("属性详情滚动")))) Details->ScrollToStart();
			return;
		}
	}
}

void ULxCompactAttributeWidget::RefreshCategory()
{
	const FLinearColor SelectedColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FFE5A3")));
	const FLinearColor DefaultColor = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("F9F5E8")));
	for (const TCHAR* Name : Categories)
	{
		const bool bSelected = SelectedCategory == CategoryTag(Name);
		if (UWidget* Section = GetWidgetFromName(FName(*(FString(Name) + TEXT("属性分组")))))
			Section->SetVisibility(bSelected ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		if (UButton* Button = Cast<UButton>(GetWidgetFromName(FName(Name))))
		{
			FButtonStyle Style = Button->GetStyle();
			Style.Normal.TintColor = bSelected ? SelectedColor : DefaultColor;
			Button->SetStyle(Style);
		}
	}
}

void ULxCompactAttributeWidget::SelectResources() { SelectCategory(CategoryTag(TEXT("资源"))); }
void ULxCompactAttributeWidget::SelectCombat() { SelectCategory(CategoryTag(TEXT("战斗"))); }
void ULxCompactAttributeWidget::SelectChecks() { SelectCategory(CategoryTag(TEXT("判定"))); }
void ULxCompactAttributeWidget::SelectLoot() { SelectCategory(CategoryTag(TEXT("掉落"))); }
void ULxCompactAttributeWidget::SelectMovement() { SelectCategory(CategoryTag(TEXT("行动"))); }
void ULxCompactAttributeWidget::SelectElements() { SelectCategory(CategoryTag(TEXT("元素"))); }
void ULxCompactAttributeWidget::SelectFaith() { SelectCategory(CategoryTag(TEXT("信仰"))); }
void ULxCompactAttributeWidget::ClosePanel() { CloseUIDisplay(); }
