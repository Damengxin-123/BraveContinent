#include "LxWorldMapWidget.h"

#include "Components/Button.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "LxMinimapMapData.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

void ULxWorldMapWidget::NativeConstruct()
{
    Super::NativeConstruct();
    MapArea = GetWidgetFromName(TEXT("地图区域"));
    if (UButton* CloseButton = Cast<UButton>(GetWidgetFromName(TEXT("关闭"))))
        CloseButton->OnClicked.AddUniqueDynamic(this, &ULxWorldMapWidget::CloseMap);
}

void ULxWorldMapWidget::CloseMap()
{
    CloseUIDisplay();
}

void ULxWorldMapWidget::SetMapData(ULxMinimapMapData* InMapData)
{
    MapData = InMapData;
    Zoom = 1.0;
    ViewOrigin = FVector2D::ZeroVector;
}

FSlateRect ULxWorldMapWidget::GetMapRect(const FGeometry& Geometry) const
{
    FVector2D TopLeft(24.0, 68.0);
    FVector2D BottomRight = Geometry.GetLocalSize() - FVector2D(24.0, 42.0);
    if (MapArea && MapArea->GetCachedGeometry().GetLocalSize().GetMin() > 0)
    {
        const FGeometry& Area = MapArea->GetCachedGeometry();
        TopLeft = Geometry.AbsoluteToLocal(Area.LocalToAbsolute(FVector2D::ZeroVector));
        BottomRight = Geometry.AbsoluteToLocal(Area.LocalToAbsolute(Area.GetLocalSize()));
    }

    const FVector2D Available = BottomRight - TopLeft;
    if (!MapData || MapData->WorldSizeMeters.GetMin() <= 0 || Available.GetMin() <= 0)
        return FSlateRect(0, 0, 0, 0);
    const FVector2D WorldSize = MapData->WorldSizeMeters;
    const FVector2D Extent = WorldSize * FMath::Min(Available.X / WorldSize.X, Available.Y / WorldSize.Y);
    const FVector2D Offset = TopLeft + (Available - Extent) * 0.5;
    return FSlateRect(Offset, Offset + Extent);
}

int32 ULxWorldMapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geometry, CullingRect, Elements, Layer, Style, bParentEnabled);
    const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
    if (!MapArea)
    {
        FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(), White,
            ESlateDrawEffect::None, FLinearColor(0.017f, 0.052f, 0.068f, 0.96f));
        const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22);
        FSlateDrawElement::MakeText(Elements, ++Layer,
            Geometry.ToPaintGeometry(FVector2f(320, 32), FSlateLayoutTransform(FVector2f(28, 22))),
            MapData ? MapData->MapName : FText::GetEmpty(), Font, ESlateDrawEffect::None,
            FLinearColor(0.92f, 0.89f, 0.76f));
    }
    const FSlateRect Rect = GetMapRect(Geometry);
    if (!MapData || !MapData->MapTexture || Rect.GetSize().GetMin() <= 0) return Layer;

    FSlateBrush Brush;
    Brush.SetResourceObject(MapData->MapTexture);
    Brush.SetUVRegion(FBox2f(FVector2f(ViewOrigin), FVector2f(ViewOrigin + FVector2D(1.0 / Zoom))));
    const FVector2f TopLeft(Rect.Left, Rect.Top);
    const FVector2f Size(Rect.GetSize());
    FSlateDrawElement::MakeBox(Elements, ++Layer,
        Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft)), &Brush);

    if (const APawn* Pawn = GetOwningPlayerPawn())
    {
        const FVector2D WorldPosition = FVector2D(Pawn->GetActorLocation()) / 100.00;
        const FVector2D View = (MapData->WorldToMapUV(WorldPosition) - ViewOrigin) * Zoom;
        if (View.X >= 0 && View.Y >= 0 && View.X <= 1 && View.Y <= 1)
        {
            const FVector2f Point = TopLeft + FVector2f(View) * Size;
            const FVector2f IconSize(11, 11);
            const FSlateLayoutTransform IconTransform(Point - IconSize * 0.5f);
            FSlateDrawElement::MakeBox(Elements, ++Layer, Geometry.ToPaintGeometry(IconSize, IconTransform),
                White, ESlateDrawEffect::None, FLinearColor(0.04f, 0.13f, 0.18f));
            FSlateDrawElement::MakeBox(Elements, ++Layer,
                Geometry.ToPaintGeometry(IconSize - FVector2f(4), FSlateLayoutTransform(Point - FVector2f(3.5f))),
                White, ESlateDrawEffect::None, FLinearColor(1.0f, 0.68f, 0.26f));
        }
    }
    return Layer;
}

void ULxWorldMapWidget::ClampView()
{
    const double MaxOrigin = 1.0 - 1.0 / Zoom;
    ViewOrigin.X = FMath::Clamp(ViewOrigin.X, 0.0, MaxOrigin);
    ViewOrigin.Y = FMath::Clamp(ViewOrigin.Y, 0.0, MaxOrigin);
}

FReply ULxWorldMapWidget::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const FSlateRect Rect = GetMapRect(Geometry);
    const FVector2D Position = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    if (Rect.GetSize().GetMin() > 0 && Rect.ContainsPoint(Position))
    {
        const FVector2D ScreenUV = (Position - FVector2D(Rect.Left, Rect.Top)) / FVector2D(Rect.GetSize());
        const double NewZoom = FMath::Clamp(Zoom * FMath::Pow(1.5, Event.GetWheelDelta()), 1.0, 20.0);
        ViewOrigin += ScreenUV * (1.0 / Zoom - 1.0 / NewZoom);
        Zoom = NewZoom;
        ClampView();
        InvalidateLayoutAndVolatility();
        return FReply::Handled();
    }
    return Super::NativeOnMouseWheel(Geometry, Event);
}

FReply ULxWorldMapWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    FReply Reply = Super::NativeOnMouseButtonDown(Geometry, Event);
    const FVector2D Position = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    if (Zoom > 1.0 && Event.GetEffectingButton() == EKeys::LeftMouseButton && GetMapRect(Geometry).ContainsPoint(Position))
    {
        LastDragPosition = Position;
        if (TSharedPtr<SWidget> CachedWidget = GetCachedWidget())
            return FReply::Handled().CaptureMouse(CachedWidget.ToSharedRef());
    }
    return Reply;
}

FReply ULxWorldMapWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const FVector2D Size(GetMapRect(Geometry).GetSize());
    if (!HasMouseCapture() || !Event.IsMouseButtonDown(EKeys::LeftMouseButton) || Size.GetMin() <= 0)
        return Super::NativeOnMouseMove(Geometry, Event);
    const FVector2D Position = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    ViewOrigin -= (Position - LastDragPosition) / (Size * Zoom);
    LastDragPosition = Position;
    ClampView();
    InvalidateLayoutAndVolatility();
    return FReply::Handled();
}

FReply ULxWorldMapWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (HasMouseCapture() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
        return FReply::Handled().ReleaseMouseCapture();
    return Super::NativeOnMouseButtonUp(Geometry, Event);
}
