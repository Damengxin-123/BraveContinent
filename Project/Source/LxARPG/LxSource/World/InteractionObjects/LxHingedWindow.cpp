#include "LxHingedWindow.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/Interaction/Logic/LxMechanismOperationComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ALxHingedWindow::ALxHingedWindow()
{
    bReplicates = true;
    UStaticMeshComponent* Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
    SetRootComponent(Frame);
    Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
    Hinge->SetupAttachment(Frame);
    UStaticMeshComponent* Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
    Leaf->SetupAttachment(Hinge);
    Leaf->SetMobility(EComponentMobility::Movable);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> FrameMesh(TEXT("/Game/外部资产/模型/静态网格体/SM_Cottage_Window_Frame_01"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> LeafMesh(TEXT("/Game/外部资产/模型/静态网格体/SM_Cottage_Window_Door_01"));
    Frame->SetStaticMesh(FrameMesh.Object);
    Leaf->SetStaticMesh(LeafMesh.Object);
    if (FrameMesh.Object && LeafMesh.Object)
    {
        const FBox FrameBox = FrameMesh.Object->GetBoundingBox();
        const FBox LeafBox = LeafMesh.Object->GetBoundingBox();
        FVector Pivot = LeafBox.GetCenter();
        if (LeafBox.GetSize().X >= LeafBox.GetSize().Y) Pivot.X = LeafBox.Min.X;
        else Pivot.Y = LeafBox.Min.Y;
        Hinge->SetRelativeLocation(FrameBox.GetCenter() - LeafBox.GetCenter() + Pivot);
        Leaf->SetRelativeLocation(-Pivot);
    }
    Operation = CreateDefaultSubobject<ULxMechanismOperationComponent>(TEXT("Operation"));
    Interaction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("Interaction"));
    Interaction->FeatureConfig.bEnableTriggerMechanism = true;
}

void ALxHingedWindow::PostInitializeComponents()
{
    Super::PostInitializeComponents();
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
    Operation->RotateComponent(Hinge, Hinge->GetRelativeRotation(), Target, 0.40f);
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

