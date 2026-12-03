// Copyright Epic Games, Inc. All Rights Reserved.

#include "LxAIRouteActor.h"

#include "Components/SplineComponent.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/NavigationSystem/LxAINavigationRegistry.h"

#if WITH_EDITOR
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "LxAIRouteVisualizationComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/TransactionObjectEvent.h"
#include "UObject/UObjectGlobals.h"
#endif

ALxAIRouteActor::ALxAIRouteActor()
{
	PrimaryActorTick.bCanEverTick = false;
	RouteSpline = CreateDefaultSubobject<USplineComponent>(TEXT("RouteSpline"));
	SetRootComponent(RouteSpline);
	RouteSpline->SetMobility(EComponentMobility::Movable);
	RouteSpline->SetClosedLoop(false);
	RouteSpline->bDrawDebug = false;
	RouteSpline->SetSplinePointType(0, ESplinePointType::Linear, false);
	RouteSpline->SetLocationAtSplinePoint(1, FVector(500.0f, 0.0f, 0.0f), ESplineCoordinateSpace::Local, false);
	RouteSpline->SetSplinePointType(1, ESplinePointType::Linear, true);
}

#if WITH_EDITOR
PRAGMA_DISABLE_EXPERIMENTAL_WARNINGS
void ALxAIRouteActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld() || !RouteSpline) return;
	RouteSpline->GetOnSplineChanged().AddUObject(this, &ThisClass::RefreshEditorRoutePreview);
	RouteSpline->GetOnSplineUpdated().AddUObject(this, &ThisClass::RefreshEditorRoutePreview);
	RouteSpline->TransformUpdated.AddUObject(this, &ThisClass::HandleEditorRouteTransformUpdate);
	RouteTransactionHandle = FCoreUObjectDelegates::OnObjectTransacted.AddUObject(this, &ThisClass::HandleRouteTransaction);
	RefreshEditorRoutePreview();
}

void ALxAIRouteActor::PostUnregisterAllComponents()
{
	if (RouteSpline)
	{
		RouteSpline->GetOnSplineChanged().RemoveAll(this);
		RouteSpline->GetOnSplineUpdated().RemoveAll(this);
		RouteSpline->TransformUpdated.RemoveAll(this);
	}
	FCoreUObjectDelegates::OnObjectTransacted.Remove(RouteTransactionHandle);
	RouteTransactionHandle.Reset();
	Super::PostUnregisterAllComponents();
}
PRAGMA_ENABLE_EXPERIMENTAL_WARNINGS

void ALxAIRouteActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshEditorRoutePreview();
}

void ALxAIRouteActor::HandleRouteTransaction(UObject* Object, const FTransactionObjectEvent& Event)
{
	if ((Object == this || Object == RouteSpline) && Event.GetEventType() == ETransactionObjectEventType::UndoRedo)
		RefreshEditorRoutePreview();
}

void ALxAIRouteActor::HandleEditorRouteTransformUpdate(USceneComponent*, EUpdateTransformFlags, ETeleportType)
{
	if (RouteSpline && !PreviewSplineScale.Equals(RouteSpline->GetComponentScale()))
		RefreshEditorRoutePreview();
}

void ALxAIRouteActor::RefreshEditorRoutePreview()
{
	if (bChangingRoutePointCount || IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld()
		|| !RouteSpline || !RouteSpline->IsRegistered()) return;

	if (!IsValid(EditorLinePreview))
	{
		EditorLinePreview = NewObject<ULxAIRouteVisualizationComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
		EditorLinePreview->SetupAttachment(RouteSpline);
		EditorLinePreview->SetMobility(EComponentMobility::Movable);
	}
	if (!IsValid(EditorPointPreview))
	{
		EditorPointPreview = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
		EditorPointPreview->SetupAttachment(RouteSpline);
		EditorPointPreview->SetMobility(EComponentMobility::Movable);
		EditorPointPreview->SetIsVisualizationComponent(true);
		EditorPointPreview->SetHiddenInGame(true);
		EditorPointPreview->SetCanEverAffectNavigation(false);
		EditorPointPreview->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		EditorPointPreview->SetGenerateOverlapEvents(false);
		EditorPointPreview->SetCastShadow(false);
		EditorPointPreview->bSelectable = true;
		EditorPointPreview->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		if (UMaterialInterface* Tint = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial")))
		{
			EditorPointMaterial = UMaterialInstanceDynamic::Create(Tint, EditorPointPreview);
			EditorPointMaterial->SetFlags(RF_Transient);
			EditorPointPreview->SetMaterial(0, EditorPointMaterial);
		}
	}

	const FLinearColor LineColor(EditorLineColor);
	const FLinearColor PointColor(EditorPointColor);
	if (RouteSpline->bDrawDebug) RouteSpline->SetDrawDebug(false);
	// 选中路线后仍由虚幻原有的样条手柄处理拖拽与路径点选择。
	if (RouteSpline->EditorUnselectedSplineSegmentColor != LineColor) RouteSpline->SetUnselectedSplineSegmentColor(LineColor);
	if (RouteSpline->EditorSelectedSplineSegmentColor != LineColor) RouteSpline->SetSelectedSplineSegmentColor(LineColor);
	RouteSpline->EditorTangentColor = PointColor;
	if (EditorPointMaterial) EditorPointMaterial->SetVectorParameterValue(TEXT("Color"), PointColor);

	const int32 Count = RouteSpline->GetNumberOfSplinePoints();
	TArray<FVector> LocalPoints;
	LocalPoints.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
		LocalPoints.Add(RouteSpline->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::Local));

	EditorLinePreview->SetRoutePreview(LocalPoints, RouteSpline->IsClosedLoop(), LineColor,
		FMath::Max(0.01f, EditorLineWidthMeters) * 100.00f,
		FMath::Max(0.05f, EditorArrowLengthMeters) * 100.00f);
	if (!EditorLinePreview->IsRegistered()) EditorLinePreview->RegisterComponent();

	PreviewSplineScale = RouteSpline->GetComponentScale();
	const FVector Scale = PreviewSplineScale.GetAbs().ComponentMax(FVector(0.001));
	const FVector BallScale = FVector(FMath::Max(0.05f, EditorPointDiameterMeters)) / Scale;
	while (EditorPointPreview->GetInstanceCount() > Count)
		EditorPointPreview->RemoveInstance(EditorPointPreview->GetInstanceCount() - 1);

	TArray<FTransform> NewPoints;
	bool bPointsMoved = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FTransform Target(FQuat::Identity, LocalPoints[Index], BallScale);
		FTransform Previous;
		if (!EditorPointPreview->GetInstanceTransform(Index, Previous))
			NewPoints.Add(Target);
		else if (!Previous.Equals(Target, 0.001))
		{
			EditorPointPreview->UpdateInstanceTransform(Index, Target, false, false, true);
			bPointsMoved = true;
		}
	}
	if (!NewPoints.IsEmpty()) EditorPointPreview->AddInstances(NewPoints, false, false, false);
	if (bPointsMoved) EditorPointPreview->MarkRenderStateDirty();
	if (!EditorPointPreview->IsRegistered()) EditorPointPreview->RegisterComponent();
}
#endif

void ALxAIRouteActor::BeginPlay()
{
	Super::BeginPlay();
	if (ULxGameInstanceSubsystem* Subsystem = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
	{
		if (ULxAINavigationRegistry* Registry = Subsystem->GetAINavigationRegistry())
		{
			Registry->RegisterRoute(this);
		}
	}
}

void ALxAIRouteActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULxGameInstanceSubsystem* Subsystem = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
	{
		if (ULxAINavigationRegistry* Registry = Subsystem->GetAINavigationRegistry())
		{
			Registry->UnregisterRoute(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

TArray<FVector> ALxAIRouteActor::GetWorldRoutePoints() const
{
	TArray<FVector> WorldPoints;
	if (!RouteSpline)
	{
		return WorldPoints;
	}
	const int32 PointCount = RouteSpline->GetNumberOfSplinePoints();
	WorldPoints.Reserve(PointCount);
	for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
	{
		WorldPoints.Add(RouteSpline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::World));
	}
	return WorldPoints;
}

bool ALxAIRouteActor::GetWorldRoutePoint(const int32 PointIndex, FVector& OutWorldPoint) const
{
	if (!RouteSpline || PointIndex < 0 || PointIndex >= RouteSpline->GetNumberOfSplinePoints())
	{
		return false;
	}
	OutWorldPoint = RouteSpline->GetLocationAtSplinePoint(PointIndex, ESplineCoordinateSpace::World);
	return true;
}

void ALxAIRouteActor::AddRoutePoint()
{
	SetRoutePointCount(GetRoutePointCount() + 1);
}

int32 ALxAIRouteActor::GetRoutePointCount() const
{
	return RouteSpline ? RouteSpline->GetNumberOfSplinePoints() : 0;
}

void ALxAIRouteActor::SetRoutePointCount(int32 InPointCount)
{
	if (!RouteSpline) return;
	const int32 CurrentCount = GetRoutePointCount();
	const int32 TargetCount = FMath::Max(0, InPointCount);
	if (CurrentCount == TargetCount) return;

	RouteSpline->Modify();
	{
#if WITH_EDITOR
		const TGuardValue<bool> DeferPreview(bChangingRoutePointCount, true);
#endif
		if (TargetCount < CurrentCount)
		{
			for (int32 Index = CurrentCount - 1; Index >= TargetCount; --Index)
				RouteSpline->RemoveSplinePoint(Index, false);
		}
		else
		{
			constexpr auto Space = ESplineCoordinateSpace::Local;
			FVector Position = CurrentCount > 0 ? RouteSpline->GetLocationAtSplinePoint(CurrentCount - 1, Space) : FVector::ZeroVector;
			const FVector Direction = CurrentCount > 1
				? (Position - RouteSpline->GetLocationAtSplinePoint(CurrentCount - 2, Space)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector)
				: FVector::ForwardVector;
			const FVector Step = Direction * 500.00;
			for (int32 Index = CurrentCount; Index < TargetCount; ++Index)
			{
				if (Index > 0) Position += Step;
				RouteSpline->AddSplinePoint(Position, Space, false);
				RouteSpline->SetSplinePointType(Index, ESplinePointType::Linear, false);
			}
		}
	}
#if WITH_EDITORONLY_DATA
	RouteSpline->bSplineHasBeenEdited = true;
#endif
	RouteSpline->UpdateSpline();
}
