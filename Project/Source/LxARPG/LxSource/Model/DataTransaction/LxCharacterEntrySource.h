#pragma once

#include "CoreMinimal.h"
#include "LxCharacterEntrySource.generated.h"

/** 角色事务根据词条来源汇总和撤销效果，枚举值与已有配置和存档一致。 */
UENUM(BlueprintType, meta=(DisplayName="角色词条来源"))
enum class ELxCharacterEntrySource : uint8
{
	None UMETA(DisplayName="无"),
	Backpack UMETA(DisplayName="背包"),
	Equipment UMETA(DisplayName="装备"),
	Buff UMETA(DisplayName="Buff"),
	Skill UMETA(DisplayName="技能"),
	Profession UMETA(DisplayName="职业"),
	Other UMETA(DisplayName="其他"),
	CharacterDefault UMETA(DisplayName="角色默认配置"),
};
