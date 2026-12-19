#pragma once

#include "CoreMinimal.h"
#include "TerrainLayerSettings.generated.h"

class UTexture2D;
class ULandscapeGrassType;

/** 高度、坡度与手刷图层共用的地表及植被配置。 */
USTRUCT()
struct TERRAINSURFACE_API FTerrainLayerSettings
{
    GENERATED_BODY()

    /** 显示名称；普通层同时以此名称关联地形绘制权重。 */
    UPROPERTY(EditAnywhere, Category="图层", meta=(DisplayName="图层名称"))
    FName Name;
    /** 暂停该层的绘制、范围检查和植被输出。 */
    UPROPERTY(EditAnywhere, Category="图层", meta=(DisplayName="启用图层"))
    bool bEnabled = true;
    /** 启用的图层必须提供颜色纹理。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="颜色贴图（必填）"))
    TObjectPtr<UTexture2D> ColorMap;
    /** 一次纹理重复覆盖的世界长度。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="平铺长度（米）", ClampMin="0.01"))
    float TileMeters = 5.00f;
    /** 启用独立法线纹理。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="启用法线贴图"))
    bool bUseNormal = false;
    /** 可选的切线空间法线纹理。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="法线贴图", EditCondition="bUseNormal"))
    TObjectPtr<UTexture2D> NormalMap;
    /** 使用红色通道作为粗糙度。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="启用粗糙度贴图"))
    bool bUseRoughness = false;
    /** 启用后的粗糙度纹理。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="粗糙度贴图", EditCondition="bUseRoughness"))
    TObjectPtr<UTexture2D> RoughMap;
    /** 未使用粗糙度纹理时的常量。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="粗糙度", EditCondition="!bUseRoughness", ClampMin="0", ClampMax="1"))
    float Roughness = 0.75f;
    /** 使用红色通道作为金属度。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="启用金属度贴图"))
    bool bUseMetallic = false;
    /** 启用后的金属度纹理。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="金属度贴图", EditCondition="bUseMetallic"))
    TObjectPtr<UTexture2D> MetalMap;
    /** 未使用金属度纹理时的常量。 */
    UPROPERTY(EditAnywhere, Category="地表", meta=(DisplayName="金属度", EditCondition="!bUseMetallic", ClampMin="0", ClampMax="1"))
    float Metallic = 0.00f;
    /** 同一最终图层权重驱动的地形草资产，密度与剔除距离由各资产管理。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="地形草类型"))
    TArray<TObjectPtr<ULandscapeGrassType>> GrassTypes;
    /** 在本层地表颜色上按视距渐入草甸远景纹理。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="启用远景草贴图"))
    bool bUseDistantGrass = false;
    /** 立体草淡出后显示的平铺颜色贴图。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="远景草颜色贴图", EditCondition="bUseDistantGrass", EditConditionHides))
    TObjectPtr<UTexture2D> DistantGrassMap;
    /** 草甸远景纹理在世界空间中重复一次的长度。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="远景平铺长度（米）", EditCondition="bUseDistantGrass", EditConditionHides, ClampMin="0.01"))
    float DistantGrassTileMeters = 10.00f;
    /** 从开始显现到完全覆盖的镜头距离，通常与草种的剔除范围一致。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="远景过渡距离（米）", EditCondition="bUseDistantGrass", EditConditionHides, ClampMin="0"))
    FFloatInterval DistantGrassFadeMeters = FFloatInterval(28.00f,48.00f);
};

/** 以世界高度（米）为依据的自动层。 */
USTRUCT()
struct TERRAINSURFACE_API FTerrainHeightLayer : public FTerrainLayerSettings
{
    GENERATED_BODY()
    /** 高度区间的上下边界。 */
    UPROPERTY(EditAnywhere, Category="自动规则", meta=(DisplayName="高度范围（米）"))
    FFloatInterval Range = FFloatInterval(0.00f, 100.00f);
    /** 每个边界两侧合计的过渡宽度，相邻层共享接缝。 */
    UPROPERTY(EditAnywhere, Category="自动规则", meta=(DisplayName="过渡宽度（米）", ClampMin="0"))
    float Transition = 10.00f;
};

/** 以地形几何法线与竖直方向的夹角为依据的自动层。 */
USTRUCT()
struct TERRAINSURFACE_API FTerrainSlopeLayer : public FTerrainLayerSettings
{
    GENERATED_BODY()
    /** 从水平地面到垂直崖壁的角度区间。 */
    UPROPERTY(EditAnywhere, Category="自动规则", meta=(DisplayName="坡度范围（度）", ClampMin="0", ClampMax="90"))
    FFloatInterval Range = FFloatInterval(30.00f, 90.00f);
    /** 每个边界两侧合计的角度过渡宽度。 */
    UPROPERTY(EditAnywhere, Category="自动规则", meta=(DisplayName="过渡宽度（度）", ClampMin="0", ClampMax="90"))
    float Transition = 5.00f;
};
