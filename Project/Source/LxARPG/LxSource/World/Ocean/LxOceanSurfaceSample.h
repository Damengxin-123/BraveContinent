#pragma once

#include "CoreMinimal.h"
#include "LxOceanSurfaceSample.generated.h"

/** 与海面材质同步的水面采样；长度为米，速度为米每秒。 */
USTRUCT(BlueprintType, meta=(DisplayName="海面采样"))
struct LXARPG_API FLxOceanSurfaceSample
{
    GENERATED_BODY()

    /** 当前波动水面的世界高度。 */
    UPROPERTY(BlueprintReadOnly, Category="海洋|采样", meta=(DisplayName="水面高度（米）", Units="m"))
    float HeightMeters = 0.00f;

    /** 水面高度场的单位法向量。 */
    UPROPERTY(BlueprintReadOnly, Category="海洋|采样", meta=(DisplayName="水面法线"))
    FVector Normal = FVector::UpVector;

    /** 固定水平位置的水面升降速度；不代表水平洋流。 */
    UPROPERTY(BlueprintReadOnly, Category="海洋|采样", meta=(DisplayName="水面升降速度（米每秒）", Units="m/s"))
    float VerticalSpeedMeters = 0.00f;
};
