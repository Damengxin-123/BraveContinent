#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Styling/SlateBrush.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxAttributeUIData.generated.h"

/** 已格式化的单行属性展示数据，不参与角色数值计算。 */
USTRUCT(BlueprintType, meta=(DisplayName="属性界面条目"))
struct LXARPG_API FLxAttributeUIRow
{
	GENERATED_BODY()
	/** 数据来源属性标签。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="属性标签"))
	FGameplayTag AttributeTag;
	/** 按现有标签层级解析的分类。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="分类标签"))
	FGameplayTag CategoryTag;
	/** 不包含数值和富文本标记的属性名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色属性|条目", meta=(DisplayName="属性名称"))
	FText Name;
	/** 来自真实角色快照的格式化数值。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色属性|条目", meta=(DisplayName="属性数值"))
	FText Value;
	/** 数据表中的属性说明。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="属性说明"))
	FText Description;
	/** 本条目对应的小图标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="角色属性|条目", meta=(DisplayName="属性图标"))
	FSlateBrush Icon;
	/** 分类内排序值。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|条目", meta=(DisplayName="显示顺序"))
	int32 SortOrder = 100;
};

/** 单个现有标签分类与其可见条目。 */
USTRUCT(BlueprintType, meta=(DisplayName="属性界面分类"))
struct LXARPG_API FLxAttributeUIGroup
{
	GENERATED_BODY()
	/** 现有属性根分类标签。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|分类", meta=(DisplayName="分类标签"))
	FGameplayTag CategoryTag;
	/** 分类的中文标题。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|分类", meta=(DisplayName="分类名称"))
	FText Name;
	/** 排序后的可见属性，不包含能力值。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="角色属性|分类", meta=(DisplayName="属性列表"))
	TArray<FLxAttributeUIRow> Rows;
};

/** 与控件生命周期无关的属性分类和格式化逻辑。 */
namespace LxAttributePresentation
{
	/** 从快照生成能力值及七类详情；分类以标签层级为准。 */
	LXARPG_API void Build(const FLxTypedAttributeSnapshot& Snapshot,
		TArray<FLxAttributeUIRow>& OutAbilities, TArray<FLxAttributeUIGroup>& OutGroups);
}
