#pragma once
#include "Materials/MaterialInstanceConstant.h"
#include "TerrainLayerSettings.h"
#include "TerrainSurfaceMaterial.generated.h"

class ULandscapeGrassType;
class UMaterialFunctionInterface;
class UMaterialParameterCollection;
class UTexture2D;

/** 叠层的空间覆盖规则。 */
UENUM()
enum class ETerrainCoverage : uint8
{
    Paint UMETA(DisplayName="手刷"),
    Height UMETA(DisplayName="海拔"),
    Slope UMETA(DisplayName="坡度")
};

/** 单层的渲染素材与植被设置。 */
USTRUCT()
struct TERRAINSURFACE_API FTerrainSurface
{
    GENERATED_BODY()
    /** 名称。 */
    UPROPERTY(EditAnywhere, Category="图层", meta=(DisplayName="名称"))
    FString Title;
    /** 启用。 */
    UPROPERTY(EditAnywhere, Category="图层", meta=(DisplayName="启用"))
    bool bEnabled = true;
    /** 地表函数。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="地表函数"))
    TObjectPtr<UMaterialFunctionInterface> SurfaceFunction;
    /** 颜色贴图。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="颜色贴图"))
    TObjectPtr<UTexture2D> ColorMap;
    /** 基础颜色。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="基础颜色"))
    FLinearColor Color = FLinearColor(0.25f, 0.32f, 0.16f);
    /** 法线贴图。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="法线贴图"))
    TObjectPtr<UTexture2D> NormalMap;
    /** 切线空间法线。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="切线空间法线"))
    FVector Normal = FVector::UpVector;
    /** 金属度贴图（红通道）。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="金属度贴图（红通道）"))
    TObjectPtr<UTexture2D> MetalMap;
    /** 金属度。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="金属度", ClampMin="0", ClampMax="1"))
    float Metal = 0.0f;
    /** 粗糙度贴图（红通道）。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="粗糙度贴图（红通道）"))
    TObjectPtr<UTexture2D> RoughMap;
    /** 粗糙度。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="粗糙度", ClampMin="0", ClampMax="1"))
    float Rough = 0.75f;
    /** 平铺长度（米）。 */
    UPROPERTY(EditAnywhere, Category="素材", meta=(DisplayName="平铺长度（米）", ClampMin="0.01"))
    float TileMeters = 5.0f;
    /** 地形草类型。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="地形草类型"))
    TObjectPtr<ULandscapeGrassType> Grass;
    /** 最低覆盖比例。 */
    UPROPERTY(EditAnywhere, Category="植被", meta=(DisplayName="最低覆盖比例", ClampMin="0", ClampMax="1"))
    float GrassThreshold = 0.0f;
};

/** 自动地表参考材质中需要跨层共享的遮罩用途。 */
UENUM()
enum class ETerrainReferenceMask : uint8
{
    None UMETA(DisplayName="普通图层"),
    Grass UMETA(DisplayName="草地植被"),
    Mud UMETA(DisplayName="泥地抑制岩坡"),
    Rock UMETA(DisplayName="陡坡岩壁"),
    Snow UMETA(DisplayName="高山积雪"),
    Shore UMETA(DisplayName="海岸沙地")
};

/** 可增删和排序的覆盖层，列表后项优先。 */
USTRUCT()
struct TERRAINSURFACE_API FTerrainOverlay : public FTerrainSurface
{
    GENERATED_BODY()
    /** 已接入自动地表参数集时使用的原版遮罩。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="自动地表用途"))
    ETerrainReferenceMask ReferenceMask = ETerrainReferenceMask::None;
    /** 使用本层阈值和曲线替代参数集中的海拔或斜坡参数。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="覆盖参数集数值", EditCondition="ReferenceMask == ETerrainReferenceMask::Snow || ReferenceMask == ETerrainReferenceMask::Shore || ReferenceMask == ETerrainReferenceMask::Rock", EditConditionHides))
    bool bOverrideReferenceValues = false;
    /** 覆盖规则。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="覆盖规则"))
    ETerrainCoverage Rule = ETerrainCoverage::Paint;
    /** 绘制目标名。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="绘制目标名", EditCondition="Rule == ETerrainCoverage::Paint", EditConditionHides))
    FName PaintName = NAME_None;
    /** 开始阈值（米或度）。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="开始阈值（米或度）", EditCondition="Rule != ETerrainCoverage::Paint", EditConditionHides))
    float Start = 0.0f;
    /** 完全覆盖阈值（米或度）。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="完全覆盖阈值（米或度）", EditCondition="Rule != ETerrainCoverage::Paint", EditConditionHides))
    float End = 45.0f;
    /** 使用原自动斜坡曲线。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="使用原自动斜坡曲线", EditCondition="Rule == ETerrainCoverage::Slope", EditConditionHides))
    bool bReferenceSlope = false;
    /** 法线偏移。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="法线偏移", EditCondition="bReferenceSlope", EditConditionHides))
    float SlopeOffset = 0.0f;
    /** 斜坡系数。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="斜坡系数", EditCondition="bReferenceSlope", EditConditionHides))
    float SlopeFactor = 1.0f;
    /** 斜坡指数。 */
    UPROPERTY(EditAnywhere, Category="规则", meta=(DisplayName="斜坡指数", EditCondition="bReferenceSlope", EditConditionHides))
    float SlopePower = 1.0f;
};

/** 可直接赋给地形的配置式材质实例。 */
UCLASS(meta=(DisplayName="地形材质"))
class TERRAINSURFACE_API UTerrainSurfaceMaterial : public UMaterialInstanceConstant
{
    GENERATED_BODY()
public:
#if WITH_EDITORONLY_DATA
    /** 新建资产采用三组配置，旧资产保留已保存的生成规则。 */
    UPROPERTY()
    bool bGroupedLayers = false;
    /** 按高度区间匹配的地形层。 */
    UPROPERTY(EditAnywhere, Category="高度自动匹配", meta=(DisplayName="高度层", TitleProperty="Name"))
    TArray<FTerrainHeightLayer> HeightLayers;
    /** 优先覆盖高度层的坡面。 */
    UPROPERTY(EditAnywhere, Category="坡度自动匹配", meta=(DisplayName="坡度层", TitleProperty="Name"))
    TArray<FTerrainSlopeLayer> SlopeLayers;
    /** 列表后项优先的独立手刷层。 */
    UPROPERTY(EditAnywhere, Category="普通层", meta=(DisplayName="手刷图层（后项优先）", TitleProperty="Name"))
    TArray<FTerrainLayerSettings> PaintLayers;
    /** 未有自动匹配或绘制权重时使用的唯一图层。 */
    UPROPERTY(EditAnywhere, Category="普通层", meta=(DisplayName="基础层", GetOptions="GetBaseLayerOptions"))
    FName BasePaintLayer;
    /** 绑定原自动地形材质的参数集，启用手刷权重混合及同源规则。 */
    UPROPERTY(EditAnywhere, Category="地形配置", meta=(DisplayName="自动地表参数集"))
    TObjectPtr<UMaterialParameterCollection> ReferenceParameters;
    /** 基础层。 */
    UPROPERTY(EditAnywhere, Category="地形配置", meta=(DisplayName="基础层"))
    FTerrainSurface Base;
    /** 覆盖层（后项优先）。 */
    UPROPERTY(EditAnywhere, Category="地形配置", meta=(DisplayName="覆盖层（后项优先）", TitleProperty="Title"))
    TArray<FTerrainOverlay> Layers;
    /** 兜底颜色。 */
    UPROPERTY(EditAnywhere, Category="地形配置", meta=(DisplayName="兜底颜色"))
    FLinearColor Fallback = FLinearColor::Gray;
    /** 当前母材质对应的结构签名，用于复用编译结果。 */
    UPROPERTY()
    FString GraphKey;
#endif
#if WITH_EDITOR
    /** 生成基础层下拉菜单，仅包含启用的普通层。 */
    UFUNCTION()
    TArray<FString> GetBaseLayerOptions() const;
    /** 返回三组配置的冲突和缺失信息，各问题单独成行。 */
    FString CheckLayerSettings() const;
    /** 将规则检查接入编辑器的资产验证。 */
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
