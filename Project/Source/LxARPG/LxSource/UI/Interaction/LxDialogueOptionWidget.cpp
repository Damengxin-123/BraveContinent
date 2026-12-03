#include "LxDialogueOptionWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "LxARPG/LxSource/UI/Option/LxOptionViewData.h"

void ULxDialogueOptionWidget::RefreshOptionPresentation()
{
	Super::RefreshOptionPresentation();
	const auto* Data = GetOptionData();
	if (DialogueOptionNumber)
	{
		if (!DefaultNumberColor.IsSet()) DefaultNumberColor = DialogueOptionNumber->GetColorAndOpacity();
		const ELxQuestHint Hint = Data ? Data->QuestHint : ELxQuestHint::None;
		if (Hint != ELxQuestHint::None)
		{
			DialogueOptionNumber->SetText(LxQuestHint::GetSymbol(Hint));
			DialogueOptionNumber->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(LxQuestHint::GetColor(Hint))));
		}
		else
		{
			DialogueOptionNumber->SetText(Data ? FText::AsNumber(Data->OptionIndex + 1) : FText::GetEmpty());
			DialogueOptionNumber->SetColorAndOpacity(DefaultNumberColor.GetValue());
		}
	}
	const bool HasIcon = OptionIconImage && OptionIconImage->GetBrush().GetResourceObject();
	if (DialogueDefaultIcon) DialogueDefaultIcon->SetVisibility(Data && !HasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}
