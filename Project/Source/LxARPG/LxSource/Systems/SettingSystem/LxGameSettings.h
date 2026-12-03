#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LxGameSettings.generated.h"

class ULxGameDataTablesManager;
class ULxDamageCalculationFlow;
class ULxInteractionUIManager;
class ULxUIManager;
class UDataTable;

/** 项目全局开发者设置，保存运行时需要创建的核心管理器类型。 */
UCLASS(config=Game, defaultconfig, DisplayName="游戏设置")
class LXARPG_API ULxGameSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** 创建游戏全局设置，并初始化默认的核心类型配置。 */
	ULxGameSettings();

	/** 自动存档使用的本地槽位名称，同一存档内交互对象ID必须全局唯一。 */
	UPROPERTY(EditDefaultsOnly, config, Category="存档", DisplayName="存档槽名称")
	FString SaveSlotName = TEXT("LxARPG_AutoSave");

	/** 专用服独立世界档，保存仓库、宝箱、时间和世界对象。 */
	UPROPERTY(EditDefaultsOnly, config, Category="存档|专用服务器", DisplayName="专用服务器世界存档槽")
	FString DedicatedWorldSaveSlot = TEXT("BraveContinent_OnlineWorld");

	/** 专用服在此距离内复制玩家、小怪、技能和掉落。 */
	UPROPERTY(EditDefaultsOnly, config, Category="联机|专用服务器", DisplayName="实体同步距离", meta=(ClampMin="1.00", Units="m"))
	float DedicatedReplicationDistanceMeters = 60.00f;

	/** 平台存档接口使用的本地用户索引。 */
	UPROPERTY(EditDefaultsOnly, config, Category="存档", DisplayName="存档用户索引", meta=(ClampMin="0"))
	int32 SaveUserIndex = 0;

	/** 游戏数据表管理器软类型，运行时按需加载，避免引擎启动期间提前加载特效等依赖资产。 */
	UPROPERTY(EditDefaultsOnly, config, Category="数据|管理器类型", DisplayName="游戏数据表管理器类型")
	TSoftClassPtr<ULxGameDataTablesManager> GameDataTablesManagerClass;

	/** 主 UI 管理器软类型，在创建玩家界面时加载蓝图及其子界面依赖。 */
	UPROPERTY(EditDefaultsOnly, config, Category="UI|管理器类型", DisplayName="UI管理器类型")
	TSoftClassPtr<ULxUIManager> UIManagerClass;

	/** 交互 UI 管理器类型。该对象现在由主 UI 管理器创建，不再单独 AddToPlayerScreen。 */
	UPROPERTY(EditDefaultsOnly, config, Category="UI|管理器类型", DisplayName="交互UI管理器类型")
	TSubclassOf<ULxInteractionUIManager> InteractionUIManagerClass;

	/** 全局伤害计算流程类型，所有角色伤害组件都会按该类型创建自己的运行时流程实例。 */
	UPROPERTY(EditDefaultsOnly, config, Category="战斗|伤害计算", DisplayName="伤害计算流程类型")
	TSubclassOf<ULxDamageCalculationFlow> DamageCalculationFlowClass;

	/** 角色基础属性配置表，行结构使用 FLxCharacterBaseAttributeConfig。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, config, Category="数据|角色", DisplayName="角色基础属性表",
		meta=(RequiredAssetDataTags="RowStructure=/Script/LxARPG.LxCharacterBaseAttributeConfig"))
	TSoftObjectPtr<UDataTable> CharacterBaseAttributeTable;

    /** 外部装备 JSON 使用资产表行名查找图标、模型和持有配置。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, config, Category="数据|装备", DisplayName="装备资产表",
        meta=(RequiredAssetDataTags="RowStructure=/Script/LxARPG.LxEquipmentAssetRow"))
    TSoftObjectPtr<UDataTable> EquipmentAssetTable;

    /** 消耗品、材料、增益和技能 JSON 使用的图标和技能流程映射。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, config, Category="数据|物品", DisplayName="物品资产表",
        meta=(RequiredAssetDataTags="RowStructure=/Script/LxARPG.LxItemAssetRow"))
    TSoftObjectPtr<UDataTable> ItemAssetTable;

    /** 角色基础属性 JSON 使用的图标、图集区域和展示顺序映射。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, config, Category="数据|角色", DisplayName="角色属性资产表",
        meta=(RequiredAssetDataTags="RowStructure=/Script/LxARPG.LxCharacterAttributeAssetRow"))
    TSoftObjectPtr<UDataTable> CharacterAttributeAssetTable;
};
