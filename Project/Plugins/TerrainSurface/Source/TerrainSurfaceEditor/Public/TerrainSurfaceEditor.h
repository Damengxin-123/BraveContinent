#pragma once
#include "AssetDefinitionDefault.h"
#include "Factories/Factory.h"
#include "TerrainSurfaceMaterial.h"
#include "TerrainSurfaceEditor.generated.h"

class ALandscape;

/** 内容浏览器的新建地形材质入口。 */
UCLASS()
class UTerrainSurfaceFactory : public UFactory
{
    GENERATED_BODY()
public:
    /** 设置可创建的材质类型。 */
    UTerrainSurfaceFactory();
    /** 创建带可用基础层的材质。 */
    virtual UObject* FactoryCreateNew(UClass* Class, UObject* Outer, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};

/** 注册专用资产名称与配置编辑窗口。 */
UCLASS()
class UTerrainSurfaceDefinition : public UAssetDefinitionDefault
{
    GENERATED_BODY()
public:
    /** 内容浏览器显示名称。 */
    virtual FText GetAssetDisplayName() const override { return NSLOCTEXT("TerrainSurface","Asset","地形材质"); }
    /** 配置资产的标识颜色。 */
    virtual FLinearColor GetAssetColor() const override { return FLinearColor(0.24f, 0.52f, 0.25f); }
    /** 此编辑器对应的资产类型。 */
    virtual TSoftClassPtr<UObject> GetAssetClass() const override { return UTerrainSurfaceMaterial::StaticClass(); }
};

/** 供配置面板及编辑器脚本共用的操作。 */
UCLASS()
class UTerrainSurfaceEditing : public UObject
{
    GENERATED_BODY()
public:
    /** 更新母材质结构、参数和已使用此材质的地形。 */
    UFUNCTION(BlueprintCallable, Category="地形材质", meta=(DisplayName="应用地形材质配置"))
    static bool Rebuild(UTerrainSurfaceMaterial* Material);

    /** 将配置应用于指定地形并关联手刷目标。 */
    UFUNCTION(BlueprintCallable, Category="地形材质", meta=(DisplayName="应用到地形"))
    static bool ApplyToLandscape(UTerrainSurfaceMaterial* Material, ALandscape* Landscape);
};
