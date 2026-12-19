#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxFrameRateWidget.generated.h"

/** 单个真实时间采样点，仅存在于当前界面实例中。 */
struct FLxFrameRateSample
{
    /** 从本次监测开始经过的真实秒数。 */
    double TimeSeconds = 0.00;
    /** 该时刻的引擎平滑帧率。 */
    float FramesPerSecond = 0.00f;
};

/** 最近三十秒的帧率监测；蓝图子类负责背景、文字和曲线区域布局。 */
UCLASS(BlueprintType, Blueprintable, meta=(DisplayName="帧率监测界面"), HideCategories=(Input, Navigation))
class LXARPG_API ULxFrameRateWidget : public ULxScreenWidget
{
    GENERATED_BODY()

public:
    /** 清空历史并重新开始计时，不改变蓝图布局。 */
    UFUNCTION(BlueprintCallable, Category="性能|帧率", meta=(DisplayName="重置帧率记录"))
    void ResetFrameRateHistory();

    /** 获取当前显示的平滑帧率。 */
    UFUNCTION(BlueprintPure, Category="性能|帧率", meta=(DisplayName="获取当前帧率"))
    float GetCurrentFrameRate() const { return CurrentFrameRate; }

    /** 获取当前三十秒窗口内的采样最高帧率。 */
    UFUNCTION(BlueprintPure, Category="性能|帧率", meta=(DisplayName="获取最近三十秒最高帧率"))
    float GetPeakFrameRate() const { return PeakFrameRate; }

    /** 写入有序的真实时间样本，供运行时采集与编辑器验证共用。 */
    void RecordSample(double TimeSeconds, float FramesPerSecond);

    /** 只读访问当前历史，用于简单验证过期数据清理。 */
    const TArray<FLxFrameRateSample>& GetSamples() const { return Samples; }

    /** 坐标文字字体由蓝图设置，支持项目中文字体。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="性能|外观", meta=(DisplayName="坐标字体"))
    FSlateFontInfo AxisFont;

    /** 曲线默认使用清晰的海蓝色。 */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="性能|外观", meta=(DisplayName="曲线颜色"))
    FLinearColor LineColor = FLinearColor(0.02f, 0.32f, 0.58f, 1.00f);

    /** 专用性能演示界面可独立于全局显示偏好启用监测。 */
    UPROPERTY(EditDefaultsOnly, Category="性能|帧率", meta=(DisplayName="始终显示帧率"))
    bool bAlwaysShowFrameRate = false;

protected:
    /** 实例进入视口时初始化真实计时，重新进入游戏不沿用旧数据。 */
    virtual void NativeConstruct() override;

    /** 移除界面时解除全局偏好订阅。 */
    virtual void NativeDestruct() override;

    /** 根据真实时钟每零点一秒采样，暂停或慢动作不改变时间轴速度。 */
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    /** 在蓝图中名为曲线区域的控件范围内绘制坐标、刻度和折线。 */
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
        const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

    /** 蓝图可在数据更新时补充表现，不承担采样逻辑。 */
    UFUNCTION(BlueprintImplementableEvent, Category="性能|帧率", meta=(DisplayName="帧率数据更新"))
    void OnFrameRateUpdated(float CurrentFPS, float PeakFPS);

private:
    /** 应用显示开关；折叠后 Slate 停止 Tick，重新开启清空旧记录。 */
    void ApplyFrameRateDisplay(bool bEnabled);

    /** 防止关闭时手动采样或延迟调用继续执行统计。 */
    bool bMonitoringEnabled = true;

    /** 更新蓝图中的当前帧率和窗口最高值文字。 */
    void RefreshLabels();

    /** 当前窗口的采样数组，正常十赫兹采样时不超过三百零一个点。 */
    TArray<FLxFrameRateSample> Samples;
    /** 真实时钟起点，仅供本实例使用。 */
    double StartTimeSeconds = 0.00;
    /** 最近一次采样的相对时间，也是曲线右端时间。 */
    double LatestTimeSeconds = 0.00;
    /** 当前显示的帧率，不序列化进蓝图。 */
    float CurrentFrameRate = 0.00f;
    /** 最近三十秒最高帧率，旧峰值过期后自动下降。 */
    float PeakFrameRate = 0.00f;
};
