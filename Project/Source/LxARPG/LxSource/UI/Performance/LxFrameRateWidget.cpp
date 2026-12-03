#include "LxFrameRateWidget.h"

#include "Components/TextBlock.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreferences.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

/** 引擎每帧维护的平滑帧率，与内置帧率统计使用同一来源。 */
extern ENGINE_API float GAverageFPS;

void ULxFrameRateWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ResetFrameRateHistory();
    if (!IsDesignTime())
    {
        if (bAlwaysShowFrameRate)
        {
            ApplyFrameRateDisplay(true);
        }
        else
        {
            ULxMenuPreferences* Preferences = GetMutableDefault<ULxMenuPreferences>();
            Preferences->OnFrameRateDisplayChanged.RemoveAll(this);
            Preferences->OnFrameRateDisplayChanged.AddUObject(this, &ThisClass::ApplyFrameRateDisplay);
            ApplyFrameRateDisplay(Preferences->bShowFrameRate);
        }
    }
}

void ULxFrameRateWidget::NativeDestruct()
{
    GetMutableDefault<ULxMenuPreferences>()->OnFrameRateDisplayChanged.RemoveAll(this);
    bMonitoringEnabled = false;
    Super::NativeDestruct();
}

void ULxFrameRateWidget::ApplyFrameRateDisplay(bool bEnabled)
{
    const bool bWasEnabled = bMonitoringEnabled;
    bMonitoringEnabled = bEnabled;
    SetVisibility(bEnabled ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (bEnabled && !bWasEnabled) ResetFrameRateHistory();
}

void ULxFrameRateWidget::ResetFrameRateHistory()
{
    Samples.Reset();
    StartTimeSeconds = FPlatformTime::Seconds();
    LatestTimeSeconds = 0.00;
    CurrentFrameRate = 0.00f;
    PeakFrameRate = 0.00f;
    RefreshLabels();
}

void ULxFrameRateWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    if (IsDesignTime() || !bMonitoringEnabled || !IsVisible()) return;
    Super::NativeTick(MyGeometry, InDeltaTime);
    const double Elapsed = FPlatformTime::Seconds() - StartTimeSeconds;
    if (Elapsed - LatestTimeSeconds >= 0.10)
    {
        // 卡顿后只记录实际采到的一点，不回填虚构帧率；固定步长和时间膨胀均不参与计时。
        RecordSample(Elapsed, GAverageFPS);
    }
}

void ULxFrameRateWidget::RecordSample(double TimeSeconds, float FramesPerSecond)
{
    if (!bMonitoringEnabled) return;
    if (!FMath::IsFinite(TimeSeconds) || !FMath::IsFinite(FramesPerSecond)
        || TimeSeconds < 0.00 || FramesPerSecond < 0.00f
        || (!Samples.IsEmpty() && TimeSeconds <= LatestTimeSeconds)) return;
    LatestTimeSeconds = TimeSeconds;
    CurrentFrameRate = FramesPerSecond;
    Samples.Add({TimeSeconds, FramesPerSecond});
    const int32 FirstRetained = Samples.IndexOfByPredicate([TimeSeconds](const FLxFrameRateSample& Sample)
    {
        return Sample.TimeSeconds >= TimeSeconds - 30.00;
    });
    if (FirstRetained > 0) Samples.RemoveAt(0, FirstRetained, EAllowShrinking::No);
    PeakFrameRate = 0.00f;
    for (const FLxFrameRateSample& Sample : Samples) PeakFrameRate = FMath::Max(PeakFrameRate, Sample.FramesPerSecond);
    RefreshLabels();
    InvalidateLayoutAndVolatility();
    OnFrameRateUpdated(CurrentFrameRate, PeakFrameRate);
}

void ULxFrameRateWidget::RefreshLabels()
{
    if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("当前帧率"))))
        Text->SetText(FText::FromString(FString::Printf(TEXT("%.2f FPS"), CurrentFrameRate)));
    if (auto* Text = Cast<UTextBlock>(GetWidgetFromName(TEXT("最高帧率"))))
        Text->SetText(FText::FromString(FString::Printf(TEXT("近 30.00 秒最高  %.2f FPS"), PeakFrameRate)));
}

int32 ULxFrameRateWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
    const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    if (!bMonitoringEnabled) return LayerId;
    const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements,
        LayerId, InWidgetStyle, bParentEnabled);
    const UWidget* Area = GetWidgetFromName(TEXT("曲线区域"));
    if (!Area) return BaseLayer;
    // 曲线占位控件依照本帧绘制几何定位，独立窗口的静态子控件可能没有 Tick 几何。
    const FGeometry& Geometry = Area->GetPaintSpaceGeometry();
    const FVector2D Size = Geometry.GetLocalSize();
    if (Size.X < 160.00 || Size.Y < 80.00) return BaseLayer;
    const float Left = 54.00f, Top = 18.00f;
    const float Right = Size.X - 20.00f, Bottom = Size.Y - 30.00f;
    const float AxisMax = FMath::Max(1.00f, PeakFrameRate);
    const FLinearColor Ink(0.16f, 0.21f, 0.25f, 1.00f);
    const FLinearColor Grid(0.72f, 0.77f, 0.78f, 1.00f);
    const FSlateFontInfo Font = AxisFont.FontObject ? AxisFont : FCoreStyle::GetDefaultFontStyle("Regular", 9);

    /** 绘制局部坐标线条，继承整个界面的透明度。 */
    const auto DrawLine = [&](const TArray<FVector2D>& Points, const FLinearColor& Color, float Thickness, int32 Layer)
    {
        FSlateDrawElement::MakeLines(OutDrawElements, Layer, Geometry.ToPaintGeometry(), Points,
            ESlateDrawEffect::None, Color * InWidgetStyle.GetColorAndOpacityTint(), true, Thickness);
    };
    /** 在同一绘制层输出两位小数刻度及中文单位。 */
    const auto DrawText = [&](const FString& Value, FVector2D Position)
    {
        FSlateDrawElement::MakeText(OutDrawElements, BaseLayer + 2,
            Geometry.ToPaintGeometry(FVector2D(1.00, 1.00), FSlateLayoutTransform(Position)),
            Value, Font, ESlateDrawEffect::None, Ink * InWidgetStyle.GetColorAndOpacityTint());
    };
    for (int32 Step = 0; Step <= 4; ++Step)
    {
        const float Y = Bottom - (Bottom - Top) * Step / 4.00f;
        DrawLine({{Left, Y}, {Right, Y}}, Grid, 0.70f, BaseLayer + 1);
        DrawText(FString::Printf(TEXT("%.2f"), AxisMax * Step / 4.00f), {0.00, Y - 7.00});
    }
    for (int32 Second = 0; Second <= 30; ++Second)
    {
        const float X = Left + (Right - Left) * Second / 30.00f;
        const bool Major = Second % 5 == 0;
        if (Major) DrawLine({{X, Top}, {X, Bottom}}, Grid, 0.70f, BaseLayer + 1);
        DrawLine({{X, Bottom}, {X, Bottom + (Major ? 5.00 : 3.00)}}, Ink, 1.00f, BaseLayer + 2);
        if (Major) DrawText(FString::Printf(TEXT("%.2f"), float(Second - 30)), {X - 15.00, Bottom + 7.00});
    }
    // 右端始终代表现在，左端代表三十秒前；不足三十秒时左侧保留空白。
    DrawLine({{Left, Top - 8.00}, {Left, Bottom}, {Right + 9.00, Bottom}}, Ink, 1.30f, BaseLayer + 2);
    DrawLine({{Left - 4.00, Top - 3.00}, {Left, Top - 8.00}, {Left + 4.00, Top - 3.00}}, Ink, 1.30f, BaseLayer + 2);
    DrawLine({{Right + 4.00, Bottom - 4.00}, {Right + 9.00, Bottom}, {Right + 4.00, Bottom + 4.00}}, Ink, 1.30f, BaseLayer + 2);
    DrawText(TEXT("FPS"), {0.00, 0.00});
    DrawText(TEXT("时间（秒） · 0.00 为现在"), {Right - 156.00, 0.00});
    TArray<FVector2D> Points;
    Points.Reserve(Samples.Num());
    for (const FLxFrameRateSample& Sample : Samples)
    {
        const double Fraction = FMath::Clamp((Sample.TimeSeconds - LatestTimeSeconds + 30.00) / 30.00, 0.00, 1.00);
        Points.Add({Left + (Right - Left) * Fraction,
            Bottom - (Bottom - Top) * FMath::Clamp(Sample.FramesPerSecond / AxisMax, 0.00f, 1.00f)});
    }
    if (Points.Num() >= 2) DrawLine(Points, LineColor, 2.00f, BaseLayer + 3);
    return BaseLayer + 3;
}
