#include "LxBuildingLeafInteraction.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LxSource/Model/Interaction/Logic/LxMechanismOperationComponent.h"
#include "LxSource/Model/Interaction/Logic/LxTriggerMechanismInteractionComponent.h"

USceneComponent* ULxBuildingLeafInteraction::GetFrame() const
{
    USceneComponent* Hinge = IsValid(Leaf) ? Leaf->GetAttachParent() : nullptr;
    return Hinge && Leaf->GetOwner() == GetOwner() ? Hinge->GetAttachParent() : nullptr;
}

void ULxBuildingLeafInteraction::BeginPlay()
{
    bPlayerDrivenRangeDetection = true;
    if (GetFrame() && Leaf->GetStaticMesh())
    {
        const FBox Bounds = Leaf->GetStaticMesh()->GetBoundingBox().TransformBy(Leaf->GetRelativeTransform());
        const double Reach = Bounds.Min.GetAbs().ComponentMax(Bounds.Max.GetAbs()).Size();
        AssetInteractionRangeRadius = Leaf->GetAttachParent()->GetRelativeLocation().Size() + Reach + 100.00;
    }
    else
    {
        bCreateAssetInteractionRange = false;
    }
    Super::BeginPlay();
    OnMechanismStateChanged.AddUObject(this, &ThisClass::ApplyState);
    OnInteractableOptionsChanged.AddUObject(this, &ThisClass::Synchronize);
    Synchronize();
}

void ULxBuildingLeafInteraction::Synchronize()
{
    for (const auto* Feature : GetInteractionFeatures())
    {
        if (const auto* Mechanism = Cast<ULxTriggerMechanismInteractionComponent>(Feature))
        {
            ApplyState(Mechanism->GetMechanismState());
            return;
        }
    }
}

void ULxBuildingLeafInteraction::ApplyState(ELxMechanismState State)
{
    if (!GetFrame()) return;
    if (auto* Operation = GetOwner()->FindComponentByClass<ULxMechanismOperationComponent>())
    {
        const double Angle = State == ELxMechanismState::Opened ? 90.00 : 0.00;
        Operation->RotateLeaf(Leaf->GetAttachParent(), Leaf, FRotator(0.00, Angle, 0.00), 0.40f);
    }
}
