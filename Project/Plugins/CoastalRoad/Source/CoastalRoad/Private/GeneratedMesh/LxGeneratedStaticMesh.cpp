#include "LxAssembly/GeneratedMesh/LxGeneratedStaticMesh.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "MeshDescription.h"
#if WITH_EDITOR
#include "UObject/AssetRegistryTagsContext.h"
#endif

void ULxGeneratedStaticMesh::PostInitProperties()
{
 Super::PostInitProperties();
 if(!HasAnyFlags(RF_ClassDefaultObject)) { LxGeneratedMeshBuild::EnsureSourceModelStorage(this); }
}

void ULxGeneratedStaticMesh::PostLoad()
{
 LxGeneratedMeshBuild::EnsureSourceModelStorage(this);
#if WITH_EDITOR
 if(!GetOutermost()->bIsCookedForEditor)
 {
  for(int32 LOD=0;LOD<GetNumSourceModels();++LOD)
  {
   FMeshDescription* Description=GetMeshDescription(LOD);
   if(!Description || !LxGeneratedMeshBuild::NormalizeMaterialSections(this,*Description,LOD)) { continue; }
   // 兼容已保存的柱廊等稀疏材质槽；内容哈希让重复 Cook 复用修正后的缓存。
   FCommitMeshDescriptionParams Params;
   Params.bMarkPackageDirty=false;
   Params.bUseHashAsGuid=true;
   CommitMeshDescription(LOD,Params);
  }
 }
 if(bDoFastBuild && !GetOutermost()->bIsCookedForEditor && GetNumSourceModels()>0)
 {
  // 快速构建遗漏的边界已经可能污染 DDC；刷新源描述标识，避免完整构建再次读入旧距离场。
  FCommitMeshDescriptionParams Params;
  Params.bMarkPackageDirty=false;
  Params.bUseHashAsGuid=false;
  for(int32 LOD=0;LOD<GetNumSourceModels();++LOD)
  {
   if(GetMeshDescription(LOD)) { CommitMeshDescription(LOD,Params); }
  }
  bDoFastBuild=false;
  // 兼容意外保存的 Nanite 预览，同时保留轻量墙关闭 Nanite 的原始选择。
  if(bPendingNaniteBuild) { LxGeneratedMeshBuild::ConfigureNanite(this,true); }
  bPendingNaniteBuild=false;
 }
#endif
 // 必须在引擎排队异步构建及注册渲染资源之前修正构建策略与缓存标识。
 Super::PostLoad();
}

void ULxGeneratedStaticMesh::PreSave(FObjectPreSaveContext SaveContext)
{
 LxGeneratedMeshBuild::EnsureSourceModelStorage(this);
#if WITH_EDITOR
 // 撤销历史仍持有的旧预览不能触发昂贵的Nanite构建。
 if(!bSourcePreviewOnly && !SaveContext.IsCooking() && LxGeneratedMeshBuild::IsCurrentMesh(this)) { LxGeneratedMeshBuild::Finalize(this); }
#endif
 Super::PreSave(SaveContext);
}

#if WITH_EDITOR
void ULxGeneratedStaticMesh::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
 // 模板实例化只复制反射数据，未使用的内部缓存可能尚未建立高精度源模型。
 // 这些复制件不是独立资产；仅完整网格才进入引擎会读取全部源模型的标签流程。
 if(!GetHiResSourceModel().GetMeshDescriptionBulkData())
 {
  UObject::GetAssetRegistryTags(Context);
  return;
 }
 Super::GetAssetRegistryTags(Context);
}

void ULxGeneratedStaticMesh::BeginCacheForCookedPlatformData(const ITargetPlatform* TargetPlatform)
{
 if(LxGeneratedMeshBuild::IsCurrentMesh(this)) { LxGeneratedMeshBuild::Finalize(this); }
 Super::BeginCacheForCookedPlatformData(TargetPlatform);
}
#endif
