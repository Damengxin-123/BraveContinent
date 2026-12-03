#include "LxRichTextWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/RichTextBlock.h"
#include "Components/RichTextBlockDecorator.h"
#include "Engine/DataTable.h"
#include "LxRichTextImageDecorator.h"
#include "LxRichTextUnderlineDecorator.h"

void ULxRichTextWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (RichTextContent == nullptr && WidgetTree != nullptr)
	{
		if (URichTextBlock* RootRichTextBlock = Cast<URichTextBlock>(WidgetTree->RootWidget))
		{
			RichTextContent = RootRichTextBlock;
		}
		else
		{
			RichTextContent = WidgetTree->ConstructWidget<URichTextBlock>(URichTextBlock::StaticClass(), TEXT("RichTextContent"));
			WidgetTree->RootWidget = RichTextContent;
		}
	}

	ApplyRichTextSettings();
}

void ULxRichTextWidget::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	ApplyRichTextSettings();
}

void ULxRichTextWidget::SetRichText(const FText& InText)
{
	Text = InText;
	if (RichTextContent)
	{
		RichTextContent->SetText(Text);
		RichTextContent->RefreshTextLayout();
	}
}

void ULxRichTextWidget::RefreshRichText()
{
	ApplyRichTextSettings();
}

void ULxRichTextWidget::ApplyRichTextSettings()
{
	if (RichTextContent == nullptr)
	{
		return;
	}

	TArray<TSubclassOf<URichTextBlockDecorator>> DecoratorClasses;
	DecoratorClasses.AddUnique(ULxRichTextUnderlineDecorator::StaticClass());
	DecoratorClasses.AddUnique(ULxRichTextImageDecorator::StaticClass());

	for (const TSubclassOf<URichTextBlockDecorator>& DecoratorClass : ExtraDecoratorClasses)
	{
		if (*DecoratorClass != nullptr)
		{
			DecoratorClasses.AddUnique(DecoratorClass);
		}
	}

	RichTextContent->SetDecorators(DecoratorClasses);
	RichTextContent->SetTextStyleSet(TextStyleSet);
	RichTextContent->SetMinDesiredWidth(MinDesiredWidth);
	RichTextContent->SetAutoWrapText(bAutoWrapText);

	if (bOverrideDefaultTextStyle)
	{
		RichTextContent->SetDefaultTextStyle(DefaultTextStyleOverride);
	}
	else
	{
		RichTextContent->ClearAllDefaultStyleOverrides();
		const FRichTextStyleRow* DefaultRow = TextStyleSet && TextStyleSet->GetRowStruct()
			&& TextStyleSet->GetRowStruct()->IsChildOf(FRichTextStyleRow::StaticStruct())
			? TextStyleSet->FindRow<FRichTextStyleRow>(FName(TEXT("Default")), TEXT("富文本默认字体检查"), false) : nullptr;
		// 动态创建的原生文本块可能没有样式表默认行；只补充资产中已配置的字体，不加载硬编码路径。
		// 从当前默认样式复制字号、描边等数值，SetDefaultFont 不改变正文颜色及其余交互配置。
		if ((!DefaultRow || !DefaultRow->TextStyle.Font.HasValidFont()) && DefaultTextStyleOverride.Font.FontObject)
		{
			FSlateFontInfo Font = RichTextContent->GetCurrentDefaultTextStyle().Font;
			Font.FontObject = DefaultTextStyleOverride.Font.FontObject;
			Font.CompositeFont = DefaultTextStyleOverride.Font.CompositeFont;
			Font.TypefaceFontName = DefaultTextStyleOverride.Font.TypefaceFontName;
			RichTextContent->SetDefaultFont(Font);
		}
	}

	if (ULxRichTextUnderlineDecorator* UnderlineDecorator = Cast<ULxRichTextUnderlineDecorator>(RichTextContent->GetDecoratorByClass(ULxRichTextUnderlineDecorator::StaticClass())))
	{
		UnderlineDecorator->UnderlineThickness = UnderlineThickness;
		UnderlineDecorator->UnderlinePadding = UnderlinePadding;
	}

	if (ULxRichTextImageDecorator* ImageDecorator = Cast<ULxRichTextImageDecorator>(RichTextContent->GetDecoratorByClass(ULxRichTextImageDecorator::StaticClass())))
	{
		ImageDecorator->ImageStyleList = InlineImageStyleList;
	}

	RichTextContent->SetText(Text);
	RichTextContent->RefreshTextLayout();
}
