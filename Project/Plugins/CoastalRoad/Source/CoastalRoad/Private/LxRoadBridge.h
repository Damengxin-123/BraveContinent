#pragma once
#include "CoreMinimal.h"

class ALxPolylineRoadActor;
class UWaterBodyRiverComponent;

namespace LxRoadBridge
{
 /** 沿道路全幅查找有两岸支撑的桥跨；保留手工标高，仅对桥内自动贴地点插值。 */
 TArray<FIntPoint> FindSpans(const ALxPolylineRoadActor& Road,TArray<FVector>& Path,
  const TArray<bool>& Designed,const TArray<UWaterBodyRiverComponent*>& Rivers,
  TFunctionRef<double(const FVector2D&)> GroundAt);
}
