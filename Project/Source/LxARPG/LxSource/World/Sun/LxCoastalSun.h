#pragma once

#include "CoreMinimal.h"
#include "LxSunActor.h"
#include "LxCoastalSun.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;

/** 沿用世界太阳的轨迹和时间订阅，同步港城月光、天空光和远景海雾。 */
UCLASS(Blueprintable, HideCategories=(Collision, Physics, Replication, Input, HLOD, Navigation, Cooking, Actor, Networking),
    meta=(DisplayName="海滨日月"))
class LXARPG_API ALxCoastalSun : public ALxSunActor
{
    GENERATED_BODY()
public:
    /** 按勇者大陆现有固定曝光和街区朝向设定日照基准。 */
    ALxCoastalSun();

    /** 第二盏大气方向光，沿用关卡已有光源并保留其世界分区身份。 */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="太阳|海滨环境", meta=(DisplayName="月光方向光"))
    TObjectPtr<ADirectionalLight> MoonActor;

    /** 联动已有的全局海雾，不改天气系统的局部雨雾。 */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="太阳|海滨环境", meta=(DisplayName="海雾"))
    TObjectPtr<AExponentialHeightFog> SeaFog;

    /** 月光亮度与白天分开调节，保持夜路与建筑剪影可辨。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="太阳|海滨环境", meta=(DisplayName="月光照度", ClampMin="0", Units="lx"))
    float MoonIntensity = 0.14f;

    /** 白天原有的实时天空补光强度。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="太阳|海滨环境", meta=(DisplayName="日间天光强度", ClampMin="0"))
    float DaySkyIntensity = 1.92f;

    /** 夜间保留少量天空补光，让暖色路灯成为道路的主光源。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="太阳|海滨环境", meta=(DisplayName="夜间天光强度", ClampMin="0"))
    float NightSkyIntensity = 0.52f;

protected:
    /** 给清晨和傍晚保留适量低空暖光，避免太阳高度和大气消光叠加后过早入夜。 */
    virtual float DefaultIntensityFactor(float Daylight) const override;

    /** 同一份历法时间驱动所有环境参数，支持预览、自然推进和跨天跳时。 */
    virtual void UpdateEnvironment(double Hours, float DaylightFactor) override;
};
