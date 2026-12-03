#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedActor.h"
#include "LxPolylineRoadActor.h"

#include "LxAssembly/GeneratedMesh/LxGeneratedMeshRenderComponent.h"
#include "LxAssembly/GeneratedMesh/LxCompactProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "EngineUtils.h"
#include "Components/SplineComponent.h"
#include "Components/ChildActorComponent.h"
#include "LxAssembly/GeneratedMesh/LxEditorCollisionStateComponent.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Serialization/StructuredArchiveAdapters.h"
#include "UObject/UnrealType.h"
#include "Containers/Ticker.h"
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

namespace
{
 /** 允许嵌套收集，退出资产预览调用后立即恢复正常构建。 */
 int32 GeometryPreviewDepth = 0;
 /** 当前正式准备的嵌套层数。 */
 int32 FinalBuildDepth = 0;
 /** 弱引用不会阻止删除、切换地图或撤销后的对象回收。 */
 TSet<TWeakObjectPtr<AActor>> PreviewActors;
 /** 尚未提交的预览；每个对象在一次节流窗口内只排队一次。 */
 TSet<TWeakObjectPtr<AActor>> PendingPreviews;
 /** 保存阶段统一禁用所有邻居的简化生成。 */
 bool bPreparingWorld = false;
 /** 输入快照只写入稳定对象路径；PIE 包前缀不应造成缓存失效。 */
 class FLxInputArchive final : public FObjectAndNameAsStringProxyArchive
 {
 public:
  /** 包装内存写入器，不加载任何引用资产。 */
  explicit FLxInputArchive(FArchive& Inner) : FObjectAndNameAsStringProxyArchive(Inner, false) {}
  using FObjectAndNameAsStringProxyArchive::operator<<;
  /** 以编辑器原始路径记录引用，允许已保存缓存直接用于 PIE。 */
  virtual FArchive& operator<<(UObject*& Object) override
  {
   FString Path = Object ? UWorld::RemovePIEPrefix(Object->GetPathName()) : FString();
   *this << Path;
   return *this;
  }
  /** TObjectPtr 与普通对象引用使用同一规范化规则。 */
  virtual FArchive& operator<<(FObjectPtr& Object) override
  {
   UObject* Value = Object.Get();
   return *this << Value;
  }
 };
}

FString LxGeneratedMeshBuild::MakeAssetPackageName(const FString& AssetPath)
{
 const FString Prefix = TEXT("自动化类型缓存_");
 const FString AssetName = FPackageName::GetLongPackageAssetName(AssetPath);
 if (AssetName.StartsWith(Prefix)) { return AssetPath; }
 return FPackageName::GetLongPackagePath(AssetPath) / (Prefix + AssetName);
}

TArray<uint8> LxGeneratedMeshBuild::CaptureInputs(const AActor* Actor, bool bIncludeWorldTransform, bool bIncludePreviewState)
{
 TArray<uint8> Inputs;
 if (!Actor) { return Inputs; }
 FMemoryWriter Writer(Inputs);
 FLxInputArchive InputArchive(Writer);
 FArchive& Archive = InputArchive;
 // 输入结构版本独立于几何构建版本，旧快照仅做一次迁移。
 // 仅让启用纵断面平滑的旧道路重新生成一次。
 const auto* Road=Cast<ALxPolylineRoadActor>(Actor);
 int32 InputVersion = Road && Road->bFollowTerrain && Road->TerrainSmoothingDistance>0.f ? 2 : 1;
 double BuildVersion = CacheVersion;
 bool bPreview = bIncludePreviewState && IsPreview(Actor);
 Archive << InputVersion << BuildVersion << bPreview;
 FTransform Transform = bIncludeWorldTransform ? Actor->GetActorTransform() : FTransform::Identity;
 Archive << Transform;
 for (TFieldIterator<FProperty> It(Actor->GetClass()); It; ++It)
 {
  FProperty* Property = *It;
  if (Property->GetOwnerClass() == AActor::StaticClass()
   || !Property->HasAnyPropertyFlags(CPF_Edit)
   || Property->HasAnyPropertyFlags(CPF_EditConst | CPF_Transient)) { continue; }
  FName Name = Property->GetFName();
  Archive << Name;
  for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
  { Property->SerializeItem(FStructuredArchiveFromArchive(Archive).GetSlot(), const_cast<void*>(Property->ContainerPtrToValuePtr<void>(Actor, Index)), nullptr); }
 }
 // 只比较控制曲线和采样设置，跳过样条重参数表以及生成网格数据。
 TInlineComponentArray<USplineComponent*> Splines(Actor);
 for (USplineComponent* Spline : Splines)
 {
  FName Name = Spline->GetFName();
  FTransform SplineTransform = !bIncludeWorldTransform && Spline == Actor->GetRootComponent()
   ? FTransform::Identity : Spline->GetRelativeTransform();
  Archive << Name << SplineTransform;
  Archive << Spline->SplineCurves.Position << Spline->SplineCurves.Rotation << Spline->SplineCurves.Scale;
  bool bClosed = Spline->IsClosedLoop();
  FVector Up = Spline->GetDefaultUpVector(ESplineCoordinateSpace::Local);
  Archive << bClosed << Up << Spline->ReparamStepsPerSegment;
 }
 return Inputs;
}

void LxGeneratedMeshBuild::EnsureSourceModelStorage(UStaticMesh* Mesh)
{
#if WITH_EDITOR
 if(!IsValid(Mesh)) { return; }
 // 原型实例化只复制源模型的反射指针；不同网格的锁无法保护同一份可写几何。
 // 在排队异步构建之前分离容器，避免一个复制件清理另一网格正在使用的数据。
 const auto EnsureOwnedStorage = [Mesh](FStaticMeshSourceModel& Source)
 {
  UStaticMeshDescriptionBulkData* Storage = Source.StaticMeshDescriptionBulkData;
  if (!Storage) { Source.CreateSubObjects(Mesh); return; }
  if (Storage->GetOuter() == Mesh) return;
  if (UStaticMesh* OriginalMesh = Cast<UStaticMesh>(Storage->GetOuter()); OriginalMesh && OriginalMesh->IsCompiling())
   FStaticMeshCompilingManager::Get().FinishCompilation({OriginalMesh});
  // 预览源几何可能尚未提交到磁盘块；复制容器时同时保留这份内存几何。
  FMeshDescription CachedDescription;
  const bool bHasCachedDescription = Source.GetCachedMeshDescription() != nullptr;
  if (bHasCachedDescription) Source.CloneMeshDescription(CachedDescription);
  Source.StaticMeshDescriptionBulkData = DuplicateObject<UStaticMeshDescriptionBulkData>(Storage, Mesh,
   MakeUniqueObjectName(Mesh, UStaticMeshDescriptionBulkData::StaticClass(), TEXT("源几何")));
  if (bHasCachedDescription) *Source.CreateMeshDescription() = MoveTemp(CachedDescription);
 };
 // UE 5.8 的编辑器校验也会读取未使用的高精度源模型。
 EnsureOwnedStorage(Mesh->GetHiResSourceModel());
 for(int32 LOD=0;LOD<Mesh->GetNumSourceModels();++LOD)
  EnsureOwnedStorage(Mesh->GetSourceModel(LOD));
#endif
}

void LxGeneratedMeshBuild::ConfigureNanite(UStaticMesh* Mesh, bool bEnableNanite)
{
#if WITH_EDITOR
 FMeshNaniteSettings Settings = Mesh->GetNaniteSettings();
 Settings.bEnabled = bEnableNanite;
 Settings.FallbackTarget = ENaniteFallbackTarget::PercentTriangles;
 Settings.FallbackPercentTriangles = 1.0f;
 Settings.FallbackRelativeError = 0.0f;
 Mesh->SetNaniteSettings(Settings);
#endif
}

bool LxGeneratedMeshBuild::NormalizeMaterialSections(UStaticMesh* Mesh, FMeshDescription& Description, int32 LODIndex)
{
 TArray<FPolygonGroupID> EmptyGroups;
 for (const FPolygonGroupID Group : Description.PolygonGroups().GetElementIDs())
 { if (Description.GetPolygonGroupTriangles(Group).IsEmpty()) { EmptyGroups.Add(Group); } }
 if (EmptyGroups.IsEmpty()) { return false; }
 for (const FPolygonGroupID Group : EmptyGroups) { Description.DeletePolygonGroup(Group); }
 FElementIDRemappings Remappings;
 Description.Compact(Remappings);
#if WITH_EDITOR
 // 先保留各材质的碰撞和阴影选项，再删除空分区遗留的尾部映射。
 TMap<int32, FMeshSectionInfo> MaterialInfos;
 const int32 PreviousSections=Mesh->GetSectionInfoMap().GetSectionNumber(LODIndex);
 for (int32 Index=0; Index<PreviousSections; ++Index)
 {
  const FMeshSectionInfo Info=Mesh->GetSectionInfoMap().Get(LODIndex,Index);
  MaterialInfos.FindOrAdd(Info.MaterialIndex,Info);
  Mesh->GetSectionInfoMap().Remove(LODIndex,Index);
 }
 const int32 PreviousOriginalSections=Mesh->GetOriginalSectionInfoMap().GetSectionNumber(LODIndex);
 for (int32 Index=0; Index<PreviousOriginalSections; ++Index)
 { Mesh->GetOriginalSectionInfoMap().Remove(LODIndex,Index); }
 const FStaticMeshConstAttributes Attributes(Description);
 int32 SectionIndex=0;
 for (const FPolygonGroupID Group : Description.PolygonGroups().GetElementIDs())
 {
  const int32 MaterialIndex=Mesh->GetMaterialIndex(Attributes.GetPolygonGroupMaterialSlotNames()[Group]);
  FMeshSectionInfo Info=MaterialInfos.FindRef(MaterialIndex);
  Info.MaterialIndex=MaterialIndex;
  Mesh->GetSectionInfoMap().Set(LODIndex,SectionIndex,Info);
  Mesh->GetOriginalSectionInfoMap().Set(LODIndex,SectionIndex++,Info);
 }
#endif
 return true;
}

bool LxGeneratedMeshBuild::Build(UStaticMesh* Mesh, const FMeshDescription& Description, bool bEnableNanite, bool bFinalize)
{
 EnsureSourceModelStorage(Mesh);
 const double BuildStart=FPlatformTime::Seconds();
 const AActor* Owner = Mesh->GetTypedOuter<AActor>();
#if WITH_EDITOR
 if (Owner && Owner->GetWorld() && !Owner->GetWorld()->IsGameWorld()
  && (GeometryPreviewDepth > 0 || (!bFinalize && !IsFinalBuildActive())))
 {
  // 兼容直接输出网格描述的旧生成器；此对象只是瞬态源数据容器，不创建静态网格资源。
  if (auto* Preview = Cast<ULxGeneratedStaticMesh>(Mesh))
  {
   Preview->bSourcePreviewOnly = true;
   Preview->bRequestedNanite = bEnableNanite;
   Preview->bPendingNaniteBuild = true;
   ++Preview->SourceRevision;
   Preview->SetFlags(RF_Transient);
  }
  if (auto* GeneratedOwner = Cast<ALxGeneratedActor>(const_cast<AActor*>(Owner))) GeneratedOwner->MarkGeometryDirty();
  Mesh->SetNumSourceModels(1);
  Mesh->CreateMeshDescription(0, Description);
  FBox Bounds(ForceInit);
  const auto Positions = FStaticMeshConstAttributes(Description).GetVertexPositions();
  for (const FVertexID Vertex : Description.Vertices().GetElementIDs()) { Bounds += FVector(Positions[Vertex]); }
  if (Bounds.IsValid) { Mesh->SetExtendedBounds(FBoxSphereBounds(Bounds)); }
  return Description.Triangles().Num() > 0;
 }
#endif
 const bool bRuntimeGeneration = Owner && Owner->GetWorld() && Owner->GetWorld()->IsGameWorld();
 ULxGeneratedStaticMesh* Generated=Cast<ULxGeneratedStaticMesh>(Mesh);
 const bool bDefer=false;
 if (Generated) { Generated->bRequestedNanite=bEnableNanite; }
 ConfigureNanite(Mesh, bEnableNanite && !bRuntimeGeneration && !bDefer);
 UStaticMesh::FBuildMeshDescriptionsParams Params;
 Params.bMarkPackageDirty = false;
 Params.bCommitMeshDescription = WITH_EDITOR;
 Params.PerLODOverrides.AddDefaulted_GetRef().bUseFullPrecisionUVs=true;
#if WITH_EDITOR
 // 完整编辑器构建才能生成 Nanite 数据，快速构建不会生成这些数据。
 // 非 Nanite 的持久网格也必须完整构建；UE 5.8 重载快速构建缓存时未初始化渲染边界。
 Params.bFastBuild = bRuntimeGeneration || bDefer;
 Mesh->SetNumSourceModels(1);
 FMeshBuildSettings& Settings = Mesh->GetSourceModel(0).BuildSettings;
 Settings.bRecomputeNormals = false;
 Settings.bRecomputeTangents = false;
 Settings.bRemoveDegenerates = false;
 Settings.bGenerateLightmapUVs = false;
 Settings.bUseFullPrecisionUVs = true;
#else
 // 运行时新生成或改变形状仍可用；预先保存的网格直接使用已烹饪的 Nanite 数据。
 Params.bFastBuild = true;
#endif
 // 引擎快速构建会保留此标记，转为完整构建前必须显式清除。
 Mesh->bDoFastBuild=Params.bFastBuild;
 // 空分区在快速构建中会被跳过，而完整构建可能补出空节；提交前统一几何与材质映射。
 TOptional<FMeshDescription> NormalizedDescription;
 for (const FPolygonGroupID Group : Description.PolygonGroups().GetElementIDs())
 {
  if (!Description.GetPolygonGroupTriangles(Group).IsEmpty()) { continue; }
  NormalizedDescription.Emplace(Description);
  NormalizeMaterialSections(Mesh,NormalizedDescription.GetValue());
  break;
 }
 const FMeshDescription* BuildDescription=NormalizedDescription.IsSet()?&NormalizedDescription.GetValue():&Description;
 const bool bSuccess=Mesh->BuildFromMeshDescriptions({BuildDescription}, Params);
 EnsureSourceModelStorage(Mesh);
 if(bFinalize) UE_LOG(LogLxGeneratedMeshSave,Display,TEXT("最终静态网格构建 %s 顶点=%d 三角形=%d 耗时=%.2f秒 成功=%d"),
  *Mesh->GetPathName(),Description.Vertices().Num(),Description.Triangles().Num(),FPlatformTime::Seconds()-BuildStart,bSuccess);
 if(Generated && bSuccess)
 {
  Generated->bPendingNaniteBuild=false;
  Generated->bSourcePreviewOnly=false;
  Generated->ClearFlags(RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
 }
 if(!bSuccess)
  if(auto* GeneratedOwner=Cast<ALxGeneratedActor>(const_cast<AActor*>(Owner))) GeneratedOwner->ReportBuildFailure();
 return bSuccess;
}

LxGeneratedMeshBuild::FScopedGeometryPreview::FScopedGeometryPreview()
{
 ++GeometryPreviewDepth;
}

LxGeneratedMeshBuild::FScopedGeometryPreview::~FScopedGeometryPreview()
{
 --GeometryPreviewDepth;
}

bool LxGeneratedMeshBuild::Finalize(UStaticMesh* Mesh)
{
 if(Mesh && IsAssemblyLevelInstance(Mesh->GetTypedOuter<AActor>())) return true;
 EnsureSourceModelStorage(Mesh);
#if WITH_EDITOR
 ULxGeneratedStaticMesh* Generated=Cast<ULxGeneratedStaticMesh>(Mesh);
 if(Generated && Generated->bPendingNaniteBuild)
 {
  const FMeshDescription* Source=Generated->GetMeshDescription(0);
  if(!Source) { return false; }
  // 完整构建会重新提交源描述，使用副本避免读写同一缓冲。
  const FMeshDescription Description=*Source;
  return Build(Generated,Description,Generated->bRequestedNanite,true);
 }
#endif
 return Mesh!=nullptr;
}

bool LxGeneratedMeshBuild::IsCurrentMesh(const UStaticMesh* Mesh)
{
 if(!Mesh) { return false; }
 const AActor* Owner=Mesh->GetTypedOuter<AActor>();
 if(!Owner) { return true; }
 TInlineComponentArray<UStaticMeshComponent*> Components(Owner);
 return Components.ContainsByPredicate([&](const UStaticMeshComponent* Component)
 { return Component->GetStaticMesh()==Mesh; });
}

bool LxGeneratedMeshBuild::IsAssemblyLevelInstance(const AActor* Actor)
{
 if(!Actor) return false;
 // 实例中的内部模板没有 GetWorld()；仍可从所属关卡包的对象层级取得世界。
 const UWorld* World=Actor->GetWorld();
 if(!World) World=Actor->GetTypedOuter<UWorld>();
 if(!World || World->WorldType!=EWorldType::Editor) return false;
 // 组合插件可选，通过反射识别其基类及蓝图派生类。
 UClass* AssemblyClass=FindObject<UClass>(nullptr,TEXT("/Script/LxMeshAssemblyRuntime.LxMeshAssemblyActor"));
 if(!AssemblyClass) return false;
 if(Actor->GetTypedOuter(AssemblyClass)) return true;
 for(const AActor* Owner=Actor;Owner;Owner=Owner->GetParentActor())
  if(Owner->IsA(AssemblyClass)) return true;
 return false;
}
bool LxGeneratedMeshBuild::PrepareWorld(UWorld* World, bool bForPlay)
{
#if WITH_EDITOR
 if(!World || World->IsGameWorld() || bPreparingWorld) return true;
 TGuardValue<bool> Preparing(bPreparingWorld, true);
 if (!bForPlay) ALxGeneratedActor::BeginWorldSave(World);
 FScopedFinalBuild FinalBuild;
 bool bSuccess=true;
 // 特殊生成器扩展仍可准备，但所有自动对象最终使用同一父类状态。
 OnPrepareWorld().Broadcast(World);
 // 使用固定快照：构造脚本可能生成新对象，不能边生成边扩展保存遍历。
 // 第一轮先准备根对象；第二轮收集其新建子对象，并补齐邻接变化。
 for(int32 Pass=0;Pass<2;++Pass)
 {
  TArray<TWeakObjectPtr<ALxGeneratedActor>> Actors;
  for(TActorIterator<ALxGeneratedActor> It(World);It;++It)
   if(!IsAssemblyLevelInstance(*It) && (Pass>0 || !It->IsChildActor())) Actors.Add(*It);
  for(const TWeakObjectPtr<ALxGeneratedActor>& WeakActor:Actors)
  {
   ALxGeneratedActor* Actor=WeakActor.Get();
   if(!IsValid(Actor) || Actor->IsActorBeingDestroyed()) continue;
   const bool bPrepared=bForPlay?Actor->PrepareForPlay():Actor->PrepareForSave();
   bSuccess &= bPrepared;
   if(!bPrepared) UE_LOG(LogLxGeneratedMeshSave,Error,TEXT("自动对象正式构建失败：%s"),*Actor->GetPathName());
  }
 }
 for(TObjectIterator<ULxGeneratedStaticMesh> It;It;++It)
 {
  const AActor* Owner=It->GetTypedOuter<AActor>();
  if(!Owner || Owner->GetWorld()!=World || It->IsTemplate() || IsAssemblyLevelInstance(Owner)) continue;
  if(IsCurrentMesh(*It) && !It->bSourcePreviewOnly) It->ClearFlags(RF_Transient);
  else It->SetFlags(RF_Transient);
 }
 return bSuccess;
#else
 return true;
#endif
}

void LxGeneratedMeshBuild::RefreshMaterialCompatibility(UStaticMeshComponent* Component)
{
 bool bUnsupported = false;
 for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
 {
  const UMaterialInterface* Material = Component->GetMaterial(Slot);
  if (Material && (Material->GetMaterial()->MaterialDomain != MD_Surface
   || (Material->GetBlendMode() != BLEND_Opaque && Material->GetBlendMode() != BLEND_Masked)))
  {
   bUnsupported = true;
   break;
  }
 }
 Component->SetForceDisableNanite(bUnsupported);
}


bool LxGeneratedMeshBuild::IsPreview(const AActor* Actor)
{
 if(IsFinalBuildActive() || !Actor || !Actor->GetWorld() || Actor->GetWorld()->IsGameWorld()) return false;
 if(const auto* Generated=Cast<ALxGeneratedActor>(Actor)) return Generated->NeedsFinalBuild();
 return PreviewActors.Contains(TWeakObjectPtr<AActor>(const_cast<AActor*>(Actor)));
}

void LxGeneratedMeshBuild::SuspendEditorCollision(AActor* Actor)
{
#if WITH_EDITOR
 if(IsAssemblyLevelInstance(Actor) || IsFinalBuildActive() || bPreparingWorld || !IsValid(Actor) || Actor->IsTemplate() || !Actor->GetWorld() || Actor->GetWorld()->IsGameWorld()) { return; }
 ULxEditorCollisionStateComponent* State=Actor->FindComponentByClass<ULxEditorCollisionStateComponent>();
 if(!State)
 {
  State=NewObject<ULxEditorCollisionStateComponent>(Actor,NAME_None,RF_Transactional);
  Actor->AddInstanceComponent(State);
  State->RegisterComponent();
 }
 if(!State->bSuspended) { State->bOriginalCollision=Actor->GetActorEnableCollision(); State->bSuspended=true; }
 Actor->SetActorEnableCollision(false);
 TInlineComponentArray<UChildActorComponent*> Children(Actor);
 for(UChildActorComponent* Child : Children) { SuspendEditorCollision(Child->GetChildActor()); }
#endif
}

void LxGeneratedMeshBuild::EndPreview(AActor* Actor)
{
 if(IsValid(Actor))
  if(auto* State=Actor->FindComponentByClass<ULxEditorCollisionStateComponent>(); State && State->bSuspended)
  { Actor->SetActorEnableCollision(State->bOriginalCollision); State->bSuspended=false; }
 PreviewActors.Remove(Actor);
 PendingPreviews.Remove(Actor);
 if(IsValid(Actor))
 {
  TInlineComponentArray<UChildActorComponent*> Children(Actor);
  for(UChildActorComponent* Child:Children) EndPreview(Child->GetChildActor());
 }
}

void LxGeneratedMeshBuild::RequestPreview(AActor* Actor)
{
#if WITH_EDITOR
 if(IsAssemblyLevelInstance(Actor) || IsFinalBuildActive() || bPreparingWorld || !IsValid(Actor) || Actor->IsTemplate() || !Actor->GetWorld() || Actor->GetWorld()->IsGameWorld()) { return; }
 if(auto* Generated=Cast<ALxGeneratedActor>(Actor)) Generated->MarkGeometryDirty();
 SuspendEditorCollision(Actor);
 PreviewActors.Add(Actor);
 if(PendingPreviews.Contains(Actor)) { return; }
 PendingPreviews.Add(Actor);
 const TWeakObjectPtr<AActor> WeakActor(Actor);
 FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakActor](float)
 {
  if(PendingPreviews.Remove(WeakActor) && WeakActor.IsValid() && !WeakActor->IsActorBeingDestroyed())
  {
   // 合并连续通知；父类沿用标准蓝图构造，静态输出与显示代理由各自缓存复用。
   if(auto* Generated=Cast<ALxGeneratedActor>(WeakActor.Get())) Generated->UpdatePreviewMesh();
   else WeakActor->RerunConstructionScripts();
  }
  for(auto It=PreviewActors.CreateIterator(); It; ++It) { if(!It->IsValid()) { It.RemoveCurrent(); } }
  return false;
 }), 0.05f);
#endif
}

LxGeneratedMeshBuild::FPrepareWorldEvent& LxGeneratedMeshBuild::OnPrepareWorld()
{
 static FPrepareWorldEvent Event;
 return Event;
}

LxGeneratedMeshBuild::FScopedFinalBuild::FScopedFinalBuild() { ++FinalBuildDepth; }
LxGeneratedMeshBuild::FScopedFinalBuild::~FScopedFinalBuild() { --FinalBuildDepth; }
bool LxGeneratedMeshBuild::IsFinalBuildActive() { return FinalBuildDepth > 0; }
void LxGeneratedMeshBuild::CancelPreviewRequest(AActor* Actor) { PendingPreviews.Remove(Actor); }

ULxGeneratedStaticMesh* LxGeneratedMeshBuild::CreateGeneratedMesh(AActor* Owner, FName Key)
{
#if WITH_EDITOR
 if(Owner && Owner->GetWorld() && !Owner->GetWorld()->IsGameWorld()
  && (GeometryPreviewDepth > 0 || !IsFinalBuildActive()))
  if(auto* Generated=Cast<ALxGeneratedActor>(Owner)) return Generated->AcquirePreviewSource(Key);
#endif
 return NewObject<ULxGeneratedStaticMesh>(Owner,NAME_None,RF_Transactional);
}
