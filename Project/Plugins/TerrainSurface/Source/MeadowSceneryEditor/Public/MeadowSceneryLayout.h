#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MeadowSceneryLayout.generated.h"

/** 草甸预设内的一个实例，水平偏移单位为米。 */
USTRUCT(BlueprintType, meta=(DisplayName="景观局部实例"))
struct MEADOWSCENERYEDITOR_API FMeadowSceneryPoint
{
    GENERATED_BODY()
    /** 相对资产包网格目录的资产路径。 */
    UPROPERTY(BlueprintReadOnly,Category="景观",meta=(DisplayName="网格路径")) FString Mesh;
    /** 相对于景观中心的平面位置，单位为米。 */
    UPROPERTY(BlueprintReadOnly,Category="景观",meta=(DisplayName="水平偏移（米）")) FVector2D Offset=FVector2D::ZeroVector;
    /** 网格随机朝向，单位为度。 */
    UPROPERTY(BlueprintReadOnly,Category="景观",meta=(DisplayName="朝向")) float Yaw=0;
    /** 网格等比缩放倍率。 */
    UPROPERTY(BlueprintReadOnly,Category="景观",meta=(DisplayName="缩放")) float Scale=1;
};

/** 根据种子生成树林、花田、树石与菌环的局部布局。 */
UCLASS(meta=(DisplayName="草甸景观布局"))
class MEADOWSCENERYEDITOR_API UMeadowSceneryLayout : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** 生成不包含世界地形偏移的实例，便于选址后逐个贴地。 */
    UFUNCTION(BlueprintCallable,Category="景观",meta=(DisplayName="生成景观局部布局"))
    static TArray<FMeadowSceneryPoint> MakeLayout(FName Kind,int32 Seed);
};
