#include "LxHingedWindow.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/Interaction/Logic/LxMechanismOperationComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    /** 门窗允许交互的最大距离，单位为米。 */
    constexpr double LeafRangeMeters = 1.00;
}

bool ALxHingedWindow::IsWithinLeafRange(const FVector& Position) const
{
    return IsLeafInReach(WindowLeaf, Position);
}

bool ALxHingedWindow::IsLeafInReach(const UStaticMeshComponent* Leaf, const FVector& Position)
{
    if (!IsValid(Leaf) || !Leaf->GetStaticMesh() || !Leaf->IsVisible()) return false;
    const FTransform& Transform = Leaf->GetComponentTransform();
    const FVector Local = Transform.InverseTransformPosition(Position);
    const FVector Closest = Leaf->GetStaticMesh()->GetBoundingBox().GetClosestPointTo(Local);
    return FVector::DistSquared(Position, Transform.TransformPosition(Closest)) <= FMath::Square(LeafRangeMeters * 100.00);
}

ALxHingedWindow::ALxHingedWindow()
{
    bReplicates = true;
    UStaticMeshComponent* Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
    SetRootComponent(Frame);
    Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
    Hinge->SetupAttachment(Frame);
    WindowLeaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
    WindowLeaf->SetupAttachment(Hinge);
    WindowLeaf->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> FrameMesh(TEXT("/Game/外部资产/模型/静态网格体/SM_Cottage_Window_Frame_01"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> LeafMesh(TEXT("/Game/外部资产/模型/静态网格体/SM_Cottage_Window_Door_01"));
    Frame->SetStaticMesh(FrameMesh.Object);
    WindowLeaf->SetStaticMesh(LeafMesh.Object);
    if (FrameMesh.Object && LeafMesh.Object)
    {
        const FBox FrameBox = FrameMesh.Object->GetBoundingBox();
        const FBox LeafBox = LeafMesh.Object->GetBoundingBox();
        FVector Pivot = LeafBox.GetCenter();
        if (LeafBox.GetSize().X >= LeafBox.GetSize().Y) Pivot.X = LeafBox.Min.X;
        else Pivot.Y = LeafBox.Min.Y;
        Hinge->SetRelativeLocation(FrameBox.GetCenter() - LeafBox.GetCenter() + Pivot);
        WindowLeaf->SetRelativeLocation(-Pivot);
    }
    Operation = CreateDefaultSubobject<ULxMechanismOperationComponent>(TEXT("Operation"));
    Interaction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("Interaction"));
    Interaction->FeatureConfig.bEnableTriggerMechanism = true;
}

void ALxHingedWindow::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    Interaction->bPlayerDrivenRangeDetection = true;
    // 初筛球以根组件为中心，覆盖宽门转动后的远端，最终距离由活动扇复核。
    if (const UStaticMesh* Mesh = WindowLeaf->GetStaticMesh())
    {
        const FBox Bounds = Mesh->GetBoundingBox().TransformBy(WindowLeaf->GetRelativeTransform());
        const double Reach = Bounds.Min.GetAbs().ComponentMax(Bounds.Max.GetAbs()).Size();
        Interaction->AssetInteractionRangeRadius = Hinge->GetRelativeLocation().Size() + Reach + LeafRangeMeters * 100.00;
    }
    if (!Interaction->InteractionTreeAsset)
        Interaction->InteractionTreeAsset = LoadObject<ULxInteractionTreeAsset>(nullptr, TEXT("/Game/项目内容/功能资产/交互配置/窗户/窗户交互.窗户交互"));
}

void ALxHingedWindow::BeginPlay()
{
    Super::BeginPlay();
    Interaction->OnMechanismStateChanged.AddUObject(this, &ThisClass::ApplyState);
    Interaction->OnInteractableOptionsChanged.AddUObject(this, &ThisClass::Synchronize);
    Synchronize();
}

void ALxHingedWindow::ApplyState(ELxMechanismState State)
{
    const FRotator Target(0.00, State == ELxMechanismState::Opened ? 90.00 : 0.00, 0.00);
    Operation->RotateLeaf(Hinge, WindowLeaf, Target, 0.40f);
}

void ALxHingedWindow::Synchronize()
{
    for (auto* Feature : Interaction->GetInteractionFeatures())
    {
        if (const auto* Mechanism = Cast<ULxTriggerMechanismInteractionComponent>(Feature))
        {
            ApplyState(Mechanism->GetMechanismState());
            return;
        }
    }
}

