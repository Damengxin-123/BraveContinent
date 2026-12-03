#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxAttributeCoreType.h"
#include "LxExternalAssetRows.generated.h"

class ULxSkillFlowAsset;
class UTexture2D;

/** 消耗品、材料、增益和技能以行名为资产配置 ID。 */
USTRUCT(BlueprintType, DisplayName="物品资产索引")
struct LXARPG_API FLxItemAssetRow : public FTableRowBase
{
    GENERATED_BODY()

    /** 物品在格子和详情界面显示的图标，可沿用界面默认图标。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品资产", DisplayName="图标")
    TSoftObjectPtr<UTexture2D> Icon;

    /** 仅技能物品需要的可执行技能流程。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品资产", DisplayName="技能流程")
    TObjectPtr<ULxSkillFlowAsset> SkillFlow = nullptr;
};

/** 同一个角色属性在不同界面位置使用的图标和图集裁切配置。 */
USTRUCT(BlueprintType, DisplayName="角色属性图标配置")
struct LXARPG_API FLxCharacterAttributeIcons
{
    GENERATED_BODY()

    /** 属性主体使用的图标。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性资产", DisplayName="属性图标")
    FLxAttributeIconConfig Icon;

    /** 资源每秒恢复字段使用的图标；留空时由界面沿用原规则。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性资产", DisplayName="每秒恢复图标")
    FLxAttributeIconConfig RecoveryIcon;

    /** 资源每秒输出字段使用的图标；留空时由界面沿用原规则。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性资产", DisplayName="每秒输出图标")
    FLxAttributeIconConfig OutputIcon;
};

/** 角色基础属性 JSON 使用行名关联一套属性图标。 */
USTRUCT(BlueprintType, DisplayName="角色属性资产索引")
struct LXARPG_API FLxCharacterAttributeAssetRow : public FTableRowBase
{
    GENERATED_BODY()

    /** 以现有属性 ID 为键，配置纹理、裁切范围和显示顺序。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色属性资产", DisplayName="属性图标映射")
    TMap<FName, FLxCharacterAttributeIcons> AttributeIcons;
};
