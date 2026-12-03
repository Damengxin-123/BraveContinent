#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

/** 自制技能的学习来源与材料物品标识。 */
namespace LxRuneEconomy
{
    /** 商人教授的技术。 */
    const TArray<FName>& Shop();
    /** 怪物可能掉落的技术。 */
    const TArray<FName>& Monster();
    /** 随机宝箱可生成的技术。 */
    const TArray<FName>& Chest();
    /** 获取卷轴对应的背包物品标签。 */
    FGameplayTag Scroll(FName Rune);
    /** 从物品标签识别符文卷轴。 */
    FName ReadScroll(FGameplayTag Tag);
    /** 获取用于封装和重复掉落转换的材料。 */
    FGameplayTag Crystal();
}
