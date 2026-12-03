#pragma once

#include "CoreMinimal.h"

class ACharacter;
class UWorld;
struct FLxCharacterSaveRecord;

/** 角色展示外观采集及关卡规范路径工具，出生位置由地图档案提供。 */
namespace LxCharacterPresentation
{
	/** 获取当前持久关卡的规范资产路径，移除编辑器运行前缀。 */
	LXARPG_API FSoftObjectPath GetLevelPath(const UWorld* World);
	/** 解析关卡重定向后比较完整路径，不把同名但不同目录的关卡视为相同。 */
	LXARPG_API bool IsInLevel(const FSoftObjectPath& LevelPath, const UWorld* World);
	/** 只采集角色类型与主体外观，主动清空旧角色位置字段。 */
	LXARPG_API void Capture(const ACharacter* Character, FLxCharacterSaveRecord& Record);
}
