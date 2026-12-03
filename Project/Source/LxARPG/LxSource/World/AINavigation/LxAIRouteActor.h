// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/World/Scene/LxSceneElementActor.h"
#include "LxAIRouteActor.generated.h"

class FTransactionObjectEvent;
class UInstancedStaticMeshComponent;
class ULxAIRouteVisualizationComponent;
class UMaterialInstanceDynamic;
class USplineComponent;

/** 可放置在场景中的 AI 路线，直接使用样条点配置路线。 */
UCLASS(BlueprintType, Blueprintable, ClassGroup=(LxARPG), meta=(DisplayName="AI路线"))
class LXARPG_API ALxAIRouteActor : public ALxSceneElementActor
{
	GENERATED_BODY()

public:
	/** 创建带有两个默认点的可编辑路线样条。 */
	ALxAIRouteActor();

	/** 注册到当前游戏实例持有的 AI 导航注册表。 */
	virtual void BeginPlay() override;

	/** 从 AI 导航注册表注销当前对象。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 获取路线 ID。 */
	FGameplayTag GetRouteId() const { return RouteId; }

	/** 返回由 Actor 变换后的全部世界空间路线点。 */
	UFUNCTION(BlueprintPure, Category="AI导航|路线", DisplayName="获取世界空间路线点")
	TArray<FVector> GetWorldRoutePoints() const;

	/** 按索引读取一个世界空间路线点。 */
	UFUNCTION(BlueprintPure, Category="AI导航|路线", DisplayName="获取世界空间路线点（索引）")
	bool GetWorldRoutePoint(int32 PointIndex, FVector& OutWorldPoint) const;

	/** 直接读取样条点数，供细节面板、蓝图与撤销重做使用。 */
	UFUNCTION(BlueprintPure, Category="AI导航|路线", DisplayName="获取路径点数量")
	int32 GetRoutePointCount() const;

	/** 从末端增减到指定数量，保留已有点的顺序和剩余点的设置。 */
	UFUNCTION(BlueprintCallable, Category="AI导航|路线", DisplayName="设置路径点数量")
	void SetRoutePointCount(UPARAM(DisplayName="路径点数量") int32 InPointCount);

	/** 在路线末端添加一个可拖动的样条点，延续末段方向。 */
	UFUNCTION(CallInEditor, BlueprintCallable, Category="AI导航|路线", DisplayName="添加路径点")
	void AddRoutePoint();

	/** 路线的精确 GameplayTag 标识。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="AI导航|路线", meta=(DisplayName="路线ID", Categories="AI.路线"))
	FGameplayTag RouteId;

	/** 可在场景视口拖动控制点的路线样条，编辑时显示路线。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI导航|路线", meta=(DisplayName="路线样条"))
	TObjectPtr<USplineComponent> RouteSpline;

#if WITH_EDITOR
	/** 载入现有路线时构建编辑器预览并订阅样条更新。 */
	virtual void PostRegisterAllComponents() override;

	/** 解除预览用的样条和撤销重做监听。 */
	virtual void PostUnregisterAllComponents() override;

	/** 编辑路线显示参数后刷新已有预览。 */
	virtual void OnConstruction(const FTransform& Transform) override;
#endif

private:
#if WITH_EDITOR
	/** 按当前样条点、闭环状态和外观参数同步预览。 */
	void RefreshEditorRoutePreview();

	/** 编辑器撤销或重做样条修改后，从恢复的数据刷新预览。 */
	void HandleRouteTransaction(UObject* Object, const FTransactionObjectEvent& Event);

	/** 路线缩放时保持球体的米制直径。 */
	void HandleEditorRouteTransformUpdate(USceneComponent*, EUpdateTransformFlags, ETeleportType);

	/** 编辑器事务监听句柄，用于成对解除注册。 */
	FDelegateHandle RouteTransactionHandle;

	/** 最近一次应用的样条缩放，用于跳过纯平移和旋转的刷新。 */
	FVector PreviewSplineScale = FVector::OneVector;

	/** 批量改动路径点时推迟编辑器预览，直到样条完成一次统一更新。 */
	bool bChangingRoutePointCount = false;
#endif

#if WITH_EDITORONLY_DATA
	/** 球形路线点的颜色。 */
	UPROPERTY(EditAnywhere, Category="编辑器路线显示", meta=(DisplayName="路线点颜色", HideAlphaChannel))
	FColor EditorPointColor = FColor::Red;

	/** 球形路线点的直径，单位为米。 */
	UPROPERTY(EditAnywhere, Category="编辑器路线显示", meta=(DisplayName="路线点直径（米）", Units="m", ClampMin="0.05"))
	float EditorPointDiameterMeters = 0.35f;

	/** 连线和方向箭头共用的颜色。 */
	UPROPERTY(EditAnywhere, Category="编辑器路线显示", meta=(DisplayName="连线颜色", HideAlphaChannel))
	FColor EditorLineColor = FColor::Red;

	/** 连线和方向箭头的线宽，单位为米。 */
	UPROPERTY(EditAnywhere, Category="编辑器路线显示", meta=(DisplayName="连线宽度（米）", Units="m", ClampMin="0.01"))
	float EditorLineWidthMeters = 0.06f;

	/** 方向箭头的长度，单位为米，短段上按长度适配。 */
	UPROPERTY(EditAnywhere, Category="编辑器路线显示", meta=(DisplayName="箭头长度（米）", Units="m", ClampMin="0.05"))
	float EditorArrowLengthMeters = 0.45f;

	/** 渲染带方向的连线，预览对象从样条重建且不序列化。 */
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<ULxAIRouteVisualizationComponent> EditorLinePreview;

	/** 批量显示球形路线点，复用引擎基础球体。 */
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UInstancedStaticMeshComponent> EditorPointPreview;

	/** 每条路线独立的临时点位材质。 */
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> EditorPointMaterial;
#endif
};
