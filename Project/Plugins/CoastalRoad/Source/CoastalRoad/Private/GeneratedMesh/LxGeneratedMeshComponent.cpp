#include "LxAssembly/GeneratedMesh/LxGeneratedMeshComponent.h"
#include "LxAssembly/GeneratedMesh/LxGeneratedStaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

bool ULxGeneratedMeshComponent::SetStaticMesh(UStaticMesh* NewMesh)
{
 const bool bChanged = Super::SetStaticMesh(NewMesh);
 RefreshGeneratedPreview();
 return bChanged;
}

void ULxGeneratedMeshComponent::SetMaterial(int32 ElementIndex, UMaterialInterface* Material)
{
 Super::SetMaterial(ElementIndex, Material);
 if (GeometryPreview) GeometryPreview->SetMaterial(ElementIndex, Material);
}

void ULxGeneratedMeshComponent::OnRegister()
{
 Super::OnRegister();
 RefreshGeneratedPreview();
}

FPrimitiveSceneProxy* ULxGeneratedMeshComponent::CreateSceneProxy()
{
 const auto* Generated = Cast<ULxGeneratedStaticMesh>(GetStaticMesh());
 return Generated && Generated->bSourcePreviewOnly ? nullptr : Super::CreateSceneProxy();
}

void ULxGeneratedMeshComponent::OnVisibilityChanged()
{
 Super::OnVisibilityChanged();
 if (GeometryPreview) GeometryPreview->SetVisibility(IsVisible() && PreviewSource.IsValid());
}

void ULxGeneratedMeshComponent::OnHiddenInGameChanged()
{
 Super::OnHiddenInGameChanged();
 if (GeometryPreview) GeometryPreview->SetHiddenInGame(bHiddenInGame);
}

void ULxGeneratedMeshComponent::RefreshGeneratedPreview()
{
#if WITH_EDITOR
 if (bRefreshingPreview || IsTemplate() || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld()) return;
 TGuardValue<bool> Refreshing(bRefreshingPreview, true);
 auto* Generated = Cast<ULxGeneratedStaticMesh>(GetStaticMesh());
 if (!Generated || !Generated->bSourcePreviewOnly)
 {
  PreviewSource.Reset();
  if (GeometryPreview) GeometryPreview->SetVisibility(false);
  return;
 }
 const FMeshDescription* Description = Generated->GetMeshDescription(0);
 if (!Description) return;
 if (!GeometryPreview || !IsValid(GeometryPreview))
 {
  GeometryPreview = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
  GeometryPreview->CreationMethod = EComponentCreationMethod::Instance;
  GeometryPreview->ComponentTags.Add(TEXT("LxGeneratedPreview"));
  GeometryPreview->SetIsVisualizationComponent(true);
  GeometryPreview->SetupAttachment(this);
  GeometryPreview->SetMobility(GetMobility());
  GeometryPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
  GeometryPreview->SetCanEverAffectNavigation(false);
  GeometryPreview->bIsEditorOnly = true;
  GetOwner()->AddOwnedComponent(GeometryPreview);
  PreviewSource.Reset();
 }
 if (PreviewSource.Get() != Generated || PreviewRevision != Generated->SourceRevision)
 {
  const FStaticMeshConstAttributes Attributes(*Description);
  GeometryPreview->ClearAllMeshSections();
  for (FPolygonGroupID Group : Description->PolygonGroups().GetElementIDs())
  {
   if (Description->GetPolygonGroupTriangles(Group).IsEmpty()) continue;
   const int32 Slot = Generated->GetMaterialIndex(Attributes.GetPolygonGroupMaterialSlotNames()[Group]);
   if (Slot == INDEX_NONE) continue;
   TArray<FVector> Positions, Normals;
   TArray<int32> Indices;
   TArray<FVector2D> UVs[4];
   TArray<FLinearColor> Colors;
   TArray<FProcMeshTangent> Tangents;
   for (FTriangleID Triangle : Description->GetPolygonGroupTriangles(Group))
    for (FVertexInstanceID Corner : Description->GetTriangleVertexInstances(Triangle))
    {
     Indices.Add(Positions.Num());
     Positions.Add(FVector(Attributes.GetVertexPositions()[Description->GetVertexInstanceVertex(Corner)]));
     Normals.Add(FVector(Attributes.GetVertexInstanceNormals()[Corner]));
     Colors.Add(FLinearColor(Attributes.GetVertexInstanceColors()[Corner]));
     Tangents.Emplace(FVector(Attributes.GetVertexInstanceTangents()[Corner]), Attributes.GetVertexInstanceBinormalSigns()[Corner] < 0);
     for (int32 Channel = 0; Channel < 4; ++Channel)
      UVs[Channel].Add(Channel < Attributes.GetVertexInstanceUVs().GetNumChannels()
       ? FVector2D(Attributes.GetVertexInstanceUVs().Get(Corner, Channel)) : FVector2D::ZeroVector);
    }
   GeometryPreview->CreateMeshSection_LinearColor(Slot, Positions, Indices, Normals, UVs[0], UVs[1], UVs[2], UVs[3], Colors, Tangents, false, false);
  }
  PreviewSource = Generated;
  PreviewRevision = Generated->SourceRevision;
 }
 for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot) GeometryPreview->SetMaterial(Slot, GetMaterial(Slot));
 GeometryPreview->SetCastShadow(CastShadow);
 GeometryPreview->SetVisibility(IsVisible());
 GeometryPreview->SetHiddenInGame(bHiddenInGame);
 if (IsRegistered() && !GeometryPreview->IsRegistered()) GeometryPreview->RegisterComponent();
#endif
}
