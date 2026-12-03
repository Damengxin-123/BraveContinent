#pragma once
#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "LxGeneratedStaticMesh.generated.h"

/** 编辑时仅保存瞬态源描述，保存及运行前构建正式静态资源的生成网格。 */
UCLASS(meta=(DisplayName="自动生成预览网格", Category="生成优化"))
class COASTALROAD_API ULxGeneratedStaticMesh : public UStaticMesh
{
 GENERATED_BODY()
public:
 /** 源描述预览不持有静态渲染或物理资源，不能作为正式产物保存。 */
 UPROPERTY(Transient)
 bool bSourcePreviewOnly = false;
 /** 源描述最后请求的 Nanite 配置，正式转换时保留。 */
 UPROPERTY()
 bool bRequestedNanite = true;
 /** 会话内源描述版本，使复用的显示组件仅上传变化几何。 */
 uint64 SourceRevision = 0;
 /** 当前快速预览尚未完成完整构建；参与保存、复制和撤销。 */
 UPROPERTY(VisibleAnywhere, Category="生成优化", meta=(DisplayName="等待完整构建"))
 bool bPendingNaniteBuild = false;
 /** 最近一次保存准备后的输入快照，随关卡和 PIE 复制保留。 */
 UPROPERTY(VisibleAnywhere, AdvancedDisplay, meta=(DisplayName="已准备的生成输入", Category="生成优化"))
 TArray<uint8> PreparedInputs;
 /** 在模板复制完成后补齐源模型容器，避免保存校验读取未初始化的数据。 */
 virtual void PostInitProperties() override;
 /** 加载旧快速构建缓存前迁移为完整构建，重新生成渲染边界与距离场。 */
 virtual void PostLoad() override;
 /** 普通保存前完成预览；烹饪阶段不再修改已缓存的网格。 */
 virtual void PreSave(FObjectPreSaveContext SaveContext) override;
#if WITH_EDITOR
 /** 实例模板中的未初始化缓存不提供静态网格资产标签，避免编辑器读取空的源几何存储。 */
 virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;
 /** 在烹饪平台缓存开始前完成网格，确保 Nanite 流式数据随后按最终几何准备。 */
 virtual void BeginCacheForCookedPlatformData(const ITargetPlatform* TargetPlatform) override;
#endif
};
