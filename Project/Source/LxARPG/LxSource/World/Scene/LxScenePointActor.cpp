#include "LxScenePointActor.h"

#if WITH_EDITOR
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#endif

ALxScenePointActor::ALxScenePointActor()
{
#if WITH_EDITOR
	EditorPointAnchor = CreateEditorOnlyDefaultSubobject<USceneComponent>(TEXT("EditorPointAnchor"));
	EditorPointCone = CreateEditorOnlyDefaultSubobject<UStaticMeshComponent>(TEXT("EditorPointCone"));
	EditorPointSphere = CreateEditorOnlyDefaultSubobject<UStaticMeshComponent>(TEXT("EditorPointSphere"));
	if (!EditorPointAnchor || !EditorPointCone || !EditorPointSphere) return;

	EditorPointAnchor->SetAbsolute(false, true, true);
	EditorPointAnchor->SetMobility(EComponentMobility::Movable);
	EditorPointAnchor->SetIsVisualizationComponent(true);
	EditorPointAnchor->bEditableWhenInherited = false;

	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static const ConstructorHelpers::FObjectFinder<UMaterial> Tint(TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial"));
	EditorPointCone->SetStaticMesh(Cone.Object);
	EditorPointSphere->SetStaticMesh(Sphere.Object);
	EditorPointCone->SetRelativeRotation(FRotator(180.00, 0.00, 0.00));

	for (UStaticMeshComponent* Mesh : {EditorPointCone.Get(), EditorPointSphere.Get()})
	{
		Mesh->SetupAttachment(EditorPointAnchor);
		Mesh->SetIsVisualizationComponent(true);
		Mesh->bEditableWhenInherited = false;
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bSelectable = true;
		Mesh->SetHiddenInGame(true);
		Mesh->SetMaterial(0, Tint.Object);
	}
#endif
}

#if WITH_EDITOR
void ALxScenePointActor::PreRegisterAllComponents()
{
	if (EditorPointAnchor && GetRootComponent() && EditorPointAnchor->GetAttachParent() != GetRootComponent())
		EditorPointAnchor->SetupAttachment(GetRootComponent());
	Super::PreRegisterAllComponents();
}

void ALxScenePointActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	RefreshEditorPointMarker();
}

void ALxScenePointActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshEditorPointMarker();
}

void ALxScenePointActor::RefreshEditorPointMarker()
{
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld() || !EditorPointCone || !EditorPointSphere) return;

	// 引擎基础圆锥的高度与底面直径均为一米，基础球体的直径为一米。
	const double HeightMeters = FMath::Max(0.10f, EditorConeHeightMeters);
	const double DiameterMeters = FMath::Max(0.10f, EditorConeDiameterMeters);
	const double SphereDiameterMeters = FMath::Clamp(DiameterMeters * 0.30, 0.10, 0.45);
	EditorPointCone->SetRelativeScale3D(FVector(DiameterMeters, DiameterMeters, HeightMeters));
	EditorPointSphere->SetRelativeScale3D(FVector(SphereDiameterMeters));
	// 圆锥尖端略高于球面，小球的球心始终对准实际点位。
	EditorPointCone->SetRelativeLocation(FVector(0.00, 0.00, (HeightMeters * 0.50 + SphereDiameterMeters * 0.50 + 0.02) * 100.00));

	if (!EditorPointMaterial)
	{
		if (UMaterialInterface* BaseMaterial = EditorPointCone->GetMaterial(0))
		{
			EditorPointMaterial = UMaterialInstanceDynamic::Create(BaseMaterial->GetMaterial(), this);
			EditorPointMaterial->SetFlags(RF_Transient);
			EditorPointCone->SetMaterial(0, EditorPointMaterial);
			EditorPointSphere->SetMaterial(0, EditorPointMaterial);
		}
	}
	if (EditorPointMaterial)
		EditorPointMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(EditorPointMarkerColor));
}
#endif
