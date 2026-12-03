#pragma once
#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LxOceanSurfaceSample.h"
#include "LxWaterSurfaceProvider.generated.h"

/** 水面查询接口，仅描述物理表面，不生成任何网格。 */
UINTERFACE(BlueprintType, meta=(DisplayName="水面查询接口"))
class LXARPG_API ULxWaterSurfaceProvider : public UInterface
{
    GENERATED_BODY()
};

/** 供技能碰撞和浮力共同查询水面位置。 */
class LXARPG_API ILxWaterSurfaceProvider
{
    GENERATED_BODY()
public:
    /** 使用米制世界坐标查询水面；范围外返回失败。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="水体|采样", meta=(DisplayName="采样水面（米）"))
    bool SampleSurfaceMeters(const FVector& WorldPositionMeters, FLxOceanSurfaceSample& OutSample) const;
};

namespace LxWaterSurface
{
    /** 判断水体是否提供可查询的游戏水面。 */
    bool Supports(const AActor* Actor);
    /** 按米制坐标读取自定义水面或官方水体的局部波面。 */
    bool Sample(AActor* Actor, const FVector& PositionMeters, FLxOceanSurfaceSample& OutSample);
}
