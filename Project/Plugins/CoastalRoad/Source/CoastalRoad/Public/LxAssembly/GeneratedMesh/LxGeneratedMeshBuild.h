#pragma once

#include "CoreMinimal.h"
#include "LxGeneratedStaticMesh.h"

class UStaticMesh;
class UStaticMeshComponent;
class UWorld;
class AActor;
struct FMeshDescription;

/** 自动场景网格共用的构建策略，编辑器生成 Nanite，打包后的动态生成保留普通网格回退。 */
namespace LxGeneratedMeshBuild
{
 /** 独立资产预览只记录生成器的源几何，不构建静态渲染、Nanite或物理资源。 */
 class COASTALROAD_API FScopedGeometryPreview
 {
 public:
  /** 进入临时几何收集范围，仅影响编辑器预览世界中的生成网格。 */
  FScopedGeometryPreview();
  /** 离开范围后恢复保存及普通关卡的原有构建策略。 */
  ~FScopedGeometryPreview();
  FScopedGeometryPreview(const FScopedGeometryPreview&) = delete;
  FScopedGeometryPreview& operator=(const FScopedGeometryPreview&) = delete;
 };
 /** 正式构建范围，保存、运行和显式烘焙期间关闭简化预览。 */
 class COASTALROAD_API FScopedFinalBuild
 {
 public:
  /** 进入可嵌套的正式准备范围。 */
  FScopedFinalBuild();
  /** 恢复编辑期策略。 */
  ~FScopedFinalBuild();
  FScopedFinalBuild(const FScopedFinalBuild&) = delete;
  FScopedFinalBuild& operator=(const FScopedFinalBuild&) = delete;
 };
 /** 关卡中的组合整体及其内部子对象，由组合资产管理几何，关卡不执行生成器准备。 */
 COASTALROAD_API bool IsAssemblyLevelInstance(const AActor* Actor);
 /** 当前是否处于保存、运行或显式烘焙准备。 */
 COASTALROAD_API bool IsFinalBuildActive();
 /** 创建正式网格或复用只含源描述的编辑预览容器。 */
 COASTALROAD_API ULxGeneratedStaticMesh* CreateGeneratedMesh(AActor* Owner, FName Key);
 /** 标准构造已经执行时取消重复的延后预览请求。 */
 COASTALROAD_API void CancelPreviewRequest(AActor* Actor);
 /** 宿主可注册其他程序化类型的保存准备，不引入项目模块依赖。 */
 DECLARE_MULTICAST_DELEGATE_OneParam(FPrepareWorldEvent, UWorld*);
 /** 获取世界准备扩展事件，宿主退出时应移除自己的句柄。 */
 COASTALROAD_API FPrepareWorldEvent& OnPrepareWorld();
 /** 构建版本参与形状缓存，修改构建策略时递增以重新生成旧关卡缓存。 */
 inline constexpr double CacheVersion = 4.0;
 /** 为独立静态网格的资产名补上“自动化类型缓存_”前缀，保留原目录且不重复添加。 */
 COASTALROAD_API FString MakeAssetPackageName(const FString& AssetPath);
 /** 暂停编辑对象及子Actor的碰撞，记录原始开关供保存、运行前恢复。 */
 COASTALROAD_API void SuspendEditorCollision(AActor* Actor);
 /** 标记轻量编辑状态；以固定间隔合并请求，连续输入也能显示新形状。 */
 COASTALROAD_API void RequestPreview(AActor* Actor);
 /** 返回该对象是否使用简化编辑几何；游戏世界始终使用完整几何。 */
 COASTALROAD_API bool IsPreview(const AActor* Actor);
 /** 保存或运行前退出预览并取消尚未提交的刷新请求。 */
 COASTALROAD_API void EndPreview(AActor* Actor);
 /** 配置 Nanite 与完整回退网格，避免不支持 Nanite 的平台损失几何细节。 */
 COASTALROAD_API void ConfigureNanite(UStaticMesh* Mesh, bool bEnableNanite);
 /** 补齐缺失的源模型存储；不更改已有几何，高精度源模型允许保持为空。 */
 COASTALROAD_API void EnsureSourceModelStorage(UStaticMesh* Mesh);
 /** 移除空材质分区并重建连续映射，避免快速构建与 Nanite 构建生成不同的缓存键。 */
 COASTALROAD_API bool NormalizeMaterialSections(UStaticMesh* Mesh, FMeshDescription& Description, int32 LODIndex = 0);
 /** 编辑时只记录源描述；正式准备时才构建静态资源、Nanite，保留法线、颜色及纹理坐标。 */
 COASTALROAD_API bool Build(UStaticMesh* Mesh, const FMeshDescription& Description, bool bEnableNanite, bool bFinalize = false);
 /** 将待构建预览升级为完整网格；已完成时直接复用。 */
 COASTALROAD_API bool Finalize(UStaticMesh* Mesh);
 /** 判断内嵌生成网格是否仍被所属演员的渲染组件引用，独立资产始终有效。 */
 COASTALROAD_API bool IsCurrentMesh(const UStaticMesh* Mesh);
 /** 在运行或保存前提交当前生成器参数，并完成世界中待构建网格。 */
 COASTALROAD_API bool PrepareWorld(UWorld* World, bool bForPlay = false);
 /** 仅记录生成器输入与样条控制点；可排除世界变换及预览标记，以复用移动中的完整本地几何。 */
 COASTALROAD_API TArray<uint8> CaptureInputs(const AActor* Actor, bool bIncludeWorldTransform = true, bool bIncludePreviewState = true);
 /** 材质不支持 Nanite 时仅让当前组件回退，恢复兼容材质后重新启用。 */
 COASTALROAD_API void RefreshMaterialCompatibility(UStaticMeshComponent* Component);
}
