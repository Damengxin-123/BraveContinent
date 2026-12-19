#pragma once

#include "CoreMinimal.h"
#include "LxRuneSkillTypes.generated.h"

/** 符文在技能组装界面中的分类。 */
UENUM(BlueprintType, DisplayName="符文分类")
enum class ELxRuneCategory : uint8
{
	Effect UMETA(DisplayName="效果"),
	DamageModifier UMETA(DisplayName="伤害修饰"),
	EffectModifier UMETA(DisplayName="效果修饰"),
	Production UMETA(DisplayName="生活生产")
};

/** 已学符文列表中需要展示的静态资料。 */
USTRUCT(BlueprintType, DisplayName="符文资料")
struct LXARPG_API FLxRuneDisplayData
{
	GENERATED_BODY()

	/** 跨存档版本保留的技术标识。 */
	UPROPERTY(BlueprintReadOnly, Category="技能|符文", DisplayName="符文标识")
	FName Id;

	/** 符文的用途分组。 */
	UPROPERTY(BlueprintReadOnly, Category="技能|符文", DisplayName="符文分类")
	ELxRuneCategory Category = ELxRuneCategory::Effect;

	/** 符文的短名称。 */
	UPROPERTY(BlueprintReadOnly, Category="技能|符文", DisplayName="符文名称")
	FText Name;

	/** 符文的用途与单段魔力增减。 */
	UPROPERTY(BlueprintReadOnly, Category="技能|符文", DisplayName="符文说明")
	FText Description;
};

/** 一个效果孔位以及只作用于该阶段的修饰孔位。 */
USTRUCT(BlueprintType, DisplayName="符文技能阶段")
struct LXARPG_API FLxRuneSkillStage
{
	GENERATED_BODY()

	/** 阶段使用的效果技术。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="技能|符文", DisplayName="效果符文")
	FName Effect;

	/** 从上到下排列的修饰技术。 */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category="技能|符文", DisplayName="修饰符文")
	TArray<FName> Modifiers;

	/** 比较阶段变化，供存档恢复和增量复制判断使用。 */
	bool operator==(const FLxRuneSkillStage& Other) const = default;
};

/** 封装技能的存档与网络记录，可据此重建运行时技能流程。 */
USTRUCT(BlueprintType, DisplayName="符文技能配方")
struct LXARPG_API FLxRuneSkillRecipe
{
	GENERATED_BODY()

	/** 技能背包和快捷栏共用的稳定实例标识，新建草稿时为空。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="技能|符文", DisplayName="技能实例标识")
	FGuid Id;

	/** 玩家自定义显示名称。 */
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="技能|符文", DisplayName="技能名称")
	FString Name;

	/** 按左到右排列的阶段。 */
	UPROPERTY(SaveGame, BlueprintReadWrite, Category="技能|符文", DisplayName="技能阶段")
	TArray<FLxRuneSkillStage> Stages;

	/** 封装时实际借用了法典的额外槽位，卸下法典后暂时不能施放。 */
	UPROPERTY(SaveGame)
	bool bRequiresTome = false;

	/** 判断配方是否变化，原物品已匹配时复用流程。 */
	bool operator==(const FLxRuneSkillRecipe& Other) const = default;
};

/** 角色已额外习得的技术，以及已经封装的技能。 */
USTRUCT()
struct LXARPG_API FLxRuneSkillBook
{
	GENERATED_BODY()

	/** 获取体系版本，旧角色记录以零标志迁移。 */
	UPROPERTY(SaveGame)
	int32 AcquisitionVersion = 0;

	/** 额外习得的永久技术标识，基础技术由目录默认授予。 */
	UPROPERTY(SaveGame)
	TArray<FName> Learned;

	/** 已封装的玩家自制技能。 */
	UPROPERTY(SaveGame)
	TArray<FLxRuneSkillRecipe> Recipes;
};
