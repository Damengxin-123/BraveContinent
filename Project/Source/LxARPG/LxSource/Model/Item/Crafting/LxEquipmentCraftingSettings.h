#pragma once

#include "CoreMinimal.h"
#include "LxEquipmentCraftingSettings.generated.h"

/** 打造成功率随强化度或词条数衰减的参数。 */
USTRUCT()
struct FLxCraftSuccessSettings
{
    GENERATED_BODY()

    /** 强化度或词条数为零时的基础成功率，1.00 表示 100%。 */
    UPROPERTY()
    double InitialChance = 1.0;

    /** 进度每增加一个衰减间隔，基础成功率乘以此值。 */
    UPROPERTY()
    double DecayFactor = 0.50;

    /** 相邻两个衰减点的间隔，强化度按比例计算，词条按数量计算。 */
    UPROPERTY()
    double DecayInterval = 1.0;

    /** 在应用全局和铁匠倍率前使用的成功率下限。 */
    UPROPERTY()
    double MinimumChance = 0.01;
};

/** 装备强化的成功率、金价及强化度变化范围。 */
USTRUCT()
struct FLxCraftEnhancementSettings
{
    GENERATED_BODY()

    /** 基础成功率随当前强化度变化。 */
    UPROPERTY()
    FLxCraftSuccessSettings Success;

    /** 当前强化度为零时的基础金币费用。 */
    UPROPERTY()
    double BaseGold = 1.0;

    /** 当前强化度每增加 1.00，额外消耗的金币。 */
    UPROPERTY()
    double GoldPerEnhancement = 49.0;

    /** 强化成功增加或失败扣减的最小百分点。 */
    UPROPERTY()
    int32 MinimumChangePercent = 1;

    /** 强化成功增加或失败扣减的最大百分点。 */
    UPROPERTY()
    int32 MaximumChangePercent = 10;

    /** 只有强化度严格高于此值时，失败才扣减强化度。 */
    UPROPERTY()
    float FailurePenaltyThreshold = 0.30f;
};

/** 增加普通词条的成功率、费用和初始强度区间。 */
USTRUCT()
struct FLxCraftAddEntrySettings
{
    GENERATED_BODY()

    /** 基础成功率随现有普通词条数变化。 */
    UPROPERTY()
    FLxCraftSuccessSettings Success{1.0, 0.01, 10.0, 0.01};

    /** 装备没有普通词条时的基础金币费用。 */
    UPROPERTY()
    double BaseGold = 1.0;

    /** 每条现有普通词条增加的金币费用。 */
    UPROPERTY()
    double GoldPerEntry = 4.90;

    /** 新词条的初始强度下限，以整数百分比配置。 */
    UPROPERTY()
    int32 MinimumInitialPercent = 0;

    /** 新词条的初始强度上限，以整数百分比配置。 */
    UPROPERTY()
    int32 MaximumInitialPercent = 100;
};

/** 调整普通词条时的费用、提高概率和变动范围。 */
USTRUCT()
struct FLxCraftAdjustEntrySettings
{
    GENERATED_BODY()

    /** 按操作前的普通词条数计算的单条金币费用。 */
    UPROPERTY()
    double GoldPerEntry = 10.0;

    /** 调整选中词条时数值提高的概率。 */
    UPROPERTY()
    double IncreaseChance = 0.50;

    /** 调整数值的最小变动幅度，以百分点配置。 */
    UPROPERTY()
    int32 MinimumChangePercent = 0;

    /** 调整数值的最大变动幅度，以百分点配置。 */
    UPROPERTY()
    int32 MaximumChangePercent = 20;
};

/** 游戏启动时读取的全局打造数值，默认值与原公式一致。 */
USTRUCT()
struct FLxEquipmentCraftingSettings
{
    GENERATED_BODY()

    /** 与铁匠成功率倍率相乘，仅影响强化和增加词条。 */
    UPROPERTY()
    double SuccessMultiplier = 1.0;

    /** 与铁匠金币倍率相乘，影响所有打造操作。 */
    UPROPERTY()
    double GoldMultiplier = 1.0;

    /** 强化装备使用的参数。 */
    UPROPERTY()
    FLxCraftEnhancementSettings Enhance;

    /** 增加普通词条使用的参数。 */
    UPROPERTY()
    FLxCraftAddEntrySettings AddEntry;

    /** 调整普通词条使用的参数。 */
    UPROPERTY()
    FLxCraftAdjustEntrySettings AdjustEntry;

    /** 移除词条时，按操作前的普通词条数计算的单条金币费用。 */
    UPROPERTY()
    double RemoveEntryGoldPerEntry = 10.0;
};

namespace LxEquipmentCrafting
{
    /** 应用整套有效规则；发现无效数值时恢复内置默认值。 */
    bool SetSettings(const FLxEquipmentCraftingSettings& Settings);
}
