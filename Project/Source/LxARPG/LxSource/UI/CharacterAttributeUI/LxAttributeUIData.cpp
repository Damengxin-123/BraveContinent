#include "LxAttributeUIData.h"
#include "Algo/Sort.h"
#include "LxARPG/LxSource/Core/Tools/LxAttributeValueTool.h"

namespace LxAttributePresentation
{
	/** 显式中文分类名可在打包后使用，不依赖编辑器枚举显示元数据。 */
	static const TCHAR* Categories[] = {TEXT("资源"), TEXT("战斗"), TEXT("判定"), TEXT("掉落"), TEXT("行动"), TEXT("元素"), TEXT("信仰")};
	/** 按项目单位规范显示米和每秒速率，始终保留两位小数。 */
	static FText Decimal(float Value)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 2;
		Options.MaximumFractionalDigits = 2;
		return FText::AsNumber(Value, &Options);
	}
	/** 取数据表名称模板的文本部分，同时移除数值占位符后的冒号。 */
	static FText AttributeName(const FLxAttributeDisplayData& Data)
	{
		FString Name = Data.ShowInfo.AttributeName.ToString();
		// 名称模板可能为“基础移动速度：{0} 米/秒”；数值与单位由右侧统一显示。
		const int32 ValuePlaceholder = Name.Find(TEXT("{0}"));
		if (ValuePlaceholder != INDEX_NONE) Name = Name.Left(ValuePlaceholder);
		Name.TrimStartAndEndInline();
		while (Name.EndsWith(TEXT("：")) || Name.EndsWith(TEXT(":"))) Name.LeftChopInline(1);
		Name.TrimStartAndEndInline();
		// 原资源模板只展示上限；新窗口同时展示当前值与上限，因此使用资源本名。
		if (Data.bHasValueLimit) Name.RemoveFromEnd(TEXT("上限"));
		if (Name.IsEmpty())
		{
			const FString Tag = Data.AttributeIDTag.ToString();
			int32 Dot = INDEX_NONE; Tag.FindLastChar(TEXT('.'), Dot); Name = Tag.Mid(Dot + 1);
		}
		return FText::FromString(Name.TrimStartAndEnd());
	}
	void Build(const FLxTypedAttributeSnapshot& Snapshot,
		TArray<FLxAttributeUIRow>& OutAbilities, TArray<FLxAttributeUIGroup>& OutGroups)
	{
		OutAbilities.Reset(); OutGroups.Reset();
		for (const TCHAR* Category : Categories)
		{
			FLxAttributeUIGroup& Group = OutGroups.AddDefaulted_GetRef();
			Group.CategoryTag = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("属性.")) + Category)), false);
			Group.Name = FText::FromString(FString(Category) + TEXT("属性"));
		}
		const FGameplayTag AbilityTag = FGameplayTag::RequestGameplayTag(TEXT("属性.能力值"), false);
		TArray<FLxAttributeDisplayData> DataList;
		FLxAttributeValueTool::BuildDisplayDataList(Snapshot, DataList);
		TSet<FGameplayTag> Seen;
		for (const FLxAttributeDisplayData& Data : DataList)
		{
			if (!Data.ShowInfo.IsVisible || !Data.AttributeIDTag.IsValid() || Seen.Contains(Data.AttributeIDTag)) continue;
			Seen.Add(Data.AttributeIDTag);
			const bool bAbility = Data.AttributeIDTag.MatchesTag(AbilityTag);
			FLxAttributeUIGroup* Group = OutGroups.FindByPredicate([&Data](const FLxAttributeUIGroup& Entry)
			{ return Data.AttributeIDTag.MatchesTag(Entry.CategoryTag); });
			if (!bAbility && !Group) continue;
			FLxAttributeUIRow Row;
			Row.AttributeTag = Data.AttributeIDTag;
			Row.CategoryTag = bAbility ? AbilityTag : Group->CategoryTag;
			Row.Name = AttributeName(Data);
			Row.Description = Data.ShowInfo.AttributeDescription;
			Row.Value = Data.ValueText;
			const FString Tag = Data.AttributeIDTag.ToString();
			if (Data.bHasValueLimit)
				Row.Value = FText::Format(NSLOCTEXT("LxAttributeUI", "ResourceValue", "{0} / {1}"),
					FText::AsNumber(FMath::RoundToInt(Data.Value)), FText::AsNumber(FMath::RoundToInt(Data.ValueLimit)));
			else if (Tag == TEXT("属性.行动.基础移动速度"))
				Row.Value = FText::Format(NSLOCTEXT("LxAttributeUI", "MetersPerSecond", "{0} 米/秒"), Decimal(Data.Value));
			else if (Tag.EndsWith(TEXT(".每秒恢复"))) Row.Value = Decimal(Data.Value);
			else if (Tag.EndsWith(TEXT(".每秒输出")))
				Row.Value = FText::Format(NSLOCTEXT("LxAttributeUI", "OutputPerSecond", "{0} /秒"), Decimal(Data.Value));
			Row.Icon = Data.ShowInfo.IconConfig.MakeBrush();
			Row.SortOrder = Data.ShowInfo.IconConfig.SortOrder;
			if (bAbility) OutAbilities.Add(MoveTemp(Row)); else Group->Rows.Add(MoveTemp(Row));
		}
		const auto Sort = [](const FLxAttributeUIRow& A, const FLxAttributeUIRow& B)
		{ return A.SortOrder != B.SortOrder ? A.SortOrder < B.SortOrder : A.AttributeTag.ToString() < B.AttributeTag.ToString(); };
		Algo::Sort(OutAbilities, Sort);
		for (FLxAttributeUIGroup& Group : OutGroups) Algo::Sort(Group.Rows, Sort);
	}
}
