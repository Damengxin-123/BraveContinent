#pragma once
#include "CoreMinimal.h"
#include "LxRoadSidewalkSettings.generated.h"

/** 从中心线起点向终点看，两侧净宽从各自路缘石的外沿起算。 */
USTRUCT(BlueprintType, meta=(DisplayName="人行道设置"))
struct COASTALROAD_API FLxRoadSidewalkSettings
{
 GENERATED_BODY()

 /** 开启后沿道路两侧和已连接路口铺设人行道。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="人行道", meta=(DisplayName="生成人行道"))
 bool bEnabled=false;

 /** 左侧可步行铺面的净宽，零表示关闭左侧。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="人行道", meta=(DisplayName="左侧净宽（米）", EditCondition="bEnabled", EditConditionHides, ClampMin="0.00", Delta="0.01", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float LeftWidth=1.50f;

 /** 右侧可步行铺面的净宽，零表示关闭右侧。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="人行道", meta=(DisplayName="右侧净宽（米）", EditCondition="bEnabled", EditConditionHides, ClampMin="0.00", Delta="0.01", MinFractionalDigits="2", MaxFractionalDigits="2"))
 float RightWidth=1.50f;

 /** 将蓝图输入与面板数值统一量化到厘米，防止非有限值进入轮廓运算。 */
 void Normalize()
 {
  for(float* Width : {&LeftWidth,&RightWidth})
  {
   *Width=FMath::IsFinite(*Width) ? FMath::RoundToFloat(FMath::Clamp(*Width,0.f,10000.f)*100.f)/100.f : 0.f;
  }
 }

 /** 按道路方向返回对应侧的有效净宽，转换为引擎内部厘米。 */
 float WidthCm(bool bRight) const { return bEnabled ? (bRight ? RightWidth : LeftWidth)*100.f : 0.f; }
};
