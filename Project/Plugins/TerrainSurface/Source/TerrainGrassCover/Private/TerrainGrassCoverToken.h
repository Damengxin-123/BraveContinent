#pragma once
#include "UObject/Object.h"
#include "TerrainGrassCoverToken.generated.h"

/** 为一处地形草排除盒提供可实例化的临时标识，随登记释放，不保存到资产。 */
UCLASS(Transient,NotBlueprintable)
class UTerrainGrassCoverToken final : public UObject
{
    GENERATED_BODY()
};
