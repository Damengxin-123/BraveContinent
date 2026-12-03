#include "LxInteractiveUnitComponent.h"
#include "Components/SceneComponent.h"
#include "Components/ShapeComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"

ULxInteractiveUnitComponent::ULxInteractiveUnitComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    // 固定节点身份配合每个关卡实例独立的 InteractionIDTag，避免重建类型导致库存串档。
    auto* Tree = CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("默认宝箱交互树"));
    auto* Node = CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("打开宝箱节点"));
    Node->NodeId = FGuid(0x73A61C20, 0xA1E94D86, 0xBB704E2B, 0xA45FC111);
    Node->Type = ELxInteractionActionType::TreasureChest;
    Node->PromptText = NSLOCTEXT("InteractiveUnit", "OpenChest", "打开宝箱");
    Node->bCloseInteractionDialogue = true;
    Tree->Features.bEnableTreasureChest = true;
    Tree->Nodes.Add(Node); Tree->Roots.Add(Node->NodeId);
    InteractionTreeAsset = Tree;
    FeatureConfig.bEnableTreasureChest = true;
    FeatureConfig.TreasureChestConfig.ChestRarity = ELxItemRarityType::Ordinary;
}

void ULxInteractiveUnitComponent::BeginPlay()
{
    RefreshInteractionRangeBindings();
    AssetInteractionRangeRadius = FMath::Max(0.10f, InteractionRadiusMeters) * 100.00f;
    Super::BeginPlay();
    RefreshAppearance();
    OnInteractableOptionsChanged.AddUObject(this, &ThisClass::RefreshFeatureBinding);
    RefreshFeatureBinding();
}

void ULxInteractiveUnitComponent::RefreshInteractionRangeBindings()
{
    AActor* Owner = GetOwner();
    if (!Owner) return;
    TArray<UPrimitiveComponent*> Ranges;
    if (!InteractionVolumes.IsEmpty())
    {
        for (const FComponentReference& Reference : InteractionVolumes)
            if (UShapeComponent* Shape = Cast<UShapeComponent>(Reference.GetComponent(Owner)); Shape && Shape->GetOwner() == Owner)
                Ranges.AddUnique(Shape);
    }
    else
    {
        TArray<UShapeComponent*> Shapes; Owner->GetComponents(Shapes);
        for (UShapeComponent* Shape : Shapes)
            if (Shape->ComponentHasTag(TEXT("交互范围"))) Ranges.AddUnique(Shape);
    }
    for (UPrimitiveComponent* Range : Ranges)
    {
        Range->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Range->SetCollisionResponseToAllChannels(ECR_Ignore);
        Range->SetCollisionObjectType(ECC_WorldDynamic);
        if (!bPlayerDrivenRangeDetection) Range->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
        Range->SetGenerateOverlapEvents(!bPlayerDrivenRangeDetection);
        Range->SetCanEverAffectNavigation(false);
    }
    // 显式范围未配置有效对象时也不生成意外的替代球体。
    if (!Ranges.IsEmpty() || !InteractionVolumes.IsEmpty()) bCreateAssetInteractionRange = false;
    SetInteractionRangeColliders(Ranges);
}

void ULxInteractiveUnitComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    OnInteractableOptionsChanged.RemoveAll(this);
    if (BoundChest.IsValid()) BoundChest->OnInteractionStateChanged.RemoveAll(this);
    BoundChest.Reset(); Lid.Reset();
    Super::EndPlay(Reason);
}

void ULxInteractiveUnitComponent::RefreshAppearance()
{
    AssetInteractionRangeRadius = FMath::Max(0.10f, InteractionRadiusMeters) * 100.00f;
    Lid.Reset();
    if (AActor* Owner = GetOwner())
    {
        TArray<USceneComponent*> Components; Owner->GetComponents(Components);
        for (USceneComponent* Component : Components)
            if (Component->GetFName() == LidComponentName) { Lid = Component; break; }
    }
    ApplyLidPose();
}

void ULxInteractiveUnitComponent::RefreshFeatureBinding()
{
    ULxTreasureChestInteractionComponent* Found = nullptr;
    for (auto* Feature : GetInteractionFeatures())
        if ((Found = Cast<ULxTreasureChestInteractionComponent>(Feature))) break;
    if (Found == BoundChest.Get()) return;
    if (BoundChest.IsValid()) BoundChest->OnInteractionStateChanged.RemoveAll(this);
    BoundChest = Found;
    if (Found)
    {
        Found->OnInteractionStateChanged.AddUObject(this, &ThisClass::HandleChestState);
        HandleChestState(Found->GetInteractionState());
        // 已取空的读档状态直接恢复外观，避免等待玩家再次点击。
        if (Found->GetInteractionState() == ELxInteractionDataState::Finished)
        { OpenAlpha = 1.00f; ApplyLidPose(); }
    }
    else
    {
        // 卸载或更换为非宝箱交互树时，解除旧宝箱的开启表现。
        HandleChestState(ELxInteractionDataState::NotInteractable);
    }
}

void ULxInteractiveUnitComponent::HandleChestState(ELxInteractionDataState State)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    const bool bNewTarget = State == ELxInteractionDataState::Interacting || State == ELxInteractionDataState::Finished;
    if (bOpenTarget == bNewTarget) return;
    bOpenTarget = bNewTarget;
    GetOwner()->ForceNetUpdate();
    OnRep_OpenTarget();
}

void ULxInteractiveUnitComponent::OnRep_OpenTarget()
{
    SetComponentTickEnabled(true);
    OnChestOpenChanged(bOpenTarget);
}

void ULxInteractiveUnitComponent::ApplyLidPose()
{
    if (bUseJarOpening) OpenJar(OpenAlpha);
    else OpenBox(OpenAlpha);
}

void ULxInteractiveUnitComponent::OpenBox(float Progress)
{
    if (!Lid.IsValid()) return;
    const float Alpha = FMath::SmoothStep(0.00f, 1.00f, FMath::Clamp(Progress, 0.00f, 1.00f));
    Lid->SetRelativeLocation(ClosedPositionMeters * 100.00);
    Lid->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, OpenRotation.Quaternion(), Alpha));
}

void ULxInteractiveUnitComponent::OpenJar(float Progress)
{
    if (!Lid.IsValid()) return;
    const float P = FMath::Clamp(Progress, 0.00f, 1.00f);
    const float Slide = FMath::SmoothStep(0.00f, 1.00f, FMath::Clamp((P - 0.25f) / 0.50f, 0.00f, 1.00f));
    const float Lift = P < 0.25f ? FMath::SmoothStep(0.00f, 1.00f, P / 0.25f)
        : P > 0.75f ? 1.00f - FMath::SmoothStep(0.00f, 1.00f, (P - 0.75f) / 0.25f) : 1.00f;
    const FVector Position = FMath::Lerp(ClosedPositionMeters, OpenPositionMeters, Slide)
        + FVector(0.00, 0.00, FMath::Max(0.00f, JarLiftMeters) * Lift);
    Lid->SetRelativeLocation(Position * 100.00);
    Lid->SetRelativeRotation(FRotator::ZeroRotator);
}

void ULxInteractiveUnitComponent::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaSeconds, TickType, TickFunction);
    OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, bOpenTarget ? 1.00f : 0.00f, DeltaSeconds, 1.00f / FMath::Max(0.01f, OpenDurationSeconds));
    ApplyLidPose();
    if (FMath::IsNearlyEqual(OpenAlpha, bOpenTarget ? 1.00f : 0.00f)) SetComponentTickEnabled(false);
}

void ULxInteractiveUnitComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ULxInteractiveUnitComponent, bOpenTarget);
}

#if WITH_EDITOR
void ULxInteractiveUnitComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    Super::PostEditChangeProperty(Event);
    RefreshAppearance();
    RefreshInteractionRangeBindings();
}
#endif
