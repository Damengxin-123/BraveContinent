#include "LxProfessionEffectLineWidget.h"

#include "Components/TextBlock.h"
#include "Components/Image.h"

namespace LxProfessionEffectLine
{
	/** 只移除职业词条中的富文本标签，保留比较符号、换行和已经转义的可读字符。 */
	FText MakeReadableText(const FText& InText)
	{
		const FString Source = InText.ToString();
		FString Result;
		Result.Reserve(Source.Len());
		for (int32 Index = 0; Index < Source.Len(); ++Index)
		{
			if (Source[Index] == TEXT('<'))
			{
				int32 EndIndex = Index + 1;
				while (EndIndex < Source.Len() && Source[EndIndex] != TEXT('>')) ++EndIndex;
				if (EndIndex < Source.Len())
				{
					const FString Tag = Source.Mid(Index + 1, EndIndex - Index - 1);
					if (!Tag.IsEmpty() && (Tag[0] == TEXT('/') || Tag[0] == TEXT('_') || FChar::IsAlpha(Tag[0])))
					{
						Index = EndIndex;
						continue;
					}
				}
			}
			Result.AppendChar(Source[Index]);
		}
		Result.ReplaceInline(TEXT("&lt;"), TEXT("<"));
		Result.ReplaceInline(TEXT("&gt;"), TEXT(">"));
		Result.ReplaceInline(TEXT("&quot;"), TEXT("\""));
		Result.ReplaceInline(TEXT("&apos;"), TEXT("'"));
		Result.ReplaceInline(TEXT("&amp;"), TEXT("&"));
		return FText::FromString(Result.TrimStartAndEnd());
	}
}

void ULxProfessionEffectLineWidget::SetEffectText(const FText& InEffectText)
{
	EffectText = LxProfessionEffectLine::MakeReadableText(InEffectText);
	RefreshEffectPresentation();
	OnEffectTextUpdated(EffectText);
}

void ULxProfessionEffectLineWidget::SetEffectIcon(const FSlateBrush& InEffectIcon)
{
	EffectIcon = InEffectIcon;
	RefreshEffectPresentation();
}

void ULxProfessionEffectLineWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshEffectPresentation();
}

void ULxProfessionEffectLineWidget::RefreshEffectPresentation()
{
	if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("加成词条文字"))))
	{
		Text->SetText(EffectText);
		Text->SetAutoWrapText(true);
	}
	const bool bHasIcon = EffectIcon.GetResourceObject() != nullptr && EffectIcon.DrawAs != ESlateBrushDrawType::NoDrawType;
	if (auto* Icon = Cast<UImage>(GetWidgetFromName(TEXT("加成词条图标"))))
	{
		// 直接设置完整画刷，不能通过只设置纹理的接口丢失图集区域。
		Icon->SetBrush(EffectIcon);
		Icon->SetVisibility(bHasIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (auto* Marker = Cast<UTextBlock>(GetWidgetFromName(TEXT("词条标记"))))
		Marker->SetVisibility(bHasIcon ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}
