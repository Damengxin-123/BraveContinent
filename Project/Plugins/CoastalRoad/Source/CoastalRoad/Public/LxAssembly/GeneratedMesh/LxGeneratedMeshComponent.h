#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "LxGeneratedMeshComponent.generated.h"

class UProceduralMeshComponent;

/** 保留静态组件的挂接、材质和交互接口，以复用的程序化子组件显示未构建源几何。 */
UCLASS(HideCategories=(Activation,Tags,AssetUserData), meta=(DisplayName="自动网格显示组件"))
class COASTALROAD_API ULxGeneratedMeshComponent : public UStaticMeshComponent
{
 GENERATED_BODY()
public:
 /** 未构建源只更新预览，正式网格沿用引擎渲染和碰撞。 */
 virtual bool SetStaticMesh(UStaticMesh* NewMesh) override;
 /** 材质调整同步到预览，不重新上传顶点。 */
 virtual void SetMaterial(int32 ElementIndex, UMaterialInterface* Material) override;
 /** 复制或构造重新注册后恢复预览显示。 */
 virtual void OnRegister() override;
 /** 未构建源不创建静态场景代理。 */
 virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
 /** 保持门窗等子部件的可见性行为。 */
 virtual void OnVisibilityChanged() override;
 /** 保留蓝图控制隐藏的行为。 */
 virtual void OnHiddenInGameChanged() override;
 /** 正式完成或源描述变化后同步显示；相同源版本直接复用。 */
 void RefreshGeneratedPreview();
private:
 /** 预览组件不保存，不参与普通复制及 PIE。 */
 UPROPERTY(Transient, DuplicateTransient)
 TObjectPtr<UProceduralMeshComponent> GeometryPreview;
 /** 上次显示的源对象及版本，防止材质更新重复生成顶点。 */
 TWeakObjectPtr<UStaticMesh> PreviewSource;
 /** 源描述的会话版本。 */
 uint64 PreviewRevision = 0;
 /** 组件注册时防止递归创建预览。 */
 bool bRefreshingPreview = false;
};
