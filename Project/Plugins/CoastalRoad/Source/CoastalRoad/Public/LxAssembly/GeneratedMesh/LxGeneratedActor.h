#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LxGeneratedActor.generated.h"

class ULxGeneratedStaticMesh;

/** 自动化对象的公共生命周期；编辑只更新预览，保存和运行各自检查正式产物。 */
UCLASS(Abstract, Blueprintable, HideCategories=(Replication,Networking,Input,Actor,LOD,HLOD,DataLayers,WorldPartition,LevelInstance,RayTracing,Rendering,Physics,Collision,Navigation,Streaming,Tags,Cooking,AssetUserData), meta=(DisplayName="程序化生成基类"))
class COASTALROAD_API ALxGeneratedActor : public AActor
{
 GENERATED_BODY()
public:
 /** 是否为正式静态网格生成 Nanite；透明材质仍按组件兼容性回退。 */
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="生成优化", meta=(DisplayName="启用Nanite虚拟化几何"))
 bool bEnableNanite = true;
 /** 预览更新不能清除该标记，只有正式构建成功后才能清除。 */
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="生成优化", meta=(DisplayName="等待正式构建"))
 bool bPendingFinalBuild = true;
 /** 会话内完成的正式构建次数，用于检查重复保存和运行是否复用。 */
 UPROPERTY(Transient, VisibleAnywhere, Category="生成优化", meta=(DisplayName="正式构建次数"))
 int32 FinalBuildCount = 0;
 /** 标记几何失效，不执行静态网格、Nanite 或碰撞构建。 */
 UFUNCTION(BlueprintCallable, Category="生成优化", meta=(DisplayName="标记形状已变化"))
 void MarkGeometryDirty();
 /** 保留蓝图构造脚本，通过引擎标准构造流程更新预览。 */
 UFUNCTION(BlueprintCallable, Category="生成优化", meta=(DisplayName="更新预览网格"))
 void UpdatePreviewMesh();
 /** 输入、构建配置或当前缓存变化时需要重新准备正式产物。 */
 UFUNCTION(BlueprintPure, Category="生成优化", meta=(DisplayName="是否需要正式构建"))
 bool NeedsFinalBuild() const;
 /** 同步生成正式几何、静态网格、Nanite 和原配置碰撞；失败保留待构建状态。 */
 UFUNCTION(BlueprintCallable, Category="生成优化", meta=(DisplayName="构建正式网格"))
 virtual bool BuildFinalMesh();
 /** 保存入口独立检查；写盘仍由编辑器负责。 */
 UFUNCTION(BlueprintCallable, Category="生成优化", meta=(DisplayName="保存前准备"))
 bool PrepareForSave();
 /** 开始一次世界保存，允许上次保存失败的对象重新构建。 */
 static void BeginWorldSave(UWorld* World);
 /** 运行入口独立检查，不依赖先保存资产。 */
 UFUNCTION(BlueprintCallable, Category="生成优化", meta=(DisplayName="运行前准备"))
 bool PrepareForPlay();
 /** 子类在构造前接入变化判断，不替代引擎蓝图构造行为。 */
 virtual void OnConstruction(const FTransform& Transform) override;
 /** 首次注册亦使用轻量预览，避免加载和蓝图预览初始化构建静态资源。 */
 virtual void PostRegisterAllComponents() override;
 /** 普通保存的兜底；Cook 必须在平台缓存准备前完成。 */
 virtual void PreSave(FObjectPreSaveContext SaveContext) override;
 /** 复制保留参数，但重新检查新对象缓存归属。 */
 virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
#if WITH_EDITOR
 /** 在编辑属性的构造流程开始前标记预览。 */
 virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
 /** 变换可能影响邻接几何，统一安排轻量校验。 */
 virtual void PostEditMove(bool bFinished) override;
 /** 撤销重做后重新检查实际输入，不把历史预览作为正式产物。 */
 virtual void PostEditUndo() override;
 /** 文本复制粘贴后恢复可用预览。 */
 virtual void PostEditImport() override;
#endif
 /** 复用只含源描述的瞬态容器，不修改上次正式网格。 */
 ULxGeneratedStaticMesh* AcquirePreviewSource(FName Key);
 /** 底层构建失败反馈，防止外层错误清除待构建状态。 */
 void ReportBuildFailure();
protected:
 /** 仅在已提交的参数、变换及样条均匹配时复用；显式重建和正式提交仍检查外部依赖。 */
 bool CanReuseFinalGeometry() const;
 /** 特殊生成器可补充正式几何准备，默认重跑标准蓝图及原生构造。 */
 virtual void GenerateFinalGeometry();
private:
 /** 与最后成功正式构建一致的输入，参与保存、复制和撤销。 */
 UPROPERTY()
 TArray<uint8> FinalBuildInputs;
 /** 源描述仅用于当前编辑会话，不保存或复制。 */
 UPROPERTY(Transient, DuplicateTransient)
 TMap<FName, TObjectPtr<ULxGeneratedStaticMesh>> PreviewSources;
 /** 阻止组件保存回调和构造逻辑递归进入构建。 */
 bool bBuildingFinalMesh = false;
 /** 当前构建是否有底层失败。 */
 bool bFinalBuildFailed = false;
 /** 防止预览蓝图构造中再次调用自身。 */
 bool bUpdatingPreview = false;
};
