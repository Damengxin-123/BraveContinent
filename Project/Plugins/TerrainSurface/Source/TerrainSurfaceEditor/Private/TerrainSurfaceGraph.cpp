#include "TerrainSurfaceEditor.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialFunctionInterface.h"
#include "Materials/MaterialExpressionBlendMaterialAttributes.h"
#include "Materials/MaterialExpressionMakeMaterialAttributes.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLandscapeGrassOutput.h"
#include "Materials/MaterialExpressionLandscapeLayerSample.h"
#include "Materials/MaterialExpressionLandscapeVisibilityMask.h"
#include "Materials/MaterialExpressionLandscapeLayerBlend.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionConstant.h"
#include "LandscapeGrassType.h"
#include "MaterialEditingLibrary.h"
#include "Misc/SecureHash.h"

/** 同步已引用配置的关卡，保留既有绘制数据。 */
void RefreshSurfaceLandscapes(UTerrainSurfaceMaterial* Asset);

namespace
{
using FNode = UMaterialExpression;

/** 为每个槽生成稳定的实例参数名称。 */
FName Param(int32 Slot, const TCHAR* Field)
{
    return FName(*FString::Printf(TEXT("地表_%d_%s"), Slot, Field));
}

/** 已校验图层的生成顺序与共享边界数据。 */
struct FConfiguredLayer
{
    /** 原始素材和植被引用。 */
    const FTerrainLayerSettings* Source;
    /** 图层所属的自动或手刷组。 */
    ETerrainCoverage Rule;
    /** 高度或坡度的主体区间。 */
    FFloatInterval Range;
    /** 两端实际使用的过渡全宽。 */
    float LowerWidth, UpperWidth;

    /** 仅将启用的贴图交给共用地表节点生成器。 */
    FTerrainSurface SurfaceData() const
    {
        FTerrainSurface S;
        S.ColorMap=Source->ColorMap;
        S.NormalMap=Source->bUseNormal ? Source->NormalMap.Get() : nullptr;
        S.RoughMap=Source->bUseRoughness ? Source->RoughMap.Get() : nullptr;
        S.MetalMap=Source->bUseMetallic ? Source->MetalMap.Get() : nullptr;
        S.TileMeters=Source->TileMeters;
        S.Rough=Source->Roughness;
        S.Metal=Source->Metallic;
        return S;
    }
};

/** 精确相接的两层共享较窄的接缝，两个掩码在接缝内互补。 */
TArray<FConfiguredLayer> GatherLayers(const UTerrainSurfaceMaterial& A)
{
    TArray<FConfiguredLayer> Result;
    auto AddBands=[&](const auto& Layers, ETerrainCoverage Rule)
    {
        for (const auto& L : Layers)
        {
            if (!L.bEnabled) continue;
            const float Width=FMath::Min(L.Transition,L.Range.Max-L.Range.Min);
            float Lo=Width, Hi=Width;
            for (const auto& Other : Layers)
            {
                if (!Other.bEnabled) continue;
                const float Shared=FMath::Min(Other.Transition,Other.Range.Max-Other.Range.Min);
                if (Other.Range.Max==L.Range.Min) Lo=FMath::Min(Lo,Shared);
                if (Other.Range.Min==L.Range.Max) Hi=FMath::Min(Hi,Shared);
            }
            Result.Add({&L,Rule,L.Range,Lo,Hi});
        }
    };
    AddBands(A.HeightLayers,ETerrainCoverage::Height);
    AddBands(A.SlopeLayers,ETerrainCoverage::Slope);
    for (const auto& P : A.PaintLayers)
        if (P.bEnabled) Result.Add({&P,ETerrainCoverage::Paint,FFloatInterval(0,1),0,0});
    return Result;
}

/** 按结构签名决定是否重建，阈值、贴图和颜色通过实例更新。 */
struct FSurfaceGraph
{
    /** 存放生成节点的母材质。 */
    UMaterial* Material;
    /** 当前节点横坐标。 */
    int32 X = 0;
    /** 当前图层纵坐标。 */
    int32 Y = 0;

    /** 添加一个表达式到当前图层。 */
    template<class T> T* Node()
    {
        X += 210;
        return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
    }

    /** 创建一个有默认值的标量参数。 */
    FNode* Scalar(int32 Slot, const TCHAR* Field, float Value)
    {
        auto* N = Node<UMaterialExpressionScalarParameter>();
        N->ParameterName = Param(Slot,Field);
        N->DefaultValue = Value;
        return N;
    }

    /** 创建颜色或切线向量参数。 */
    FNode* Vector(int32 Slot, const TCHAR* Field, FLinearColor Value)
    {
        auto* N = Node<UMaterialExpressionVectorParameter>();
        N->ParameterName = Param(Slot,Field);
        N->DefaultValue = Value;
        return N;
    }

    /** 生成一个数学表达式，所有依赖显式接入。 */
    FNode* Math(const TCHAR* Code, std::initializer_list<TPair<FName,FNode*>> Inputs, ECustomMaterialOutputType Type = CMOT_Float1)
    {
        auto* N = Node<UMaterialExpressionCustom>();
        N->Code = Code;
        N->OutputType = Type;
        N->Inputs.Reset();
        for (const auto& Pair : Inputs)
        {
            auto& In = N->Inputs.AddDefaulted_GetRef();
            In.InputName = Pair.Key;
            In.Input.Connect(0, Pair.Value);
        }
        return N;
    }

    /** 使用世界平铺坐标读取贴图。 */
    FNode* Texture(int32 Slot, const TCHAR* Field, UTexture2D* Asset, FNode* UV)
    {
        auto* N = Node<UMaterialExpressionTextureSampleParameter2D>();
        N->ParameterName = Param(Slot, Field);
        N->Texture = Asset;
        N->AutoSetSampleType();
        N->SamplerSource = SSM_Wrap_WorldGroupSettings;
        N->Coordinates.Connect(0, UV);
        return N;
    }

    /** 从已有属性函数或独立通道构造地表。 */
    FNode* Surface(int32 Slot, const FTerrainSurface& S, const FTerrainLayerSettings* Layer=nullptr)
    {
        if (S.SurfaceFunction)
        {
            auto* N = Node<UMaterialExpressionMaterialFunctionCall>();
            N->SetMaterialFunction(S.SurfaceFunction);
            return N;
        }
        auto* N = Node<UMaterialExpressionMakeMaterialAttributes>();
        FNode* UV = nullptr;
        if (S.ColorMap || S.NormalMap || S.MetalMap || S.RoughMap)
        {
            UV = Math(TEXT("return Pos.xy / (100.0 * max(Meters, 0.01));"),
                {{TEXT("Pos"),Node<UMaterialExpressionWorldPosition>()},{TEXT("Meters"),Scalar(Slot,TEXT("平铺"),S.TileMeters)}}, CMOT_Float2);
        }
        N->BaseColor.Connect(0, S.ColorMap ? Texture(Slot,TEXT("颜色图"),S.ColorMap,UV) : Vector(Slot,TEXT("颜色"),S.Color));
        if (Layer && Layer->bUseDistantGrass)
        {
            auto* Position=Node<UMaterialExpressionWorldPosition>();
            auto* Distance=Node<UMaterialExpressionDistance>();
            Distance->A.Connect(0,Position);
            Distance->B.Connect(0,Node<UMaterialExpressionCameraPositionWS>());
            auto* FarUV=Math(TEXT("return P.xy / (100.0 * max(Tile,0.01));"),
                {{TEXT("P"),Position},{TEXT("Tile"),Scalar(Slot,TEXT("远草平铺"),Layer->DistantGrassTileMeters)}},CMOT_Float2);
            auto* Blend=Node<UMaterialExpressionLinearInterpolate>();
            Blend->A.Connect(0,N->BaseColor.Expression);
            Blend->B.Connect(0,Texture(Slot,TEXT("远草图"),Layer->DistantGrassMap,FarUV));
            Blend->Alpha.Connect(0,Math(TEXT("return smoothstep(Start,End,D*0.01);"),
                {{TEXT("D"),Distance},{TEXT("Start"),Scalar(Slot,TEXT("远草起点"),Layer->DistantGrassFadeMeters.Min)},
                 {TEXT("End"),Scalar(Slot,TEXT("远草终点"),Layer->DistantGrassFadeMeters.Max)}}));
            N->BaseColor.Connect(0,Blend);
        }
        const FVector V = S.Normal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
        N->Normal.Connect(0, S.NormalMap ? Texture(Slot,TEXT("法线图"),S.NormalMap,UV) : Vector(Slot,TEXT("法线"),FLinearColor(V.X,V.Y,V.Z)));
        N->Metallic.Connect(S.MetalMap ? 1 : 0, S.MetalMap ? Texture(Slot,TEXT("金属图"),S.MetalMap,UV) : Scalar(Slot,TEXT("金属"),S.Metal));
        N->Roughness.Connect(S.RoughMap ? 1 : 0, S.RoughMap ? Texture(Slot,TEXT("粗糙图"),S.RoughMap,UV) : Scalar(Slot,TEXT("粗糙"),S.Rough));
        return N;
    }

    /** 读取原版参数集，缺少绑定时回退到可编辑的本地参数。 */
    FNode* ReferenceValue(const UTerrainSurfaceMaterial& A, int32 Slot, const TCHAR* LocalName,
        float LocalValue, const TCHAR* GlobalName, bool bUseLocal, float UnitScale=1.f)
    {
        const auto* Entry = A.ReferenceParameters && !bUseLocal ? A.ReferenceParameters->GetScalarParameterByName(GlobalName) : nullptr;
        if (!Entry) return Scalar(Slot,LocalName,LocalValue);
        auto* Read=Node<UMaterialExpressionCollectionParameter>();
        Read->Collection=A.ReferenceParameters;
        Read->ParameterName=Entry->ParameterName;
        Read->ParameterId=Entry->Id;
        if (UnitScale==1.f) return Read;
        auto* Scale=Node<UMaterialExpressionMultiply>();
        Scale->A.Connect(0,Read);
        Scale->ConstB=UnitScale;
        return Scale;
    }

    /** 计算当前手刷、高度或坡度层的覆盖率。 */
    FNode* Mask(const UTerrainSurfaceMaterial& A, int32 Slot, const FTerrainOverlay& L, FNode* Mud)
    {
        if (L.Rule == ETerrainCoverage::Paint)
        {
            auto* N = Node<UMaterialExpressionLandscapeLayerSample>();
            N->ParameterName = L.PaintName;
            return N;
        }
        FNode* Value;
        if (L.Rule == ETerrainCoverage::Height)
        {
            Value = Math(TEXT("return Pos.z * 0.01;"),{{TEXT("Pos"),Node<UMaterialExpressionWorldPosition>()}});
            const bool bShore=L.ReferenceMask==ETerrainReferenceMask::Shore;
            if (A.ReferenceParameters && (bShore || L.ReferenceMask==ETerrainReferenceMask::Snow))
            {
                FNode* Begin=ReferenceValue(A,Slot,TEXT("开始"),L.Start,bShore?TEXT("沙地开始高度"):TEXT("雪层开始高度"),L.bOverrideReferenceValues,0.01f);
                FNode* End=ReferenceValue(A,Slot,TEXT("结束"),L.End,bShore?TEXT("沙地结束高度"):TEXT("雪层结束高度"),L.bOverrideReferenceValues,0.01f);
                FNode* Above=Math(TEXT("float lo=min(Start,Finish),hi=max(Start,Finish); return hi==lo?step(lo,Z):smoothstep(lo,hi,Z);"),
                    {{TEXT("Start"),Begin},{TEXT("Finish"),End},{TEXT("Z"),Value}});
                return bShore ? Math(TEXT("return 1-W;"),{{TEXT("W"),Above}}) : Above;
            }
        }
        else
        {
            FNode* Normal = Node<UMaterialExpressionVertexNormalWS>();
            if (L.bReferenceSlope)
            {
                if (A.ReferenceParameters && L.ReferenceMask==ETerrainReferenceMask::Rock)
                {
                    return Math(TEXT("float flat=saturate(pow(max((N.z+Offset)*Factor,0.0),max(P,0.001))); return 1-saturate(flat+Mud);"),
                        {{TEXT("N"),Normal},{TEXT("Mud"),Mud},
                         {TEXT("Offset"),ReferenceValue(A,Slot,TEXT("偏移"),L.SlopeOffset,TEXT("斜坡-偏移"),L.bOverrideReferenceValues)},
                         {TEXT("Factor"),ReferenceValue(A,Slot,TEXT("系数"),L.SlopeFactor,TEXT("斜坡-系数"),L.bOverrideReferenceValues)},
                         {TEXT("P"),ReferenceValue(A,Slot,TEXT("指数"),L.SlopePower,TEXT("斜坡-幂"),L.bOverrideReferenceValues)}});
                }
                return Math(TEXT("return 1.0-saturate(pow(max((N.z+Offset)*Factor,0.0),max(Exponent,0.001)));"),
                    {{TEXT("N"),Normal},{TEXT("Offset"),Scalar(Slot,TEXT("偏移"),L.SlopeOffset)},
                     {TEXT("Factor"),Scalar(Slot,TEXT("系数"),L.SlopeFactor)},{TEXT("Exponent"),Scalar(Slot,TEXT("指数"),L.SlopePower)}});
            }
            Value = Math(TEXT("return degrees(acos(saturate(N.z)));"),{{TEXT("N"),Normal}});
        }
        return Math(TEXT("float d=Finish-Begin; if(abs(d)<0.00001) return step(Begin,V); float t=saturate((V-Begin)/d); return t*t*(3-2*t);"),
            {{TEXT("V"),Value},{TEXT("Begin"),Scalar(Slot,TEXT("开始"),L.Start)},{TEXT("Finish"),Scalar(Slot,TEXT("结束"),L.End)}});
    }

    /** 从地表函数读取可选的标量输出，保留调用节点的输出序号。 */
    FNode* SurfaceOutput(FNode* SurfaceNode, FName Name)
    {
        auto* Call=Cast<UMaterialExpressionMaterialFunctionCall>(SurfaceNode);
        if (!Call) return nullptr;
        const int32 Index=Call->FunctionOutputs.IndexOfByPredicate(
            [Name](const FFunctionExpressionOutput& Pin){return Pin.Output.OutputName==Name;});
        if (Index==INDEX_NONE) return nullptr;
        auto* Value=Node<UMaterialExpressionMultiply>();
        Value->A.Connect(Index,Call);
        Value->ConstB=1.f;
        return Value;
    }

    /** 三组按基础、海拔、坡度、手刷优先级混合。植被复用完全相同的最终权重。 */
    void BuildGrouped(const UTerrainSurfaceMaterial& A,const TArray<FConfiguredLayer>& Layers)
    {
        auto* One=Node<UMaterialExpressionConstant>();
        One->R=1;
        FNode* Zero=Node<UMaterialExpressionConstant>();
        auto* Fallback=Node<UMaterialExpressionMakeMaterialAttributes>();
        Fallback->BaseColor.Connect(0,Vector(-1,TEXT("兜底"),A.Fallback));
        FNode* Result=Fallback;
        TArray<FNode*> Surfaces, Alphas;
        int32 Base=INDEX_NONE;
        for (int32 I=0; I<Layers.Num(); ++I)
        {
            X=0; Y+=400;
            Surfaces.Add(Surface(I,Layers[I].SurfaceData(),Layers[I].Source));
            if (Layers[I].Rule==ETerrainCoverage::Paint && Layers[I].Source->Name==A.BasePaintLayer)
            {
                Base=I;
                Result=Surfaces[I];
            }
        }
        Alphas.SetNumZeroed(Layers.Num());
        for (const ETerrainCoverage Rule : {ETerrainCoverage::Height,ETerrainCoverage::Slope,ETerrainCoverage::Paint})
        {
            FNode* Value=nullptr;
            FNode* Total=Zero;
            TArray<int32> Slots;
            for (int32 I=0; I<Layers.Num(); ++I)
            {
                const auto& L=Layers[I];
                if (L.Rule!=Rule) continue;
                X=0; Y+=250;
                Slots.Add(I);
                if (Rule==ETerrainCoverage::Paint)
                {
                    auto* N=Node<UMaterialExpressionLandscapeLayerSample>();
                    N->ParameterName=L.Source->Name;
                    Alphas[I]=N;
                    continue;
                }
                if (!Value)
                {
                    if (Rule==ETerrainCoverage::Height)
                    {
                        // 地形草固定网格使用 UV1 的局部高度，避免离屏像素深度重建产生海拔偏差。
                        auto* Coordinates=Node<UMaterialExpressionTextureCoordinate>();
                        Coordinates->CoordinateIndex=1;
                        Value=Math(TEXT("#if defined(FIXED_GRID) && FIXED_GRID\nreturn WSDemote(TransformLocalPositionToWorld(Parameters,float3(0,0,H.y))).z*.01;\n#else\nreturn P.z*.01;\n#endif"),
                            {{TEXT("P"),Node<UMaterialExpressionWorldPosition>()},{TEXT("H"),Coordinates}});
                    }
                    else Value=Math(TEXT("return degrees(acos(saturate(normalize(N).z)));"),{{TEXT("N"),Node<UMaterialExpressionVertexNormalWS>()}});
                }
                Alphas[I]=Math(TEXT("float l=Lw*.5,h=Hw*.5; float a=l>0?smoothstep(Lo-l,Lo+l,V):step(Lo,V); float b=h>0?1-smoothstep(Hi-h,Hi+h,V):1-step(Hi,V); return (Slope>0 && Lo<=0?1:a)*(Slope>0 && Hi>=90?1:b);"),
                    {{TEXT("V"),Value},{TEXT("Lo"),Scalar(I,TEXT("下限"),L.Range.Min)},{TEXT("Hi"),Scalar(I,TEXT("上限"),L.Range.Max)},
                     {TEXT("Lw"),Scalar(I,TEXT("下界过渡"),L.LowerWidth)},{TEXT("Hw"),Scalar(I,TEXT("上界过渡"),L.UpperWidth)},
                     {TEXT("Slope"),Rule==ETerrainCoverage::Slope?One:Zero}});
                Total=Math(TEXT("return A+B;"),{{TEXT("A"),Total},{TEXT("B"),Alphas[I]}});
            }
            if (Slots.IsEmpty()) continue;
            FNode* Accumulated=Rule==ETerrainCoverage::Paint ? nullptr : Math(TEXT("return saturate(1-S);"),{{TEXT("S"),Total}});
            for (int32 I : Slots)
            {
                if (Accumulated)
                {
                    FNode* W=Alphas[I];
                    Accumulated=Math(TEXT("return A+B;"),{{TEXT("A"),Accumulated},{TEXT("B"),W}});
                    Alphas[I]=Math(TEXT("return W/max(S,.000001);"),{{TEXT("W"),W},{TEXT("S"),Accumulated}});
                }
                auto* Blend=Node<UMaterialExpressionBlendMaterialAttributes>();
                Blend->A.Connect(0,Result);
                Blend->B.Connect(0,Surfaces[I]);
                Blend->Alpha.Connect(0,Alphas[I]);
                Result=Blend;
            }
        }
        Material->GetExpressionInputForProperty(MP_MaterialAttributes)->Connect(0,Result);
        // 地形组件含洞口时，引擎自动启用遮罩混合；所有表层共用同一份洞口权重。
        auto* Visibility=Node<UMaterialExpressionLandscapeVisibilityMask>();
        for (UMaterialExpression* Expression : Material->GetExpressions())
            if (auto* Attributes=Cast<UMaterialExpressionMakeMaterialAttributes>(Expression))
                Attributes->OpacityMask.Connect(0,Visibility);
        TMap<ULandscapeGrassType*,FNode*> GrassWeights;
        TArray<ULandscapeGrassType*> Ordered;
        auto AddGrass=[&](int32 Slot,FNode* Weight)
        {
            TSet<ULandscapeGrassType*> InLayer;
            for (ULandscapeGrassType* G : Layers[Slot].Source->GrassTypes)
            {
                if (!G || InLayer.Contains(G)) continue;
                InLayer.Add(G);
                if (FNode** Prior=GrassWeights.Find(G))
                    *Prior=Math(TEXT("return saturate(A+B);"),{{TEXT("A"),*Prior},{TEXT("B"),Weight}});
                else { GrassWeights.Add(G,Weight); Ordered.Add(G); }
            }
        };
        FNode* Left=One;
        for (int32 I=Layers.Num()-1; I>=0; --I)
        {
            if (!Layers[I].Source->GrassTypes.IsEmpty())
                AddGrass(I,Math(TEXT("return A*B;"),{{TEXT("A"),Alphas[I]},{TEXT("B"),Left}}));
            Left=Math(TEXT("return R*(1-A);"),{{TEXT("R"),Left},{TEXT("A"),Alphas[I]}});
        }
        if (Base!=INDEX_NONE) AddGrass(Base,Left);
        if (!Ordered.IsEmpty())
        {
            auto* Output=Node<UMaterialExpressionLandscapeGrassOutput>();
            Output->GrassTypes.Reset();
            for (auto* Type : Ordered)
            {
                auto& G=Output->GrassTypes.Emplace_GetRef(Param(Output->GrassTypes.Num(),TEXT("植被")));
                G.GrassType=Type;
                G.Input.Connect(0,Math(TEXT("float w=saturate(W); return w*w;"),{{TEXT("W"),GrassWeights[Type]}}));
            }
        }
    }

    /** 按相同叠加顺序构造地表和最终植被覆盖权重。 */
    void Build(const UTerrainSurfaceMaterial& A)
    {
        auto* Fallback = Node<UMaterialExpressionMakeMaterialAttributes>();
        Fallback->BaseColor.Connect(0,Vector(-1,TEXT("兜底"),A.Fallback));
        FNode* Result = A.Base.bEnabled ? Surface(0,A.Base) : Fallback;
        TArray<FNode*> Masks;
        Masks.SetNumZeroed(A.Layers.Num()+1);
        auto* One = Node<UMaterialExpressionConstant>();
        One->R = 1.0f;
        Masks[0] = A.Base.bEnabled ? One : nullptr;
        auto* Zero=Node<UMaterialExpressionConstant>();
        FNode* Mud=Zero;
        FNode* Snow=Zero;
        FNode* Rock=Zero;
        FNode* Shore=Zero;
        FNode* AlpineSurface=nullptr;
        FNode* AlpineMask=Zero;
        FNode* AlpineGrass=nullptr;
        int32 AlpineSlot=INDEX_NONE;
        int32 WeightedCount=0;
        FNode* PaintSum=Zero;
        if (A.ReferenceParameters)
        {
            UMaterialExpressionLandscapeLayerBlend* Painted=nullptr;
            for (; WeightedCount<A.Layers.Num() && A.Layers[WeightedCount].Rule==ETerrainCoverage::Paint; ++WeightedCount)
            {
                const auto& L=A.Layers[WeightedCount];
                if (!L.bEnabled || L.PaintName.IsNone()) continue;
                if (!Painted) Painted=Node<UMaterialExpressionLandscapeLayerBlend>();
                auto& Input=Painted->Layers.AddDefaulted_GetRef();
                Input.LayerName=L.PaintName;
                Input.BlendType=LB_WeightBlend;
                Input.LayerInput.Connect(0,Surface(WeightedCount+1,L));
                FNode* W=Mask(A,WeightedCount+1,L,Zero);
                Masks[WeightedCount+1]=W;
                PaintSum=Math(TEXT("return A+B;"),{{TEXT("A"),PaintSum},{TEXT("B"),W}});
            }
            if (Painted)
            {
                auto* Blend=Node<UMaterialExpressionBlendMaterialAttributes>();
                Blend->A.Connect(0,Result);
                Blend->B.Connect(0,Painted);
                Blend->Alpha.Connect(0,Math(TEXT("return W>0.0?1.0:0.0;"),{{TEXT("W"),PaintSum}}));
                Result=Blend;
                if (A.Base.bEnabled) Masks[0]=Math(TEXT("return W>0.0?0.0:1.0;"),{{TEXT("W"),PaintSum}});
            }
            for (int32 I=0; I<A.Layers.Num(); ++I)
            {
                const auto& L=A.Layers[I];
                if (L.bEnabled && L.Rule==ETerrainCoverage::Paint && !L.PaintName.IsNone() && L.ReferenceMask==ETerrainReferenceMask::Mud)
                    Mud=Masks[I+1] ? Masks[I+1] : Mask(A,I+1,L,Zero);
            }
        }
        for (int32 I=WeightedCount; I<A.Layers.Num(); ++I)
        {
            const auto& L=A.Layers[I];
            if (!L.bEnabled || (L.Rule==ETerrainCoverage::Paint && L.PaintName.IsNone())) continue;
            X=0;
            Y+=440;
            auto* Blend=Node<UMaterialExpressionBlendMaterialAttributes>();
            Blend->A.Connect(0,Result);
            FNode* LayerSurface=Surface(I+1,L);
            FNode* Band=L.Rule==ETerrainCoverage::Height ? SurfaceOutput(LayerSurface,TEXT("高山覆盖")) : nullptr;
            Masks[I+1]=Band ? Band : Mask(A,I+1,L,Mud);
            if (Band)
            {
                AlpineSlot=I+1;
                AlpineSurface=LayerSurface;
                AlpineMask=Band;
                AlpineGrass=SurfaceOutput(LayerSurface,TEXT("草斑密度"));
            }
            if (AlpineSurface && L.ReferenceMask==ETerrainReferenceMask::Rock)
            {
                auto* RockBand=Node<UMaterialExpressionBlendMaterialAttributes>();
                RockBand->A.Connect(0,LayerSurface);
                RockBand->B.Connect(0,AlpineSurface);
                RockBand->Alpha.Connect(0,Math(TEXT("return Band*(1-Snow);"),{{TEXT("Band"),AlpineMask},{TEXT("Snow"),Snow}}));
                LayerSurface=RockBand;
            }
            Blend->B.Connect(0,LayerSurface);
            if (L.ReferenceMask==ETerrainReferenceMask::Snow) Snow=Masks[I+1];
            if (L.ReferenceMask==ETerrainReferenceMask::Rock) Rock=Masks[I+1];
            if (L.ReferenceMask==ETerrainReferenceMask::Shore) Shore=Masks[I+1];
            Blend->Alpha.Connect(0,Masks[I+1]);
            Result=Blend;
        }
        Material->GetExpressionInputForProperty(MP_MaterialAttributes)->Connect(0,Result);
        UMaterialExpressionLandscapeGrassOutput* Output=nullptr;
        FNode* Remaining=One;
        FNode* ExtraRemaining=One;
        for (int32 I=Masks.Num()-1; I>=0; --I)
        {
            if (!Masks[I]) continue;
            const FTerrainSurface& S = I ? static_cast<const FTerrainSurface&>(A.Layers[I-1]) : A.Base;
            if (S.Grass)
            {
                if (!Output)
                {
                    Output=Node<UMaterialExpressionLandscapeGrassOutput>();
                    Output->GrassTypes.Reset();
                }
                auto& Grass=Output->GrassTypes.Emplace_GetRef(Param(I,TEXT("草")));
                Grass.GrassType=S.Grass;
                FNode* Limit=Scalar(I,TEXT("草阈值"),S.GrassThreshold);
                FNode* Weight;
                if (A.ReferenceParameters && I>0 && I<=WeightedCount && A.Layers[I-1].ReferenceMask==ETerrainReferenceMask::Grass)
                {
                    Weight=Math(TEXT("float w=saturate((Grass*(1-Shore)-Snow)*(1-Rock))*Extra; return w>=Limit?w:0;"),
                        {{TEXT("Grass"),Masks[I]},{TEXT("Shore"),Shore},{TEXT("Snow"),Snow},{TEXT("Rock"),Rock},
                         {TEXT("Extra"),ExtraRemaining},{TEXT("Limit"),Limit}});
                }
                else if (I==AlpineSlot && AlpineGrass)
                    Weight=Math(TEXT("float w=saturate(Band*(1-Snow)*(1-Shore)*Patch*Extra); return w>=Limit?w:0;"),
                        {{TEXT("Band"),AlpineMask},{TEXT("Snow"),Snow},{TEXT("Shore"),Shore},{TEXT("Patch"),AlpineGrass},
                         {TEXT("Extra"),ExtraRemaining},{TEXT("Limit"),Limit}});
                else if (AlpineSurface && I>0 && A.Layers[I-1].ReferenceMask==ETerrainReferenceMask::Rock)
                    Weight=Math(TEXT("float w=saturate(Mask*Remain*(1-Band*(1-Snow))); return w>=Limit?w:0;"),
                        {{TEXT("Mask"),Masks[I]},{TEXT("Remain"),Remaining},{TEXT("Band"),AlpineMask},{TEXT("Snow"),Snow},{TEXT("Limit"),Limit}});
                else Weight=Math(TEXT("float w=saturate(Mask*Remain); return w>=Limit?w:0;"),
                    {{TEXT("Mask"),Masks[I]},{TEXT("Remain"),Remaining},{TEXT("Limit"),Limit}});
                Grass.Input.Connect(0,Weight);
            }
            if (I>WeightedCount)
            {
                Remaining=Math(TEXT("return Remain*(1-Mask);"),{{TEXT("Remain"),Remaining},{TEXT("Mask"),Masks[I]}});
                const auto Role=A.Layers[I-1].ReferenceMask;
                if (A.ReferenceParameters && Role!=ETerrainReferenceMask::Snow && Role!=ETerrainReferenceMask::Shore && Role!=ETerrainReferenceMask::Rock)
                    ExtraRemaining=Math(TEXT("return R*(1-W);"),{{TEXT("R"),ExtraRemaining},{TEXT("W"),Masks[I]}});
            }
        }
    }
};

/** 序列化影响节点拓扑或采样器类型的字段。 */
void AppendKey(FString& Key, const FTerrainSurface& S)
{
    Key+=FString::Printf(TEXT("|%d:%s:%s"),S.bEnabled,*GetPathNameSafe(S.SurfaceFunction),*GetPathNameSafe(S.Grass));
    for (UTexture2D* T : {S.ColorMap.Get(),S.NormalMap.Get(),S.MetalMap.Get(),S.RoughMap.Get()})
        Key+=T ? FString::Printf(TEXT("/%d:%d:%d"),int32(T->CompressionSettings),int32(T->SRGB),int32(T->VirtualTextureStreaming)) : TEXT("/-");
}

/** 写入本层的可变参数，保留材质函数自己的参数。 */
void SetSurface(UTerrainSurfaceMaterial& A, int32 I, const FTerrainSurface& S)
{
    if (!S.bEnabled) return;
    if (S.Grass) A.SetScalarParameterValueEditorOnly(Param(I,TEXT("草阈值")),S.GrassThreshold);
    if (S.SurfaceFunction) return;
    A.SetScalarParameterValueEditorOnly(Param(I,TEXT("平铺")),S.TileMeters);
    if (S.ColorMap) A.SetTextureParameterValueEditorOnly(Param(I,TEXT("颜色图")),S.ColorMap);
    else A.SetVectorParameterValueEditorOnly(Param(I,TEXT("颜色")),S.Color);
    if (S.NormalMap) A.SetTextureParameterValueEditorOnly(Param(I,TEXT("法线图")),S.NormalMap);
    else
    {
        const FVector N=S.Normal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
        A.SetVectorParameterValueEditorOnly(Param(I,TEXT("法线")),FLinearColor(N.X,N.Y,N.Z));
    }
    if (S.MetalMap) A.SetTextureParameterValueEditorOnly(Param(I,TEXT("金属图")),S.MetalMap);
    else A.SetScalarParameterValueEditorOnly(Param(I,TEXT("金属")),S.Metal);
    if (S.RoughMap) A.SetTextureParameterValueEditorOnly(Param(I,TEXT("粗糙图")),S.RoughMap);
    else A.SetScalarParameterValueEditorOnly(Param(I,TEXT("粗糙")),S.Rough);
}
}

bool UTerrainSurfaceEditing::Rebuild(UTerrainSurfaceMaterial* A)
{
    if (!A) return false;
    if (A->bGroupedLayers && !A->CheckLayerSettings().IsEmpty()) return false;
    const TArray<FConfiguredLayer> Grouped=A->bGroupedLayers ? GatherLayers(*A) : TArray<FConfiguredLayer>();
    FString Key=TEXT("2|")+GetPathNameSafe(A->ReferenceParameters);
    AppendKey(Key,A->Base);
    int32 GrassCount=A->Base.bEnabled && A->Base.Grass ? 1 : 0;
    for (const auto& L:A->Layers)
    {
        AppendKey(Key,L);
        Key+=FString::Printf(TEXT("|%d:%s:%d"),int32(L.Rule),*L.PaintName.ToString(),L.bReferenceSlope);
        Key+=FString::Printf(TEXT(":%d:%d"),int32(L.ReferenceMask),L.bOverrideReferenceValues);
        GrassCount+=L.bEnabled && L.Grass ? 1 : 0;
    }
    if (A->bGroupedLayers)
    {
        Key=TEXT("三组3|")+A->BasePaintLayer.ToString();
        for (const auto& L : Grouped)
        {
            AppendKey(Key,L.SurfaceData());
            if (L.Source->bUseDistantGrass)
            {
                const UTexture2D* T=L.Source->DistantGrassMap;
                Key+=FString::Printf(TEXT("|远草:%d:%d:%d"),int32(T->CompressionSettings),int32(T->SRGB),int32(T->VirtualTextureStreaming));
            }
            Key+=FString::Printf(TEXT("|%d:%s"),int32(L.Rule),*L.Source->Name.ToString());
            for (ULandscapeGrassType* G : L.Source->GrassTypes) Key+=TEXT("|草:")+GetPathNameSafe(G);
        }
        GrassCount=0; // 新配置已按去重后的地形草类型校验。
    }
    if (GrassCount>UMaterialExpressionLandscapeGrassOutput::MaxGrassTypes)
    {
        UE_LOG(LogTemp,Error,TEXT("地形材质最多支持 32 个草输出。"));
        return false;
    }
    A->Modify();
    UMaterial* Parent=Cast<UMaterial>(A->Parent);
    if (!Parent || Parent->GetOuter()!=A)
    {
        Parent=NewObject<UMaterial>(A,TEXT("GeneratedSurface"),RF_Public|RF_Transactional);
        A->GraphKey.Empty();
    }
    const bool bGraphChanged=A->GraphKey!=Key;
    if (bGraphChanged)
    {
        Parent->Modify();
        Parent->PreEditChange(nullptr);
        UMaterialEditingLibrary::DeleteAllMaterialExpressions(Parent);
        Parent->bUseMaterialAttributes=true;
        FSurfaceGraph Graph{Parent};
        if (A->bGroupedLayers) Graph.BuildGrouped(*A,Grouped);
        else Graph.Build(*A);
        Parent->PostEditChange();
        // 拓扑变化时保留地表函数的外观调值，槽位参数由下方重新写入。
        const auto OldScalars=A->ScalarParameterValues;
        const auto OldVectors=A->VectorParameterValues;
        A->SetParentEditorOnly(Parent);
        A->ClearParameterValuesEditorOnly();
        for (const auto& Entry:OldScalars)
        {
            float DefaultValue;
            if (!Entry.ParameterInfo.Name.ToString().StartsWith(TEXT("地表_")) &&
                Parent->GetScalarParameterValue(Entry.ParameterInfo,DefaultValue))
                A->SetScalarParameterValueEditorOnly(Entry.ParameterInfo,Entry.ParameterValue);
        }
        for (const auto& Entry:OldVectors)
        {
            FLinearColor DefaultValue;
            if (!Entry.ParameterInfo.Name.ToString().StartsWith(TEXT("地表_")) &&
                Parent->GetVectorParameterValue(Entry.ParameterInfo,DefaultValue))
                A->SetVectorParameterValueEditorOnly(Entry.ParameterInfo,Entry.ParameterValue);
        }
        A->GraphKey=Key;
    }
    A->SetVectorParameterValueEditorOnly(Param(-1,TEXT("兜底")),A->Fallback);
    for (int32 I=0; I<Grouped.Num(); ++I)
    {
        const auto& L=Grouped[I];
        SetSurface(*A,I,L.SurfaceData());
        if (L.Source->bUseDistantGrass)
        {
            A->SetTextureParameterValueEditorOnly(Param(I,TEXT("远草图")),L.Source->DistantGrassMap);
            A->SetScalarParameterValueEditorOnly(Param(I,TEXT("远草平铺")),L.Source->DistantGrassTileMeters);
            A->SetScalarParameterValueEditorOnly(Param(I,TEXT("远草起点")),L.Source->DistantGrassFadeMeters.Min);
            A->SetScalarParameterValueEditorOnly(Param(I,TEXT("远草终点")),L.Source->DistantGrassFadeMeters.Max);
        }
        if (L.Rule==ETerrainCoverage::Paint) continue;
        A->SetScalarParameterValueEditorOnly(Param(I,TEXT("下限")),L.Range.Min);
        A->SetScalarParameterValueEditorOnly(Param(I,TEXT("上限")),L.Range.Max);
        A->SetScalarParameterValueEditorOnly(Param(I,TEXT("下界过渡")),L.LowerWidth);
        A->SetScalarParameterValueEditorOnly(Param(I,TEXT("上界过渡")),L.UpperWidth);
    }
    if (!A->bGroupedLayers) SetSurface(*A,0,A->Base);
    for (int32 I=0; !A->bGroupedLayers && I<A->Layers.Num(); ++I)
    {
        const auto& L=A->Layers[I];
        SetSurface(*A,I+1,L);
        if (!L.bEnabled || L.Rule==ETerrainCoverage::Paint) continue;
        A->SetScalarParameterValueEditorOnly(Param(I+1,TEXT("开始")),L.Start);
        A->SetScalarParameterValueEditorOnly(Param(I+1,TEXT("结束")),L.End);
        if (L.Rule==ETerrainCoverage::Slope && L.bReferenceSlope)
        {
            A->SetScalarParameterValueEditorOnly(Param(I+1,TEXT("偏移")),L.SlopeOffset);
            A->SetScalarParameterValueEditorOnly(Param(I+1,TEXT("系数")),L.SlopeFactor);
            A->SetScalarParameterValueEditorOnly(Param(I+1,TEXT("指数")),L.SlopePower);
        }
    }
    A->PostEditChange();
    // 在实例参数就位后同步母材质与依赖实例的草图着色器，再通知地形重新导出权重。
    if (bGraphChanged)
    {
        const auto Errors=UMaterialEditingLibrary::RecompileMaterial(Parent);
        if (!Errors.IsEmpty())
        {
            A->GraphKey.Empty();
            UE_LOG(LogTemp,Error,TEXT("地表草图材质编译失败：%s"),*FString::Join(Errors,TEXT("\n")));
            return false;
        }
    }
    A->MarkPackageDirty();
    RefreshSurfaceLandscapes(A);
    return true;
}
