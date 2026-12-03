#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LxMinimapTypes.h"
#include "LxMinimapMapData.generated.h"

/** 预生成底图与世界坐标的对应配置；贴图上方为配置的北方。 */
UCLASS(BlueprintType, meta=(DisplayName="小地图配置", Category="HUD|小地图"))
class LXARPG_API ULxMinimapMapData : public UDataAsset
{
    GENERATED_BODY()

public:
    /** 地图区域名称。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="区域名称"))
    FText MapName;

    /** 已烘焙或手绘的俯视底图，运行时只采样此纹理。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="预生成底图"))
    TObjectPtr<UTexture2D> MapTexture = nullptr;

    /** 底图中心的世界平面坐标，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="世界中心（米）", Units="m", Delta="0.01"))
    FVector2D WorldCenterMeters = FVector2D::ZeroVector;

    /** 底图宽和高覆盖的实际范围，分别对应东西及南北方向，单位米。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="底图覆盖范围（米）", Units="m", Delta="0.01", ClampMin="0.01"))
    FVector2D WorldSizeMeters = FVector2D(1000.00, 1000.00);

    /** 北方向相对世界正X轴的角度；世界正Y默认在地图右方。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="北方向角", Units="deg"))
    float NorthYawDegrees = 0.0f;

    /** 不依赖场景对象加载的固定地点与任务目的地。 */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="HUD|小地图", meta=(DisplayName="固定标记", TitleProperty="Label"))
    TArray<FLxMinimapMarker> FixedMarkers;

    /** 将米制世界坐标投影为底图UV；超出底图时保留超界值。 */
    UFUNCTION(BlueprintPure, Category="HUD|小地图", meta=(DisplayName="世界位置转底图坐标"))
    FVector2D WorldToMapUV(FVector2D WorldLocationMeters) const;
};
