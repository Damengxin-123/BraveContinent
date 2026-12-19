#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxWorldMapWidget.generated.h"

class ULxMinimapMapData;

/** 使用小地图的世界投影绘制大地图，蓝图提供版式和关闭按钮。 */
UCLASS(Blueprintable, meta=(DisplayName="大地图界面"), HideCategories=("UI界面|拖动"))
class LXARPG_API ULxWorldMapWidget : public ULxUIBaseObject
{
    GENERATED_BODY()

public:
    /** 切换底图，并从全境视图开始浏览。 */
    void SetMapData(ULxMinimapMapData* InMapData);

protected:
    /** 在子蓝图中绑定关闭按钮。 */
    virtual void NativeConstruct() override;
    /** 绘制按真实比例显示的地形和同坐标系中的玩家位置。 */
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
    /** 以鼠标所指地图位置为中心缩放。 */
    virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
    /** 在地图区域开始拖动浏览。 */
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    /** 应用拖动并约束可视区域留在底图内。 */
    virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    /** 结束拖动并释放鼠标。 */
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
    /** 当前小地图所使用的地形与投影。 */
    UPROPERTY(Transient)
    TObjectPtr<ULxMinimapMapData> MapData;

    /** 界面蓝图中的大地图可用区域。 */
    UPROPERTY(Transient)
    TObjectPtr<UWidget> MapArea;

    /** 当前画面左上角的底图 UV；缩放值为 1 时显示全境。 */
    FVector2D ViewOrigin = FVector2D::ZeroVector;
    /** 相对于全境的放大倍率。 */
    double Zoom = 1.0;
    /** 鼠标放下时，用于累计拖动的上一位置。 */
    FVector2D LastDragPosition = FVector2D::ZeroVector;

    /** 取得蓝图预留范围，并居中适配底图的世界宽高比。 */
    FSlateRect GetMapRect(const FGeometry& Geometry) const;
    /** 将可视区域保持在有效的 UV 范围。 */
    void ClampView();
    /** 处理蓝图的关闭按钮。 */
    UFUNCTION()
    void CloseMap();
};
