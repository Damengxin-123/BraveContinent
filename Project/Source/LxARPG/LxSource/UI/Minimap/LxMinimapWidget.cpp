#include "LxMinimapWidget.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxQuestStaticDataModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LxMinimapMapData.h"
#include "LxMinimapSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

/** 小地图绘图助手，界面位置及尺寸始终读取子类蓝图的底图控件。 */
namespace LxMinimapPaint
{
    /** 在局部坐标中顺时针旋转图形，使上方对应零度。 */
    FVector2D Rotate(FVector2D Point, float Degrees)
    {
        const double Angle = FMath::DegreesToRadians(Degrees);
        return FVector2D(Point.X * FMath::Cos(Angle) - Point.Y * FMath::Sin(Angle),
            Point.X * FMath::Sin(Angle) + Point.Y * FMath::Cos(Angle));
    }

    /** 绘制凸多边形；用于圆框背景、标记及箭头，不创建额外图标控件。 */
    void Polygon(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
        const TArray<FVector2D>& Points, FLinearColor Color)
    {
        if (Points.Num() < 3) return;
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        for (FVector2D Point : Points)
        {
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
                FVector2f(Point), FVector2f(0.5f, 0.5f), Color.ToFColor(true)));
        }
        for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
        {
            Indices.Add(0); Indices.Add(Index); Indices.Add(Index + 1);
        }
        const FSlateBrush* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(Elements, Layer, FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Brush),
            Vertices, Indices, nullptr, 0, 0);
    }

    /** 绘制朝向明确的三角箭头，外轮廓在浅色底图上仍然清晰。 */
    void Arrow(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
        FVector2D Center, float Degrees, float Size, FLinearColor Color, FLinearColor Tint)
    {
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            const double Scale = Size + (Pass == 0 ? 1.75 : 0.0);
            TArray<FVector2D> Points;
            for (FVector2D Point : {FVector2D(0, -1), FVector2D(0.65, 0.70), FVector2D(-0.65, 0.70)})
                Points.Add(Center + Rotate(Point * Scale, Degrees));
            Polygon(Elements, Layer + Pass, Geometry, Points,
                (Pass == 0 ? FLinearColor(0.035f, 0.055f, 0.065f, 1) : Color) * Tint);
        }
    }
}

void ULxMinimapWidget::NativeConstruct()
{
    Super::NativeConstruct();
    InitializeMinimapControls();
    SetViewRadiusMeters(ViewRadiusMeters);
}

void ULxMinimapWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (IsDesignTime())
    {
        InitializeMinimapControls();
        if (!bHasPlayerLocation)
            if (const ULxMinimapMapData* Map = GetEffectiveMapData())
                RefreshForLocation(FVector(Map->WorldCenterMeters.X, Map->WorldCenterMeters.Y, 0), Map->NorthYawDegrees);
    }
}

void ULxMinimapWidget::InitializeMinimapControls()
{
    MapImage = Cast<UImage>(GetWidgetFromName(TEXT("底图")));
    MapNameText = Cast<UTextBlock>(GetWidgetFromName(TEXT("区域名称")));
    RangeText = Cast<UTextBlock>(GetWidgetFromName(TEXT("显示范围")));
    ZoomInButton = Cast<UButton>(GetWidgetFromName(TEXT("放大")));
    ZoomOutButton = Cast<UButton>(GetWidgetFromName(TEXT("缩小")));
    if (MapImage && MapMaterial && !MapMID)
    {
        MapMID = UMaterialInstanceDynamic::Create(MapMaterial, this);
        MapImage->SetBrushFromMaterial(MapMID);
    }
    if (ZoomInButton) ZoomInButton->OnClicked.AddUniqueDynamic(this, &ULxMinimapWidget::ZoomIn);
    if (ZoomOutButton) ZoomOutButton->OnClicked.AddUniqueDynamic(this, &ULxMinimapWidget::ZoomOut);
}

void ULxMinimapWidget::NativeDestruct()
{
    if (ZoomInButton) ZoomInButton->OnClicked.RemoveDynamic(this, &ULxMinimapWidget::ZoomIn);
    if (ZoomOutButton) ZoomOutButton->OnClicked.RemoveDynamic(this, &ULxMinimapWidget::ZoomOut);
    VisibleMarkers.Reset();
    MapMID = nullptr;
    DisplayedTexture = nullptr;
    bHasPlayerLocation = false;
    Super::NativeDestruct();
}

void ULxMinimapWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* Component)
{
    Super::UpdateUIComponents(Component);
    RefreshMinimap();
}

void ULxMinimapWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (IsVisible() && !IsDesignTime()) RefreshMinimap();
}

ULxMinimapMapData* ULxMinimapWidget::GetEffectiveMapData() const
{
    const ULxMinimapSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<ULxMinimapSubsystem>() : nullptr;
    return Subsystem && Subsystem->GetMapData() ? Subsystem->GetMapData() : DefaultMapData.Get();
}

void ULxMinimapWidget::SetDefaultMapData(ULxMinimapMapData* MapData)
{
    DefaultMapData = MapData;
    RefreshMinimap();
}

void ULxMinimapWidget::SetViewRadiusMeters(float RadiusMeters)
{
    if (!FMath::IsFinite(RadiusMeters)) return;
    const float Minimum = FMath::IsFinite(MinRadiusMeters) ? FMath::Max(1.0f, MinRadiusMeters) : 25.0f;
    const float Maximum = FMath::IsFinite(MaxRadiusMeters) ? FMath::Max(Minimum, MaxRadiusMeters) : Minimum;
    ViewRadiusMeters = FMath::RoundToFloat(FMath::Clamp(RadiusMeters, Minimum, Maximum) * 100.0f) / 100.0f;
    if (ZoomInButton) ZoomInButton->SetIsEnabled(ViewRadiusMeters > Minimum + 0.005f);
    if (ZoomOutButton) ZoomOutButton->SetIsEnabled(ViewRadiusMeters < Maximum - 0.005f);
    RefreshMinimap();
    OnMinimapZoomChanged(ViewRadiusMeters);
}

void ULxMinimapWidget::ZoomIn()
{
    SetViewRadiusMeters(ViewRadiusMeters / FMath::Max(1.01f, ZoomFactor));
}

void ULxMinimapWidget::ZoomOut()
{
    SetViewRadiusMeters(ViewRadiusMeters * FMath::Max(1.01f, ZoomFactor));
}

void ULxMinimapWidget::RefreshMinimap()
{
    const AActor* Observer = GetOwningPlayerPawn();
    // 没有控制器的独立预览允许使用传入角色；控制器暂时无Pawn时清除旧位置。
    if (!GetOwningPlayer() && CharacterTransaction) Observer = CharacterTransaction->GetOwner();
    if (IsValid(Observer))
    {
        RefreshForLocation(Observer->GetActorLocation() / 100.0, Observer->GetActorRotation().Yaw);
    }
    else
    {
        bHasPlayerLocation = false;
        VisibleMarkers.Reset();
        if (MapImage) MapImage->SetRenderOpacity(0.0f);
        if (MapNameText) MapNameText->SetText(FText::FromString(TEXT("等待玩家")));
    }
}

bool ULxMinimapWidget::ShouldShowMarker(const FLxMinimapMarker& Marker) const
{
    if (!Marker.bVisible || Marker.LocationMeters.ContainsNaN()) return false;
    if (!Marker.bFilterByQuestState) return true;
    if (!CharacterTransaction || !Marker.QuestSeriesId.IsValid() || !Marker.QuestId.IsValid()) return false;
    if (ULxQuestStaticDataModule::IsSeriesDetached(CharacterTransaction->GetWorld(), Marker.QuestSeriesId)) return false;
    return CharacterTransaction->GetQuestState(Marker.QuestSeriesId, Marker.QuestId) == Marker.RequiredQuestState
        && (!Marker.bRequireAvailableQuest
            || CharacterTransaction->CanAcceptQuest(Marker.QuestSeriesId, Marker.QuestId));
}

FLxMinimapMarkerView ULxMinimapWidget::ProjectMarker(const FLxMinimapMarker& Marker,
    FVector PlayerLocationMeters, float RadiusMeters, float NorthYawDegrees)
{
    FLxMinimapMarkerView Result;
    Result.Marker = Marker;
    if (Marker.LocationMeters.ContainsNaN() || PlayerLocationMeters.ContainsNaN()
        || !FMath::IsFinite(RadiusMeters) || !FMath::IsFinite(NorthYawDegrees)) return Result;
    const FVector Delta = Marker.LocationMeters - PlayerLocationMeters;
    const double Angle = FMath::DegreesToRadians(NorthYawDegrees);
    const double North = Delta.X * FMath::Cos(Angle) + Delta.Y * FMath::Sin(Angle);
    const double East = -Delta.X * FMath::Sin(Angle) + Delta.Y * FMath::Cos(Angle);
    const FVector2D Offset(East, -North);
    const double Distance = Offset.Size();
    const double Radius = FMath::Max(0.01f, RadiusMeters);
    Result.DistanceMeters = static_cast<float>(FMath::RoundToDouble(Distance * 100.0) / 100.0);
    Result.bAtEdge = Distance > Radius;
    // 为图标和外描边保留圆周内侧空间，所有缩放档位共用该约束。
    Result.NormalizedOffset = Offset / Radius;
    if (Result.NormalizedOffset.SizeSquared() > 0.88 * 0.88) Result.NormalizedOffset = Offset.GetSafeNormal() * 0.88;
    Result.ArrowAngleDegrees = FMath::RadiansToDegrees(FMath::Atan2(East, North));
    return Result;
}

void ULxMinimapWidget::RefreshForLocation(FVector LocationMeters, float WorldYawDegrees)
{
    if (LocationMeters.ContainsNaN() || !FMath::IsFinite(WorldYawDegrees)) return;
    bHasPlayerLocation = true;
    const ULxMinimapMapData* Map = GetEffectiveMapData();
    const float NorthYaw = Map ? Map->NorthYawDegrees : 0.0f;
    PlayerHeadingDegrees = FRotator::NormalizeAxis(WorldYawDegrees - NorthYaw);
    VisibleMarkers.Reset();
    TArray<FLxMinimapMarker> Markers = Map ? Map->FixedMarkers : TArray<FLxMinimapMarker>();
    if (const ULxMinimapSubsystem* Subsystem = GetWorld() ? GetWorld()->GetSubsystem<ULxMinimapSubsystem>() : nullptr)
        Markers.Append(Subsystem->GetMarkers());
    for (const FLxMinimapMarker& Marker : Markers)
    {
        if (!ShouldShowMarker(Marker)) continue;
        FLxMinimapMarkerView View = ProjectMarker(Marker, LocationMeters, ViewRadiusMeters, NorthYaw);
        if (!View.bAtEdge || Marker.bShowEdgeArrow) VisibleMarkers.Add(MoveTemp(View));
    }
    // 任务图标绘制在地点上方，避免被同位置的固定地点盖住。
    VisibleMarkers.StableSort([](const FLxMinimapMarkerView& A, const FLxMinimapMarkerView& B)
    {
        return static_cast<uint8>(A.Marker.Type) < static_cast<uint8>(B.Marker.Type);
    });
    UpdateMapAppearance(LocationMeters);
    OnMinimapUpdated();
}

void ULxMinimapWidget::UpdateMapAppearance(FVector PlayerLocationMeters)
{
    const ULxMinimapMapData* Map = GetEffectiveMapData();
    if (MapImage) MapImage->SetRenderOpacity(Map && Map->MapTexture && MapMID ? 1.0f : 0.0f);
    if (MapMID && Map && Map->MapTexture)
    {
        if (DisplayedTexture != Map->MapTexture)
        {
            DisplayedTexture = Map->MapTexture;
            MapMID->SetTextureParameterValue(TEXT("MapTexture"), DisplayedTexture);
        }
        const FVector2D UV = Map->WorldToMapUV(FVector2D(PlayerLocationMeters.X, PlayerLocationMeters.Y));
        MapMID->SetVectorParameterValue(TEXT("CenterUV"), FLinearColor(UV.X, UV.Y, 0, 0));
        MapMID->SetVectorParameterValue(TEXT("UVSpan"), FLinearColor(
            2.0f * ViewRadiusMeters / FMath::Max(0.01, Map->WorldSizeMeters.X),
            2.0f * ViewRadiusMeters / FMath::Max(0.01, Map->WorldSizeMeters.Y), 0, 0));
    }
    if (MapNameText)
    {
        const auto* System = GetWorld() ? GetWorld()->GetSubsystem<ULxMinimapSubsystem>() : nullptr;
        FText Title = System ? System->FindFieldTitle(PlayerLocationMeters) : FText::GetEmpty();
        // 沿用试验场模板时，以实际地图补全标题，已注册的区域名称始终优先。
        if (Title.IsEmpty() && Map && Map->MapName.ToString() == TEXT("架构试验场"))
        {
            const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
            if (LevelName == TEXT("主关卡"))
                Title = PlayerLocationMeters.Size2D() < 75.00
                    ? NSLOCTEXT("Coast", "Port", "海港") : NSLOCTEXT("Coast", "Islands", "海岸群岛");
            else if (LevelName == TEXT("勇者大陆地图"))
            {
                // 白石城核心街区沿用建图时的米制范围，郊外留给具体的地区配置。
                const bool bInCity = FMath::Abs(PlayerLocationMeters.X - 290.00) < 127.00
                    && FMath::Abs(PlayerLocationMeters.Y + 2940.00) < 119.00;
                Title = bInCity ? NSLOCTEXT("BraveContinent", "WhiteStoneCity", "白石城")
                    : NSLOCTEXT("BraveContinent", "Mainland", "勇者大陆");
            }
        }
        if (Title.IsEmpty()) Title = Map ? Map->MapName : FText::FromString(TEXT("未配置地图"));
        if (!Title.EqualTo(MapNameText->GetText())) MapNameText->SetText(Title);
    }
    if (RangeText) RangeText->SetText(FText::FromString(FString::Printf(TEXT("半径 %.2f 米"), ViewRadiusMeters)));
}

FReply ULxMinimapWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
    if (MapImage)
    {
        const FGeometry& Geometry = MapImage->GetCachedGeometry();
        const FVector2D Size = Geometry.GetLocalSize();
        if ((Geometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) - Size * 0.5).Size() <= FMath::Min(Size.X, Size.Y) * 0.5)
        {
            if (InMouseEvent.GetWheelDelta() > 0) ZoomIn();
            else if (InMouseEvent.GetWheelDelta() < 0) ZoomOut();
            return FReply::Handled();
        }
    }
    return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
}

int32 ULxMinimapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    if (!MapImage || !FSlateApplication::IsInitialized()) return BaseLayer;
    const FGeometry& Geometry = MapImage->GetCachedGeometry();
    const FVector2D Size = Geometry.GetLocalSize();
    const FVector2D Center = Size * 0.5;
    const float MapRadius = FMath::Min(Size.X, Size.Y) * 0.5f;
    const float Radius = MapRadius - 2.0f;
    if (Radius < 1.0f) return BaseLayer;
    const FLinearColor Tint = InWidgetStyle.GetColorAndOpacityTint();
    TArray<FVector2D> Circle;
    for (int32 Index = 0; Index <= 96; ++Index)
    {
        const double Angle = Index * 2.0 * PI / 96.0;
        Circle.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
    }
    if (!bHasPlayerLocation || !MapMID || !DisplayedTexture)
        LxMinimapPaint::Polygon(OutDrawElements, BaseLayer + 1, Geometry, Circle, FLinearColor(0.06f, 0.10f, 0.12f, 0.95f) * Tint);
    FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer + 2, Geometry.ToPaintGeometry(), Circle,
        ESlateDrawEffect::None, BorderColor * Tint, true, 2.0f);
    if (!bHasPlayerLocation) return BaseLayer + 2;
    int32 MarkerLayer = BaseLayer + 3;
    for (const FLxMinimapMarkerView& View : VisibleMarkers)
    {
        const FVector2D Position = Center + View.NormalizedOffset * MapRadius;
        const FLinearColor Color = View.Marker.Type == ELxMinimapMarkerType::QuestTarget
            ? FLinearColor(1.0f, 0.64f, 0.06f, 1) : FLinearColor(0.77f, 0.95f, 1.0f, 1);
        if (View.bAtEdge)
            LxMinimapPaint::Arrow(OutDrawElements, MarkerLayer, Geometry, Position, View.ArrowAngleDegrees, 7.0f, Color, Tint);
        else if (View.Marker.Icon)
        {
            FSlateBrush Brush;
            Brush.SetResourceObject(View.Marker.Icon);
            Brush.ImageSize = FVector2D(14, 14);
            FSlateDrawElement::MakeBox(OutDrawElements, MarkerLayer, Geometry.ToPaintGeometry(FVector2D(14, 14),
                FSlateLayoutTransform(Position - FVector2D(7, 7))), &Brush, ESlateDrawEffect::None, Tint);
        }
        else
        {
            TArray<FVector2D> Points;
            for (FVector2D Point : {FVector2D(0, -6), FVector2D(5, 0), FVector2D(0, 6), FVector2D(-5, 0)}) Points.Add(Position + Point);
            LxMinimapPaint::Polygon(OutDrawElements, MarkerLayer, Geometry, Points, Color * Tint);
        }
        MarkerLayer += 2;
    }
    LxMinimapPaint::Arrow(OutDrawElements, MarkerLayer, Geometry, Center, PlayerHeadingDegrees, 9.0f,
        FLinearColor(0.10f, 0.78f, 1.0f, 1), Tint);
    return MarkerLayer + 1;
}
