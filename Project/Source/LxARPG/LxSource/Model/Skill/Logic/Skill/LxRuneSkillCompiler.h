#pragma once

#include "LxARPG/LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"

class ULxSkillFlowAsset;
class ULxSkillFlowNode;
class UTexture2D;

/** 在预览、封装与恢复时按同一套规则生成既有技能流程。 */
namespace LxRuneSkill
{
	/** 首版允许的效果槽与单阶段修饰槽上限。 */
	inline constexpr int32 MaxStages = 3;
	/** 每个效果可承载的修饰数量。 */
	inline constexpr int32 MaxModifiers = 3;
	/** 单角色可保存的自制技能数量。 */
	inline constexpr int32 MaxRecipes = 64;
	/** 玩家可填写的技能名称长度。 */
	inline constexpr int32 MaxNameLength = 24;

	/** 按目录顺序列出角色可以使用的永久技术。 */
	TArray<FLxRuneDisplayData> ListLearned(const TArray<FName>& Learned);

	/** 旧角色保留原先默认掌握的全部基础技术。 */
	void MigrateStarterRunes(TArray<FName>& Learned);

	/** 判断目录中是否存在该技术，包括待学习的高阶技术。 */
	bool IsKnownRune(FName Id);

	/** 判断角色是否已经学会指定技术。 */
	bool IsLearnedRune(FName Id, const TArray<FName>& Learned);

	/** 判断技术是否为效果符文。 */
	bool IsEffect(FName Id);

	/** 判断修饰可否附着在指定效果上。 */
	bool IsCompatible(FName Modifier, FName Effect);

	/** 判断两个修饰是否属于可互相替换的同功能等级。 */
	bool IsSameModifierFamily(FName First, FName Second);

	/** 检查组装内容、已学状态以及封装名称。 */
	bool Validate(const FLxRuneSkillRecipe& Recipe, const TArray<FName>& Learned, bool bRequireName, FText& Error);

	/** 将校验后的孔位转换为可执行技能流程，同时生成面向玩家的说明。 */
	ULxSkillFlowAsset* Compile(UObject* Outer, const FLxRuneSkillRecipe& Recipe, FText& Description, FText& Error);

	/** 读取阶段对应的默认技能图标。 */
	UTexture2D* LoadIcon(FName Effect);
}
