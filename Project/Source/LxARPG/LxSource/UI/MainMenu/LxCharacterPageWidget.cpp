#include "LxCharacterPageWidget.h"

void ULxCharacterPageWidget::SetPageState(int32 InCharacterIndex, bool bInSelected)
{
	CharacterIndex = InCharacterIndex;
	bSelected = bInSelected && CharacterIndex >= 0;
	ReceivePageStateChanged(CharacterIndex, bSelected);
}

ESlateVisibility ULxCharacterPageWidget::GetSelectedFillVisibility() const
{
	return bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
}
