#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "LxEquipmentAssetRow.generated.h"

class ULxEquipmentVisualDefinition;
class UStaticMesh;
class UTexture2D;

/** 装备资产表使用行名作为外部配置引用的资产配置 ID。 */
USTRUCT(BlueprintType, DisplayName="装备资产索引")
struct LXARPG_API FLxEquipmentAssetRow : public FTableRowBase
{
    GENERATED_BODY()

    /** 背包格子、拖拽和物品详情使用的图标。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备资产", DisplayName="图标")
    TSoftObjectPtr<UTexture2D> Icon;

    /** 穿戴时显示的模型，可与持有配置复用不同的装备外观。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备资产", DisplayName="模型")
    TSoftObjectPtr<UStaticMesh> Mesh;

    /** 保留现有挂点、握持姿态、武器实体和战斗配置。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备资产", DisplayName="装备持有配置")
    TSoftObjectPtr<ULxEquipmentVisualDefinition> VisualDefinition;
};
