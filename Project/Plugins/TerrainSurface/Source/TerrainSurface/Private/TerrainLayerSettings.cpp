#include "TerrainLayerSettings.h"
#include "TerrainSurfaceMaterial.h"
#include "LandscapeGrassType.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

TArray<FString> UTerrainSurfaceMaterial::GetBaseLayerOptions() const
{
    TArray<FString> Options;
    for (const auto& L : PaintLayers)
        if (L.bEnabled && !L.Name.IsNone()) Options.AddUnique(L.Name.ToString());
    return Options;
}

FString UTerrainSurfaceMaterial::CheckLayerSettings() const
{
    TArray<FString> Errors;
    TSet<const ULandscapeGrassType*> AllGrass;
    TSet<FName> PaintNames;
    auto CheckSurface = [&](const FTerrainLayerSettings& L, const FString& Label)
    {
        if (!L.ColorMap) Errors.Add(Label + TEXT("：请设置颜色贴图。"));
        if (L.bUseNormal && !L.NormalMap) Errors.Add(Label + TEXT("：已启用法线贴图，请选择贴图。"));
        if (L.bUseRoughness && !L.RoughMap) Errors.Add(Label + TEXT("：已启用粗糙度贴图，请选择贴图。"));
        if (L.bUseMetallic && !L.MetalMap) Errors.Add(Label + TEXT("：已启用金属度贴图，请选择贴图。"));
        if (!FMath::IsFinite(L.TileMeters) || L.TileMeters < 0.01f) Errors.Add(Label + TEXT("：平铺长度必须至少为 0.01 米。"));
        if (L.bUseDistantGrass)
        {
            if (!L.DistantGrassMap) Errors.Add(Label + TEXT("：请设置远景草颜色贴图。"));
            if (!FMath::IsFinite(L.DistantGrassTileMeters) || L.DistantGrassTileMeters<0.01f)
                Errors.Add(Label + TEXT("：远景平铺长度必须至少为 0.01 米。"));
            const auto& Fade=L.DistantGrassFadeMeters;
            if (!FMath::IsFinite(Fade.Min) || !FMath::IsFinite(Fade.Max) || Fade.Min<0 || Fade.Max<=Fade.Min)
                Errors.Add(Label + TEXT("：远景过渡起点必须非负，终点须大于起点。"));
        }
        for (const auto& G : L.GrassTypes) if (G) AllGrass.Add(G.Get());
    };
    auto CheckRanges = [&](const auto& Layers, const TCHAR* Group, bool bSlope)
    {
        for (int32 I=0; I<Layers.Num(); ++I)
        {
            const auto& L=Layers[I];
            if (!L.bEnabled) continue;
            const FString Label=FString::Printf(TEXT("%s[%d] %s"),Group,I+1,*L.Name.ToString());
            CheckSurface(L,Label);
            if (!FMath::IsFinite(L.Range.Min) || !FMath::IsFinite(L.Range.Max) || L.Range.Min>=L.Range.Max ||
                (bSlope && (L.Range.Min<0 || L.Range.Max>90)))
                Errors.Add(Label + (bSlope ? TEXT("：坡度范围须在 0～90 度内，起点小于终点。") : TEXT("：高度范围起点须小于终点。")));
            if (!FMath::IsFinite(L.Transition) || L.Transition<0 || (bSlope && L.Transition>90))
                Errors.Add(Label + TEXT("：过渡宽度无效。"));
            for (int32 J=0; J<I; ++J)
            {
                const auto& Other=Layers[J];
                const float Low=FMath::Max(Other.Range.Min,L.Range.Min), High=FMath::Min(Other.Range.Max,L.Range.Max);
                if (Other.bEnabled && Low<High)
                    Errors.Add(FString::Printf(TEXT("%s 与 %s[%d] %s 范围冲突：%.2f～%.2f %s。"),*Label,Group,J+1,*Other.Name.ToString(),Low,High,bSlope?TEXT("度"):TEXT("米")));
            }
        }
    };
    CheckRanges(HeightLayers,TEXT("高度层"),false);
    CheckRanges(SlopeLayers,TEXT("坡度层"),true);
    for (int32 I=0; I<PaintLayers.Num(); ++I)
    {
        const auto& L=PaintLayers[I];
        if (!L.bEnabled) continue;
        const FString Label=FString::Printf(TEXT("普通层[%d] %s"),I+1,*L.Name.ToString());
        CheckSurface(L,Label);
        if (L.Name.IsNone() || PaintNames.Contains(L.Name)) Errors.Add(Label+TEXT("：绘制名称须非空且唯一。"));
        PaintNames.Add(L.Name);
    }
    // 全部普通层被移除或暂停时仍可仅用自动层；重启普通层后恢复原选择。
    if (!PaintNames.IsEmpty() && !PaintNames.Contains(BasePaintLayer))
        Errors.Add(TEXT("请在已启用的普通层中选择一个基础层。"));
    if (AllGrass.Num()>32) Errors.Add(TEXT("不同地形草类型超过引擎上限 32 种。"));
    return FString::Join(Errors,TEXT("\n"));
}

EDataValidationResult UTerrainSurfaceMaterial::IsDataValid(FDataValidationContext& Context) const
{
    const auto Result=Super::IsDataValid(Context);
    const FString Errors=bGroupedLayers ? CheckLayerSettings() : FString();
    if (Errors.IsEmpty()) return Result;
    Context.AddError(FText::FromString(Errors));
    return EDataValidationResult::Invalid;
}
#endif
