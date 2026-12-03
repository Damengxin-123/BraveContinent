#include "LxAttributeValueTool.h"

#include "LxARPG/LxSource/Model/Style/RichText/LxRichTextStyleTypes.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

namespace
{
	/** 将数值四舍五入为本地化整数文本。 */
	FText BuildIntegerText(const float InValue)
	{
		return FText::AsNumber(FMath::RoundToInt(InValue));
	}

	/** 将0到1比例转换为百分比文本。 */
	FText BuildPercentText(const float InValue)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 0;
		Options.MaximumFractionalDigits = 2;
		return FText::Format(FText::FromString(TEXT("{0}%")), FText::AsNumber(InValue * 100.f, &Options));
	}

	/** 按标量属性自身规则构建数值文本。 */
	FText BuildScalarText(const FLxScalarAttributeData& InAttributeData)
	{
		switch (InAttributeData.ScalarRule.DisplayFormat)
		{
		case ELxScalarAttributeDisplayFormat::Percentage:
			return BuildPercentText(InAttributeData.Value);
		case ELxScalarAttributeDisplayFormat::Decimal:
		{
			FNumberFormattingOptions Options;
			Options.MinimumFractionalDigits = 0;
			Options.MaximumFractionalDigits = 2;
			return FText::AsNumber(InAttributeData.Value, &Options);
		}
		case ELxScalarAttributeDisplayFormat::Integer:
		default:
			return BuildIntegerText(InAttributeData.Value);
		}
	}

	/** 使用属性名称模板和样式生成完整显示文本。 */
	FText BuildStyledDisplayText(const FLxAttributeShowInfo& InShowInfo, const FText& InValueText)
	{
		const FText FormattedText = FText::Format(InShowInfo.AttributeName, InValueText);
		if (!InShowInfo.AttributeNameStyleIDTag.IsValid())
		{
			return FormattedText;
		}

		FLxRichStyledText StyledText;
		StyledText.TextStyleIDTag = InShowInfo.AttributeNameStyleIDTag;
		StyledText.Text = FormattedText;
		return StyledText.GetStyledText();
	}

	/** 使用公共属性信息创建显示数据。 */
	FLxAttributeDisplayData MakeDisplayData(const FLxCharacterAttributeCommonData& InAttributeData, const FText& InValueText)
	{
		FLxAttributeDisplayData Result;
		Result.AttributeIDTag = InAttributeData.AttributeIDTag;
		Result.BusinessCategory = InAttributeData.BusinessCategory;
		Result.ShowInfo = InAttributeData.ShowInfo;
		Result.ValueText = InValueText;
		Result.DisplayText = BuildStyledDisplayText(InAttributeData.ShowInfo, InValueText);
		return Result;
	}

	/** 从资源本身派生速率显示行，避免恢复属性和输出属性各自保存第二份运行时数值。 */
	void AppendResourceRateDisplayData(const FLxResourceAttributeData& InResource,
		const bool bOutputRate, TArray<FLxAttributeDisplayData>& OutDisplayDataList)
	{
		if (!InResource.AttributeIDTag.IsValid()) return;
		const FString ResourceID = InResource.AttributeIDTag.ToString();
		const FString DisplayTagName = ResourceID + (bOutputRate ? TEXT(".每秒输出") : TEXT(".每秒恢复"));
		const FGameplayTag DisplayTag = FGameplayTag::RequestGameplayTag(FName(*DisplayTagName), false);
		if (!DisplayTag.IsValid()) return;

		int32 LastSeparator = INDEX_NONE;
		ResourceID.FindLastChar(TEXT('.'), LastSeparator);
		const FString ResourceName = ResourceID.Mid(LastSeparator + 1);
		FLxScalarAttributeData RateAttribute;
		RateAttribute.AttributeIDTag = DisplayTag;
		RateAttribute.BusinessCategory = InResource.BusinessCategory;
		RateAttribute.ValueType = ELxCharacterAttributeValueType::Scalar;
		RateAttribute.Value = bOutputRate ? InResource.OutputPerSecond : InResource.RecoveryPerSecond;
		RateAttribute.ShowInfo = InResource.ShowInfo;
		// 派生速率优先使用自身配置；没有纹理时保留前面复制的资源图标参数。
		const FLxAttributeIconConfig& RateIconConfig = bOutputRate ? InResource.OutputIconConfig : InResource.RecoveryIconConfig;
		if (RateIconConfig.Texture) RateAttribute.ShowInfo.IconConfig = RateIconConfig;
		RateAttribute.ShowInfo.IsVisible = true;
		RateAttribute.ShowInfo.AttributeName = FText::FromString(bOutputRate
			? FString::Printf(TEXT("%s输出率：{0}"), *ResourceName.LeftChop(1))
			: FString::Printf(TEXT("每秒恢复%s：{0}"), *ResourceName));
		RateAttribute.ShowInfo.AttributeDescription = FText::FromString(bOutputRate
			? TEXT("每秒可输送给技能的魔力点数，按固定游戏时间片供给。")
			: FString::Printf(TEXT("每秒自然恢复的%s点数，按固定游戏时间片结算。"), *ResourceName));
		OutDisplayDataList.Add(FLxAttributeValueTool::BuildDisplayData(RateAttribute));
	}
}

int32 FLxAttributeValueTool::GetRangeValueMin(const FLxRangeAttributeData& InAttributeData)
{
	const int32 DownwardValue = FMath::RoundToInt(InAttributeData.Value - InAttributeData.Value * InAttributeData.DownwardFloatingRatio);
	const int32 UpwardValue = FMath::RoundToInt(InAttributeData.Value + InAttributeData.Value * InAttributeData.UpwardFloatingRatio);
	return FMath::Min(DownwardValue, UpwardValue);
}

int32 FLxAttributeValueTool::GetRangeValueMax(const FLxRangeAttributeData& InAttributeData)
{
	const int32 DownwardValue = FMath::RoundToInt(InAttributeData.Value - InAttributeData.Value * InAttributeData.DownwardFloatingRatio);
	const int32 UpwardValue = FMath::RoundToInt(InAttributeData.Value + InAttributeData.Value * InAttributeData.UpwardFloatingRatio);
	return FMath::Max(DownwardValue, UpwardValue);
}

FLxAttributeDisplayData FLxAttributeValueTool::BuildDisplayData(const FLxScalarAttributeData& InAttributeData)
{
	FLxAttributeDisplayData Result = MakeDisplayData(InAttributeData, BuildScalarText(InAttributeData));
	Result.Value = InAttributeData.Value;
	return Result;
}

FLxAttributeDisplayData FLxAttributeValueTool::BuildDisplayData(const FLxResourceAttributeData& InAttributeData)
{
	FLxAttributeDisplayData Result = MakeDisplayData(InAttributeData, BuildIntegerText(InAttributeData.ValueLimit));
	Result.Value = InAttributeData.Value;
	Result.ValueLimit = InAttributeData.ValueLimit;
	Result.bHasValueLimit = true;
	return Result;
}

FLxAttributeDisplayData FLxAttributeValueTool::BuildDisplayData(const FLxRangeAttributeData& InAttributeData)
{
	const FText ValueText = FText::FromString(FString::Printf(TEXT("%d~%d"), GetRangeValueMin(InAttributeData), GetRangeValueMax(InAttributeData)));
	FLxAttributeDisplayData Result = MakeDisplayData(InAttributeData, ValueText);
	Result.Value = InAttributeData.Value;
	return Result;
}

void FLxAttributeValueTool::BuildDisplayDataList(const FLxTypedAttributeSnapshot& InAttributeSnapshot, TArray<FLxAttributeDisplayData>& OutDisplayDataList)
{
	OutDisplayDataList.Reset();
	for (const FLxScalarAttributeData& Data : InAttributeSnapshot.ScalarAttributes) OutDisplayDataList.Add(BuildDisplayData(Data));
	for (const FLxResourceAttributeData& Data : InAttributeSnapshot.ResourceAttributes)
	{
		OutDisplayDataList.Add(BuildDisplayData(Data));
		AppendResourceRateDisplayData(Data, false, OutDisplayDataList);
		if (Data.AttributeIDTag == LxTag_Attribute_Resource_Mana)
		{
			AppendResourceRateDisplayData(Data, true, OutDisplayDataList);
		}
	}
	for (const FLxRangeAttributeData& Data : InAttributeSnapshot.RangeAttributes) OutDisplayDataList.Add(BuildDisplayData(Data));
}

bool FLxAttributeValueTool::FindDisplayDataByIDTag(const FLxTypedAttributeSnapshot& InAttributeSnapshot, const FGameplayTag InAttributeIDTag, FLxAttributeDisplayData& OutDisplayData)
{
	TArray<FLxAttributeDisplayData> DisplayDataList;
	BuildDisplayDataList(InAttributeSnapshot, DisplayDataList);
	const FLxAttributeDisplayData* FoundData = DisplayDataList.FindByPredicate([InAttributeIDTag](const FLxAttributeDisplayData& Data) { return Data.AttributeIDTag == InAttributeIDTag; });
	if (FoundData == nullptr) return false;
	OutDisplayData = *FoundData;
	return true;
}
