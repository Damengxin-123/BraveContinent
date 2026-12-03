// Copyright Epic Games, Inc. All Rights Reserved.

#include "LxAIRouteVisualizationComponent.h"

#include "Engine/CollisionProfile.h"
#include "MeshElementCollector.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "SceneManagement.h"
#include "SceneView.h"

/** AI 路线只读线框的渲染线程代理。 */
class FLxAIRouteVisualizationSceneProxy final : public FPrimitiveSceneProxy
{
public:
	/** 从组件快照构造不会反向修改组件数据的渲染代理。 */
	explicit FLxAIRouteVisualizationSceneProxy(const ULxAIRouteVisualizationComponent* InComponent,
		TArray<FVector> InPreviewPoints, const bool bInClosedLoop, const FLinearColor& InColor,
		const float InLineWidth, const float InArrowLength)
		: FPrimitiveSceneProxy(InComponent)
		, PreviewPoints(MoveTemp(InPreviewPoints))
		, bClosedLoop(bInClosedLoop)
		, Color(InColor.ToFColor(true))
		, LineWidth(InLineWidth)
		, ArrowLength(InArrowLength)
	{
		bWillEverBeLit = false;
	}

	/** 返回该场景代理类型的稳定唯一标识。 */
	virtual SIZE_T GetTypeHash() const override
	{
		static size_t UniquePointer;
		return reinterpret_cast<size_t>(&UniquePointer);
	}

	/** 在所有可见编辑器视图中绘制路线线段，不创建 HitProxy。 */
	virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views,
		const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
	{
		if (PreviewPoints.Num() < 2)
		{
			return;
		}

		for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
		{
			if ((VisibilityMap & (1u << ViewIndex)) == 0)
			{
				continue;
			}
			FPrimitiveDrawInterface* PDI = Collector.GetPDI(ViewIndex);
			const uint8 DepthPriorityGroup = SDPG_Foreground;
			for (int32 PointIndex = 1; PointIndex < PreviewPoints.Num(); ++PointIndex)
			{
				DrawSegment(PDI, PreviewPoints[PointIndex - 1], PreviewPoints[PointIndex], DepthPriorityGroup);
			}
			if (bClosedLoop)
			{
				DrawSegment(PDI, PreviewPoints.Last(), PreviewPoints[0], DepthPriorityGroup);
			}
		}
	}

	/** 声明预览仅使用动态编辑器绘制。 */
	virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
	{
		FPrimitiveViewRelevance Result;
		Result.bDrawRelevance = IsShown(View);
		Result.bDynamicRelevance = true;
		Result.bEditorPrimitiveRelevance = UseEditorCompositing(View);
		return Result;
	}

	/** 返回场景代理及其动态数组占用的内存。 */
	virtual uint32 GetMemoryFootprint() const override
	{
		return sizeof(*this) + GetAllocatedSize();
	}

	/** 返回路线点快照的动态内存占用。 */
	uint32 GetAllocatedSize() const
	{
		return FPrimitiveSceneProxy::GetAllocatedSize() + PreviewPoints.GetAllocatedSize();
	}

private:
	/** 沿实际行进方向绘制一段连线，并为长段重复方向箭头。 */
	void DrawSegment(FPrimitiveDrawInterface* PDI, const FVector& LocalStart, const FVector& LocalEnd, uint8 DepthPriority) const
	{
		const FVector Start = GetLocalToWorld().TransformPosition(LocalStart);
		const FVector End = GetLocalToWorld().TransformPosition(LocalEnd);
		const FVector Delta = End - Start;
		const double Length = Delta.Length();
		if (Length <= UE_SMALL_NUMBER) return;
		const FVector Direction = Delta / Length;
		const FVector Side = FMath::Abs(Direction.Z) < 0.95
			? FVector::CrossProduct(Direction, FVector::UpVector).GetSafeNormal()
			: FVector::CrossProduct(Direction, FVector::RightVector).GetSafeNormal();
		const double ArrowSize = FMath::Min<double>(ArrowLength, Length * 0.30);
		const int32 ArrowCount = FMath::Clamp(FMath::FloorToInt(Length / 500.00), 1, 128);
		PDI->DrawLine(Start, End, Color, DepthPriority, LineWidth);
		for (int32 Index = 1; Index <= ArrowCount; ++Index)
		{
			const FVector Tip = Start + Delta * ((Index + 0.12) / (ArrowCount + 1));
			const FVector Back = Tip - Direction * ArrowSize;
			const FVector Wing = Side * (ArrowSize * 0.55);
			PDI->DrawLine(Tip, Back + Wing, Color, DepthPriority, LineWidth);
			PDI->DrawLine(Tip, Back - Wing, Color, DepthPriority, LineWidth);
		}
	}

	/** 局部空间路线点快照。 */
	TArray<FVector> PreviewPoints;
	/** 是否绘制闭合线段。 */
	bool bClosedLoop;
	/** 绘制颜色。 */
	FColor Color;
	/** 连线线宽，使用世界坐标厘米。 */
	float LineWidth;
	/** 箭头长度，使用世界坐标厘米。 */
	float ArrowLength;
};

ULxAIRouteVisualizationComponent::ULxAIRouteVisualizationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bUseEditorCompositing = true;
	SetHiddenInGame(true);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bSelectable = false;
#if WITH_EDITORONLY_DATA
	SetIsVisualizationComponent(true);
	bEditableWhenInherited = false;
#endif
}

void ULxAIRouteVisualizationComponent::SetRoutePreview(const TArray<FVector>& InLocalPoints,
	const bool bInClosedLoop, const FLinearColor& InColor,
	const float InLineWidthCentimeters, const float InArrowLengthCentimeters)
{
	if (PreviewPoints == InLocalPoints && bPreviewClosedLoop == bInClosedLoop && PreviewColor == InColor
		&& LineWidthCentimeters == InLineWidthCentimeters && ArrowLengthCentimeters == InArrowLengthCentimeters) return;
	PreviewPoints = InLocalPoints;
	bPreviewClosedLoop = bInClosedLoop;
	PreviewColor = InColor;
	LineWidthCentimeters = InLineWidthCentimeters;
	ArrowLengthCentimeters = InArrowLengthCentimeters;
	UpdateBounds();
	MarkRenderStateDirty();
}

bool ULxAIRouteVisualizationComponent::GetPreviewLocalPoint(const int32 PointIndex, FVector& OutLocalPoint) const
{
	if (!PreviewPoints.IsValidIndex(PointIndex))
	{
		return false;
	}
	OutLocalPoint = PreviewPoints[PointIndex];
	return true;
}

FPrimitiveSceneProxy* ULxAIRouteVisualizationComponent::CreateSceneProxy()
{
	return PreviewPoints.Num() > 1
		? new FLxAIRouteVisualizationSceneProxy(this, PreviewPoints, bPreviewClosedLoop, PreviewColor,
			LineWidthCentimeters, ArrowLengthCentimeters) : nullptr;
}

FBoxSphereBounds ULxAIRouteVisualizationComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	FBox LocalBox(ForceInit);
	for (const FVector& PreviewPoint : PreviewPoints)
	{
		LocalBox += PreviewPoint;
	}
	if (!LocalBox.IsValid)
	{
		LocalBox = FBox(FVector(-10.0f), FVector(10.0f));
	}
	return FBoxSphereBounds(LocalBox.TransformBy(LocalToWorld).ExpandBy(FMath::Max(LineWidthCentimeters, ArrowLengthCentimeters)));
}
