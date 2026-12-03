#include "LxAssembly/GeneratedMesh/LxGeneratedActor.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshBuild.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedMeshRenderComponent.h"
#include "Engine/World.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/UnrealType.h"

namespace
{
 /** 保存入口同步执行，跨帧后禁止复用任何记录。 */
 uint64 SaveFrame = MAX_uint64;
 /** 每次保存独立记录失败实例，弱引用不会延长世界和道路生命周期。 */
 TMap<TWeakObjectPtr<UWorld>, TMap<TWeakObjectPtr<ALxGeneratedActor>, TArray<uint8>>> SaveFailures;
}

void ALxGeneratedActor::BeginWorldSave(UWorld* World)
{
 if (SaveFrame != GFrameCounter) SaveFailures.Reset();
 SaveFrame = GFrameCounter;
 SaveFailures.FindOrAdd(World).Reset();
}

void ALxGeneratedActor::MarkGeometryDirty()
{
 if (LxGeneratedMeshBuild::IsAssemblyLevelInstance(this) || bBuildingFinalMesh || LxGeneratedMeshBuild::IsFinalBuildActive() || IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld()) return;
 bPendingFinalBuild = true;
 LxGeneratedMeshBuild::SuspendEditorCollision(this);
}

bool ALxGeneratedActor::NeedsFinalBuild() const
{
 if (LxGeneratedMeshBuild::IsAssemblyLevelInstance(this) || bBuildingFinalMesh || IsTemplate()) return false;
 return bPendingFinalBuild || FinalBuildInputs.IsEmpty()
  || FinalBuildInputs != LxGeneratedMeshBuild::CaptureInputs(this, true, false);
}

bool ALxGeneratedActor::CanReuseFinalGeometry() const
{
 return !IsTemplate() && !bPendingFinalBuild && !FinalBuildInputs.IsEmpty() && !bBuildingFinalMesh
  && !LxGeneratedMeshBuild::IsFinalBuildActive() && !NeedsFinalBuild();
}

void ALxGeneratedActor::UpdatePreviewMesh()
{
#if WITH_EDITOR
 if (LxGeneratedMeshBuild::IsAssemblyLevelInstance(this) || bUpdatingPreview || bBuildingFinalMesh || IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld()) return;
 TGuardValue<bool> Updating(bUpdatingPreview, true);
 MarkGeometryDirty();
 RerunConstructionScripts();
#endif
}

void ALxGeneratedActor::OnConstruction(const FTransform& Transform)
{
 Super::OnConstruction(Transform);
 if (!LxGeneratedMeshBuild::IsFinalBuildActive() && NeedsFinalBuild()) MarkGeometryDirty();
 LxGeneratedMeshBuild::CancelPreviewRequest(this);
}

void ALxGeneratedActor::PostRegisterAllComponents()
{
 Super::PostRegisterAllComponents();
 // 已保存实例在组件注册期间可能仍使用临时变换；正式输入在构造、保存和运行入口核对。
 if ((!HasAnyFlags(RF_WasLoaded) || FinalBuildInputs.IsEmpty() || bPendingFinalBuild)
  && !LxGeneratedMeshBuild::IsFinalBuildActive() && NeedsFinalBuild()) MarkGeometryDirty();
}

void ALxGeneratedActor::GenerateFinalGeometry()
{
#if WITH_EDITOR
 RerunConstructionScripts();
#endif
}

bool ALxGeneratedActor::BuildFinalMesh()
{
#if WITH_EDITOR
 if (bBuildingFinalMesh) return !bFinalBuildFailed;
 if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld()) return true;
 if (!NeedsFinalBuild()) return true;
 TGuardValue<bool> Building(bBuildingFinalMesh, true);
 LxGeneratedMeshBuild::FScopedFinalBuild FinalBuild;
 bFinalBuildFailed = false;
 LxGeneratedMeshBuild::EndPreview(this);
 GenerateFinalGeometry();
 // 源几何失败时保留上次正式网格，组件提交不能再次启动同一轮构造。
 if (bFinalBuildFailed) return false;
 TInlineComponentArray<UStaticMeshComponent*> Components(this);
 for (UStaticMeshComponent* Component : Components)
 {
  if (auto* Optimized = Cast<ULxGeneratedMeshRenderComponent>(Component))
  {
   Optimized->bEnableNanite = bEnableNanite;
   Optimized->FinalizeMesh();
   if (Optimized->bPendingMeshBuild) bFinalBuildFailed = true;
  }
  else if (auto* Mesh = Cast<ULxGeneratedStaticMesh>(Component->GetStaticMesh()); Mesh && Mesh->GetTypedOuter<AActor>() == this)
  {
   if (Mesh->bRequestedNanite != bEnableNanite)
   { Mesh->bRequestedNanite=bEnableNanite; Mesh->bPendingNaniteBuild=true; }
   if (!LxGeneratedMeshBuild::Finalize(Mesh)) bFinalBuildFailed = true;
   if (auto* Display = Cast<ULxGeneratedMeshComponent>(Component)) Display->RefreshGeneratedPreview();
   Component->MarkRenderStateDirty();
  }
 }
 if (bFinalBuildFailed) { bPendingFinalBuild = true; return false; }
 FinalBuildInputs = LxGeneratedMeshBuild::CaptureInputs(this, true, false);
 bPendingFinalBuild = false;
 ++FinalBuildCount;
 MarkPackageDirty();
#endif
 return true;
}

bool ALxGeneratedActor::PrepareForSave()
{
 if (!NeedsFinalBuild()) return true;
 if (SaveFrame != GFrameCounter || !SaveFailures.Contains(GetWorld())) return BuildFinalMesh();
 if (const auto* Failures = SaveFailures.Find(GetWorld()))
 {
  if (const auto* Previous = Failures->Find(this))
   if (*Previous == LxGeneratedMeshBuild::CaptureInputs(this, true, false)) return false;
 }
 if (BuildFinalMesh()) return true;
 if (auto* Failures = SaveFailures.Find(GetWorld()))
  Failures->Add(this, LxGeneratedMeshBuild::CaptureInputs(this, true, false));
 return false;
}
bool ALxGeneratedActor::PrepareForPlay() { return !NeedsFinalBuild() || BuildFinalMesh(); }
void ALxGeneratedActor::ReportBuildFailure() { bFinalBuildFailed = true; bPendingFinalBuild = true; }

ULxGeneratedStaticMesh* ALxGeneratedActor::AcquirePreviewSource(FName Key)
{
 TObjectPtr<ULxGeneratedStaticMesh>& Mesh = PreviewSources.FindOrAdd(Key);
 if (!Mesh || Mesh->GetRenderData()) Mesh = NewObject<ULxGeneratedStaticMesh>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
 Mesh->GetStaticMaterials().Reset();
#if WITH_EDITOR
 Mesh->GetSectionInfoMap().Clear();
#endif
 return Mesh;
}

void ALxGeneratedActor::PreSave(FObjectPreSaveContext SaveContext)
{
#if WITH_EDITOR
 if (!SaveContext.IsCooking()) PrepareForSave();
#endif
 Super::PreSave(SaveContext);
}

void ALxGeneratedActor::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
 Super::PostDuplicate(DuplicateMode);
 if (DuplicateMode != EDuplicateMode::PIE) bPendingFinalBuild = true;
}

#if WITH_EDITOR
void ALxGeneratedActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
 MarkGeometryDirty();
 Super::PostEditChangeProperty(Event);
}
void ALxGeneratedActor::PostEditMove(bool bFinished)
{
 if (NeedsFinalBuild()) MarkGeometryDirty();
 Super::PostEditMove(bFinished);
}
void ALxGeneratedActor::PostEditUndo()
{
 Super::PostEditUndo();
 MarkGeometryDirty();
 LxGeneratedMeshBuild::RequestPreview(this);
}
void ALxGeneratedActor::PostEditImport()
{
 Super::PostEditImport();
 MarkGeometryDirty();
 LxGeneratedMeshBuild::RequestPreview(this);
}
#endif
