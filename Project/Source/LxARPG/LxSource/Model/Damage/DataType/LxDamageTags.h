#pragma once

#include "NativeGameplayTags.h"

// 通用效果根标签。
UE_DECLARE_GAMEPLAY_TAG_EXTERN(LxTag_CommonEffect);

// 伤害效果标签。
UE_DECLARE_GAMEPLAY_TAG_EXTERN(LxTag_CommonEffect_DamageEffect);
UE_DECLARE_GAMEPLAY_TAG_EXTERN(LxTag_CommonEffect_DamageEffect_Normal);

namespace LxDamageTypes
{
	/** 元素伤害类型用于装备抗性和种族加成，不包含普通伤害和毒素。 */
	LXARPG_API bool IsElemental(FGameplayTag DamageType);
}
