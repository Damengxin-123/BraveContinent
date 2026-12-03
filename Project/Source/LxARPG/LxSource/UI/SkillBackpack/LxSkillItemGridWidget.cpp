#include "LxSkillItemGridWidget.h"

#include "LxSkillBackpackWidget.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"

#include "Components/ListView.h"
#include "InputCoreTypes.h"

FReply ULxSkillItemGridWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!MouseEvent.IsControlDown() && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bRuneClickPending = true;
		if (auto* List = Cast<UListView>(GetOwningListView()))
			if (UObject* Item = GetListItem<UObject>()) List->SetSelectedItem(Item);
	}
	return Super::NativeOnMouseButtonDown(Geometry, MouseEvent);
}

FReply ULxSkillItemGridWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const bool bClicked = bRuneClickPending && !MouseEvent.IsControlDown();
		bRuneClickPending = false;
		if (const auto* Item = GetCurrentSkillItem(); bClicked && Item && Item->GetRuneSkillId().IsValid())
		{
			if (auto* List = GetOwningListView())
				if (auto* Backpack = List->GetTypedOuter<ULxSkillBackpackWidget>(); Backpack && Backpack->EditRuneSkill(Item->GetRuneSkillId()))
					return FReply::Handled();
		}
	}
	return Super::NativeOnMouseButtonUp(Geometry, MouseEvent);
}

void ULxSkillItemGridWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation)
{
	bRuneClickPending = false;
	Super::NativeOnDragDetected(Geometry, MouseEvent, OutOperation);
}
