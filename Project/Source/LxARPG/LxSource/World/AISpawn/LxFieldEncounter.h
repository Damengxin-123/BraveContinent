#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

struct FLxCharacterBaseAttributeConfig;

/** 主关卡固定遭遇。新生成和从存档恢复的怪物使用同一规则，不读取玩家等级。 */
struct FLxFieldEncounter
{
	/** 大陆上该点的首领概率，负数表示沿用旧地图配置。 */
	float BossChance = -1.00f;
	/** 裂隙影响区的怪物忽略逃跑行为。 */
	bool bRiftEmpowered = false;
	/** 所在狩猎区域，零档不参与主关卡成长。 */
	int32 Tier = 0;
	/** 最终怪物等级，包含头目提升。 */
	int32 Level = 0;
	/** 小地图使用的区域名。 */
	const TCHAR* Region = TEXT("");
	/** 包含随机头目与固定首领。 */
	bool bElite = false;
	/** 守护宝箱的固定首领。 */
	bool bBoss = false;
	/** 在普通群体中保留一只头目的点位。 */
	bool bEliteCamp = false;

	/** 以持久化的点位和米制中心确定区域，不随怪物移动变化。 */
	static FLxFieldEncounter Resolve(FGameplayTag SpawnId, const FVector& CenterMeters, bool bIsElite = false, bool bIsBoss = false);
	/** 修改该实例的配置副本，后续词条、状态重算沿用此基础值。 */
	void ApplyAttributes(FLxCharacterBaseAttributeConfig& Config) const;
	/** 每只怪物掉落相应区域的制作材料。 */
	FGameplayTag GetMaterial() const;
	/** 每档金币，头目及固定首领按三倍结算。 */
	int32 GetGold() const;
	/** 击杀者获得的战斗职业总经验。 */
	int32 GetExperience() const;
	/** 提供本区推荐等级和短地名。 */
	FText GetRegionTitle() const;
};
