#pragma once
#include "CoreMinimal.h"
#include "LxPolylineRoadActor.h"
#include "LxPolylineSeawallActor.generated.h"

/** 复用折线道路中心线、路口与红色手柄的连续非对称石海堤。 */
UCLASS(BlueprintType, Blueprintable, HideCategories=(Replication,Networking,Input,Actor,LOD,HLOD),
 meta=(DisplayName="折线海堤", LxAssemblyGenerator="true", LxGeneratorVersion="1", LxPolylineHandles="PointsMeters"))
class LXARPG_API ALxPolylineSeawallActor : public ALxPolylineRoadActor
{
 GENERATED_BODY()
public:
 /** 创建独立堤身缓存，顶部仍是参与现有路网的折线道路。 */
 ALxPolylineSeawallActor();
 /** 控制线表示路面，堤身从路基底面向下延伸。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|尺寸", meta=(DisplayName="海堤高度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.30", ClampMax="50.00"))
 float WallHeight=5.00f;
 /** 海侧相对水平面的坡角。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|尺寸", meta=(DisplayName="海侧坡角", Units="deg", ClampMin="20.00", ClampMax="85.00", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float SeaSlopeAngle=45.00f;
 /** 陆侧相对垂直方向的收坡。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|尺寸", meta=(DisplayName="陆侧收坡角", Units="deg", ClampMin="0.00", ClampMax="15.00", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float LandBatterAngle=3.00f;
 /** 沿首点向末点观察，切换海侧所在方向。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|尺寸", meta=(DisplayName="左侧面海"))
 bool bSeaOnLeft=false;
 /** 面海护坡石材；纹理坐标一单位为一米，沿堤连续展开。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|材质", meta=(DisplayName="海侧护坡石材"))
 TObjectPtr<UMaterialInterface> SeaStoneMaterial;
 /** 陆侧、底面及端头石材。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|材质", meta=(DisplayName="陆侧砌石材质"))
 TObjectPtr<UMaterialInterface> LandBrickMaterial;
 /** 潮湿带从坡脚向上的高度；通过顶点色红通道供材质读取。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="折线海堤|材质", meta=(DisplayName="潮湿带高度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2", ClampMin="0.00", ClampMax="10.00"))
 float WetBandHeight=1.20f;
 /** 持久化源组件，编辑时直接复用且不烹饪碰撞。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="折线海堤|组件", meta=(DisplayName="堤身网格"))
 TObjectPtr<UProceduralMeshComponent> WallMesh;
 /** 保存、烘焙及进入游戏前完成的独立堤身静态缓存。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="折线海堤|组件", meta=(DisplayName="堤身优化网格"))
 TObjectPtr<ULxGeneratedMeshRenderComponent> WallOptimizedMesh;
 /** 折返、过短拐弯或不合法尺寸的中文提示。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="折线海堤|诊断", meta=(DisplayName="海堤生成说明"))
 FString SeawallDiagnostic;
 /** 完整中心线的水平长度，单位米。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="折线海堤|诊断", meta=(DisplayName="海堤长度", Units="m", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float GeneratedLength=0.00f;
 /** 蓝图批量修改参数后刷新道路连接与堤身预览。 */
 UFUNCTION(BlueprintCallable, CallInEditor, Category="折线海堤", meta=(DisplayName="重建折线海堤"))
 void RebuildSeawall();
 /** 统一米制两位小数并保证堤身比路基厚。 */
 virtual void NormalizeParameters() override;
protected:
 /** 共享道路采样结果，独立检查堤身输入，只更新受影响的网格。 */
 virtual void RebuildRoadFoundation(const TArray<FVector>& WorldPath) override;
private:
 /** 正式和预览输入分开比较；不包含材质或邻路参数。 */
 UPROPERTY()
 TArray<uint8> WallGeometryInputs;
};
