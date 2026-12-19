#include "LxRuneResource.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NativeGameplayTags.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "UObject/ConstructorHelpers.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

/** 采集获得的普通木材。 */
UE_DEFINE_GAMEPLAY_TAG_STATIC(LxWoodMaterial, TEXT("物品.材料.木材"));

ALxRuneResource::ALxRuneResource()
{
    bReplicates = true;
    GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
}

ALxRuneTimber::ALxRuneTimber()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/项目内容/环境/可砍伐树木/模型/白桦树_原形"));
    GetStaticMeshComponent()->SetStaticMesh(Mesh.Object);
    Reward = LxWoodMaterial;
}

ALxRuneVein::ALxRuneVein()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/项目内容/美术资产/单体静态网格体/掉落物/矿石"));
    GetStaticMeshComponent()->SetStaticMesh(Mesh.Object);
    Stock = 6;
}

void ALxRuneResource::BeginPlay()
{
    Super::BeginPlay();
    InitialStock = FMath::Max(1, Stock);
}

void ALxRuneResource::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Queue->Cancel(RestockTimer);
    if (const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld()))
        if (auto* Clock = Global->GetWorldInfoManager()) Clock->OnDayNightChanged.RemoveAll(this);
    Super::EndPlay(Reason);
}

void ALxRuneResource::RestoreStock()
{
    Stock = InitialStock;
    OnStockChanged();
}

void ALxRuneResource::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxRuneResource, Stock);
}

void ALxRuneResource::OnStockChanged()
{
}

bool ALxRuneResource::CanGather(bool bEnhancedGather) const
{
    if (Stock <= 0 || (bRequiresEnhancedGather && !bEnhancedGather)) return false;
    if (bNightOnly)
    {
        const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld());
        const auto* Time = Global ? Global->GetWorldInfoManager() : nullptr;
        if (!Time || !Time->IsNightTime()) return false;
    }
    return true;
}

bool ALxRuneResource::Gather(ALxBaseCharacter* Character, bool bMining, int32 Amount, bool bEnhancedGather)
{
    if (!HasAuthority() || !Character || bGathering || Amount <= 0 || bMining != IsA<ALxRuneVein>()
        || !CanGather(bEnhancedGather)) return false;
    auto* Bag = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    const FGameplayTag Item = Reward.IsValid() ? Reward : FGameplayTag::RequestGameplayTag(TEXT("物品.材料.矿石.赤铁矿"));
    int32 Count = FMath::Min(Stock, Amount);
    const auto* Gatherer = Cast<ALxPlayerCharacter>(Character);
    if (!bMining && Count < Stock && Gatherer && Gatherer->GetCharacterRace() == ELxCharacterRaceType::Elves)
    {
        // 保留整数材料份数，按成功收取的基础份数结算 10% 自然采集增量。
        const float Extra = Count * 0.10f;
        const int32 Whole = FMath::FloorToInt(Extra);
        Count = static_cast<int32>(FMath::Min<int64>(Stock, static_cast<int64>(Count) + Whole + (FMath::FRand() < Extra - Whole ? 1 : 0)));
    }
    TGuardValue<bool> Lock(bGathering, true);
    TArray<FLxItemQuote> Rewards{FLxItemQuote(Item, Count)};
    if (CompanionReward.IsValid() && FMath::FRand() < CompanionRewardChance)
        Rewards.Emplace(CompanionReward, 1);
    if (!Bag || !Bag->AddItemList(Rewards)) return false;
    Stock -= Count;
    OnStockChanged();
    // 材料成功入包后再按照实得份数结算采集经验。
    if (Gatherer)
        if (auto* Data = Gatherer->FindComponentByClass<ULxCharacterDataTransactionComponent>())
            Data->AddProfessionExperienceByType(ELxProfessionType::Gathering, static_cast<float>(Count + Rewards.Num() - 1));
    if (Stock == 0)
    {
        if (FMath::IsFinite(RestockSeconds) && RestockSeconds > 0.00f)
            RestockTimer = GetWorld()->GetSubsystem<ULxWorldScheduler>()->Add(this,
                FSimpleDelegate::CreateUObject(this, &ThisClass::RestoreStock), RestockSeconds, ELxWork::Scene, false);
        else Destroy();
    }
    return true;
}

ALxRuneVeinPickup::ALxRuneVeinPickup()
{
    PickupInteraction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("拾取交互"));
    PickupInteraction->AssetInteractionRangeRadius = 135.00f;
    PickupInteraction->FeatureConfig.bEnableItemTransfer = true;
    if (HasAnyFlags(RF_ClassDefaultObject) && GetClass() == StaticClass())
    {
        auto* Tree = CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("矿晶拾取交互树"));
        auto* Node = CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("拾取矿晶"));
        Node->NodeId = FGuid(0x27FDB129, 0xC5124912, 0xACC40A12, 0xFEA9EDA8);
        Node->Type = ELxInteractionActionType::ItemTransfer;
        Node->PromptText = NSLOCTEXT("RuneResource", "PickUp", "拾取矿晶");
        Node->bCloseInteractionDialogue = true;
        Tree->Features.bEnableItemTransfer = true;
        Tree->Nodes.Add(Node);
        Tree->Roots.Add(Node->NodeId);
        PickupInteraction->InteractionTreeAsset = Tree;
    }
}

void ALxRuneVeinPickup::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    PickupInteraction->InteractionTreeAsset = GetDefault<ALxRuneVeinPickup>()->PickupInteraction->InteractionTreeAsset;
}

void ALxRuneVeinPickup::BeginPlay()
{
    Super::BeginPlay();
    const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld());
    if (auto* Clock = Global ? Global->GetWorldInfoManager() : nullptr; Clock && bNightOnly)
        Clock->OnDayNightChanged.AddUObject(this, &ThisClass::OnStockChanged);
    OnStockChanged();
}

void ALxRuneVeinPickup::OnStockChanged()
{
    const bool bAvailable = CanPickUp();
    if (bWasAvailable != bAvailable)
    {
        bWasAvailable = bAvailable;
        PickupInteraction->RefreshInteractionOptions();
    }
}
