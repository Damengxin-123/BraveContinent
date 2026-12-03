#pragma once

#include "CoreMinimal.h"

class USaveGame;
class ULxGameSaveData;
struct FLxCharacterSaveRecord;

/** 将旧的完整槽位快照转换为容量加非空索引记录，所有个人进度和实例状态均保留。 */
namespace LxSaveCompaction
{
	/** 保留背包容量与非空物品原索引，拒绝重复或越界索引，不重建或重掷装备。 */
	LXARPG_API bool CompactCharacter(FLxCharacterSaveRecord& Record, FString& Error);
	/** 为仓库和宝箱提取独立容量，删除空槽记录；商店售罄条目继续保留。 */
	LXARPG_API bool CompactWorld(ULxGameSaveData* Data, FString& Error);
	/** 精简单个角色或地图快照，失败不修改原对象。 */
	LXARPG_API bool Compact(USaveGame* Data, FString& Error);
	/** 用同一套规范化规则逐字段比较，允许空槽表达不同，其他持久数据必须相同。 */
	LXARPG_API bool Equivalent(const USaveGame* Before, const USaveGame* After, FString& Error);
}
