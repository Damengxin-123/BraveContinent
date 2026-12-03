#include "LxAttributeRowWidget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void ULxAttributeRowWidget::SetAttributeData(const FLxAttributeUIRow& InData)
{
	Data = InData;
	AttributeTag = Data.AttributeTag;
	RefreshContent();
	OnAttributeDataUpdated(Data);
}

void ULxAttributeRowWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	RefreshContent();
}

void ULxAttributeRowWidget::RefreshContent()
{
	if (AttributeIcon) AttributeIcon->SetBrush(Data.Icon);
	if (AttributeNameText) AttributeNameText->SetText(Data.Name);
	if (AttributeValueText) AttributeValueText->SetText(Data.Value);
}
