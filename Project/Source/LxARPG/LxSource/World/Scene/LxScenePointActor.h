#pragma once

#include "CoreMinimal.h"
#include "LxSceneElementActor.h"
#include "LxScenePointActor.generated.h"

class UMaterialInstanceDynamic;
class USceneComponent;
class UStaticMeshComponent;

/** 带有编辑器定位模型的场景点位，供导航点和固定刷怪点共用。 */
UCLASS(Abstract, meta=(DisplayName="场景点位基类"))
class LXARPG_API ALxScenePointActor : public ALxSceneElementActor
{
	GENERATED_BODY()

public:
	/** 创建可点击的编辑器定位模型，交由子类提供原有场景根组件。 */
	ALxScenePointActor();

#if WITH_EDITOR
	/** 在组件注册前连接编辑器定位模型和点位的实际场景根组件。 */
	virtual void PreRegisterAllComponents() override;

	/** 打开既有关卡时重建临时颜色，并同步保存的标记尺寸。 */
	virtual void PostRegisterAllComponents() override;

	/** 在修改标记设置或移动点位后刷新预览。 */
	virtual void OnConstruction(const FTransform& Transform) override;
#endif

private:
#if WITH_EDITOR
	/** 复用两个编辑器网格及其颜色材质，按米制参数更新显示。 */
	void RefreshEditorPointMarker();
#endif

#if WITH_EDITORONLY_DATA
	/** 向下圆锥的高度，单位为米。 */
	UPROPERTY(EditAnywhere, Category="编辑器标记", meta=(DisplayName="圆锥高度（米）", Units="m", ClampMin="0.10", UIMin="0.10"))
	float EditorConeHeightMeters = 1.25f;

	/** 圆锥的底面直径，单位为米，同时决定定位球的大小。 */
	UPROPERTY(EditAnywhere, Category="编辑器标记", meta=(DisplayName="圆锥底面直径（米）", Units="m", ClampMin="0.10", UIMin="0.10"))
	float EditorConeDiameterMeters = 0.90f;

	/** 圆锥和定位球共用的颜色，默认使用醒目的红色。 */
	UPROPERTY(EditAnywhere, Category="编辑器标记", meta=(DisplayName="标记模型颜色", HideAlphaChannel))
	FColor EditorPointMarkerColor = FColor::Red;

	/** 跟随实际位置并保持世界朝向和单位缩放的编辑器锚点。 */
	UPROPERTY()
	TObjectPtr<USceneComponent> EditorPointAnchor;

	/** 尖端始终朝下的编辑器圆锥。 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> EditorPointCone;

	/** 球心与实际点位重合的编辑器定位球。 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> EditorPointSphere;

	/** 两个模型共用的临时着色材质，复制或重新打开关卡时重新生成。 */
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> EditorPointMaterial;
#endif
};
