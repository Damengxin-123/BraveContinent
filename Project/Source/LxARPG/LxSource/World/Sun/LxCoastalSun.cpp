#include "LxCoastalSun.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"

ALxCoastalSun::ALxCoastalSun()
{
    // 从东区朝负 Y 方向的海面划过，午前预览与原方向光的方位和亮度相符。
    PreviewHour = 9.25;
    SunriseAzimuth = 197.25f;
    NoonElevation = 65.f;
    NoonIntensity = 4.80f;
    HorizonColor = FLinearColor(1.f, 0.43f, 0.18f);
    DayColor = FLinearColor::FromSRGBColor(FColor(255, 232, 215));
    // 使用场景「日光色调」的曝光范围，防止夜晚被自动提亮。
    bStabilizeExposure = false;
    SunLight->SetLightSourceAngle(0.70f);
    SunLight->SetVolumetricScatteringIntensity(1.60f);
    SunLight->bCastCloudShadows = true;
    SunLight->SetForwardShadingPriority(1);
}

float ALxCoastalSun::DefaultIntensityFactor(float Daylight) const
{
    // 低角度补偿在午前平滑归零，不改变日出、日落和正午的基准照度。
    const float LowSun = FMath::Max(0.f, 1.f - Daylight / 0.75f);
    return Daylight * (1.f + 1.65f * FMath::Square(LowSun));
}

void ALxCoastalSun::UpdateEnvironment(double Hours, float DaylightFactor)
{
    if (IsTemplate() || !GetWorld() || GetNetMode() == NM_DedicatedServer) return;

    // 有符号的太阳高度在午夜连续，地平线下仍能分辨薄暮与深夜。
    const float Height = static_cast<float>(FMath::Sin((Hours - 6.0) * UE_DOUBLE_PI / 12.0));
    const float Day = FMath::SmoothStep(0.f, 0.42f, DaylightFactor);
    const float Twilight = FMath::SmoothStep(-0.25f, 0.03f, Height) * (1.f - Day);
    const float Moon = 1.f - FMath::SmoothStep(-0.08f, 0.17f, Height);

    if (IsValid(MoonActor) && MoonActor->GetWorld() == GetWorld())
    {
        if (auto* Light = Cast<UDirectionalLightComponent>(MoonActor->GetLightComponent()))
        {
            // 在日出日落前后保留少量交叠，避免两盏方向光在同一帧都变黑。
            const double Azimuth = SunriseAzimuth + (Hours - 6.0) * 15.0;
            Light->SetWorldRotation(FRotator(40.0 * Height - 16.0, Azimuth, 0.0));
            Light->SetIntensity(FMath::Max(0.f, MoonIntensity) * Moon);
        }
    }

    if (bSynchronizeSkyLight && IsValid(SkyLightActor) && SkyLightActor->GetWorld() == GetWorld())
    {
        USkyLightComponent* Sky = SkyLightActor->GetLightComponent();
        if (Sky && Sky->SourceType == SLS_CapturedScene)
        {
            // 实时捕获由基类开启；只调节补光，不逐帧要求重捕获。
            const float SkyBlend = FMath::SmoothStep(-0.18f, 0.36f, Height);
            Sky->SetIntensity(FMath::Max(0.f, FMath::Lerp(NightSkyIntensity, DaySkyIntensity, SkyBlend)));
        }
    }

    if (IsValid(SeaFog) && SeaFog->GetWorld() == GetWorld())
    {
        UExponentialHeightFogComponent* Fog = SeaFog->GetComponent();
        const FLinearColor Haze = FMath::Lerp(FLinearColor(0.012f, 0.030f, 0.085f),
            FLinearColor(0.1065f, 0.4328f, 0.974f), Day);
        const FLinearColor Forward = FMath::Lerp(FLinearColor(0.014f, 0.022f, 0.052f),
            FLinearColor(0.55f, 0.26f, 0.09f), Day);
        // 远处朝太阳一侧保留余晖，沿街冷色阴影留给暖色晶灯照亮。
        Fog->SetFogInscatteringColor(Haze + FLinearColor(0.20f, 0.105f, 0.16f, 0.f) * Twilight);
        Fog->SetDirectionalInscatteringColor(Forward + FLinearColor(0.82f, 0.28f, 0.076f, 0.f) * Twilight);
    }
}
