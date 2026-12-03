#pragma once
#include "ComponentVisualizer.h"
#include "Containers/Ticker.h"
#include "Misc/Change.h"
#include "ScopedTransaction.h"

/** 折线道路红色中心线与三轴控制点编辑器。 */
class FLxPolylineRoadVisualizer final : public FComponentVisualizer
{
public:
 /** 模块卸载时移除视口跟踪。 */
 virtual ~FLxPolylineRoadVisualizer() override;
 /** 绘制始终可见的红线及红点。 */
 virtual void DrawVisualization(const UActorComponent* Component,const FSceneView* View,FPrimitiveDrawInterface* PDI) override;
 /** 点击控制点进入平移编辑。 */
 virtual bool VisProxyHandleClick(FEditorViewportClient* Client,HComponentVisProxy* Proxy,const FViewportClick& Click) override;
 /** 编辑控制点时按住 Shift 点击地面，沿当前道路末端连续铺设。 */
 virtual bool HandleModifiedClick(FEditorViewportClient* Client,HHitProxy* Proxy,const FViewportClick& Click) override;
 /** 手柄是逻辑组件；保持道路 Actor 选中，避免组件选择让关卡移动工具失去变换目标。 */
 virtual bool ShouldAutoSelectElementOnHandleClick() const override { return false; }
 /** 选择有效控制点，供编辑器和简单验证共用。 */
 bool SelectPoint(const UActorComponent* Component,int32 Index);
 /** 返回选中点的世界位置。 */
 virtual bool GetWidgetLocation(const FEditorViewportClient* Client,FVector& Location) const override;
 /** 应用三轴位移，以米保留两位小数。 */
 virtual bool HandleInputDelta(FEditorViewportClient* Client,FViewport* Viewport,FVector& Translation,FRotator& Rotation,FVector& Scale) override;
 /** 一个完整拖动建立一个撤销事务。 */
 virtual void TrackingStarted(FEditorViewportClient* Client) override;
 /** 完成拖动后提交构造及最后一次预览。 */
 virtual void TrackingStopped(FEditorViewportClient* Client,bool bMoved) override;
 /** 清理选择和事务。 */
 virtual void EndEditing() override;
 /** 返回稳定路径对应的组件，支持蓝图重建。 */
 virtual UActorComponent* GetEditedComponent() const override;
private:
 /** 在活动视口中把鼠标投射到地面，更新待铺路段。 */
 bool TickPlacement(float DeltaSeconds);
 /** 完成连续铺设或移除游标预览。 */
 void FinishPlacement();
 /** 注册到编辑器帧循环的鼠标跟踪句柄。 */
 FTSTicker::FDelegateHandle PlacementTicker;
 /** 已确认但尚待统一求解路口的新增点。 */
 bool bPlacementDirty=false;
 /** 缓存上次游标落点，静止时复用路面。 */
 TOptional<FVector> HoverMeters;
 /** 不保存可能因蓝图构造失效的裸组件指针。 */
 FComponentPropertyPath Edited;
 /** 当前点下标。 */
 int32 PointIndex=INDEX_NONE;
 /** 一次拖动的事务。 */
 TUniquePtr<FScopedTransaction> Transaction;
 /** 保留亚厘米输入，避免小位移被每次量化吞掉。 */
 FVector Accumulated=FVector::ZeroVector;
 /** 记录尚未提交贴地求解的手柄拖动，切换选择时也需提交。 */
 bool bTerrainDragPending=false;
 /** 拖动前的位置，用于识别回到起点的操作。 */
 FVector InitialPosition=FVector::ZeroVector;
 /** 单点事务的初始设计输入。 */
 TUniquePtr<FChange> TerrainChange;
 /** 恢复本次手柄预览临时关闭的碰撞。 */
 bool bRestoreDragCollision=false;
};
