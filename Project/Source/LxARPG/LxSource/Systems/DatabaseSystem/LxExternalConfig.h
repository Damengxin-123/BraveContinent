#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class UDataTable;
struct FLxCharacterBaseAttributeConfig;

namespace LxExternalConfig
{
    /** 游戏启动时读取全局玩法参数，缺失或无效时恢复内置规则。 */
    void ReloadGameplaySettings();

    /** 用有效外部词条定义覆盖原表的同 ID 定义，保留现有查询与回退。 */
    void LoadEntries();

    /** 在旧物品定义加载后叠加外部定义，返回需由管理器保留的技能流程资产表。 */
    UDataTable* LoadItems();

    /** 游戏启动时重读外部角色属性定义，供本次会话查询。 */
    void ReloadCharacterAttributes();

    /** 根据角色 ID 获取外部基础属性和已经绑定的图标；没有有效数据时允许旧表回退。 */
    bool GetCharacterAttributes(FGameplayTag CharacterId, FLxCharacterBaseAttributeConfig& OutConfig);
}
