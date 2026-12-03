#include "LxGroundLootActor.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DataTable.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxItemShowInfoConfigFunctionLibrary.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxRarityInfoData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

namespace
{
	/** UE 坐标换算时使用的厘米比例。 */
	constexpr float MetersToCentimeters = 100.00f;
	/** 地面到物品网格最低点的初始悬浮高度。 */
	constexpr float HoverMeters = 0.26f;

	/** 获取同一世界的主机时钟，用于一次性落地表现。 */
	double GetLootServerTime(const UWorld& World)
	{
		if (const AGameStateBase* State = World.GetGameState()) return State->GetServerWorldTimeSeconds();
		return World.GetTimeSeconds();
	}
}

ALxGroundLootActor::ALxGroundLootActor()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.03f;
	PickupRange = CreateDefaultSubobject<USphereComponent>(TEXT("拾取范围"));
	SetRootComponent(PickupRange);
	PickupRange->SetSphereRadius(1.35f * MetersToCentimeters);
	PickupRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupRange->SetCollisionObjectType(ECC_WorldDynamic);
	PickupRange->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupRange->SetGenerateOverlapEvents(false);
	PickupRange->SetCanEverAffectNavigation(false);
	PickupRange->ShapeColor = FColor::Red;

	ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("物品模型"));
	ItemMesh->SetupAttachment(PickupRange);
	ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ItemMesh->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UStaticMeshComponent* Panel = CreateDefaultSubobject<UStaticMeshComponent>(Index == 0
			? TEXT("光柱正面") : TEXT("光柱侧面"));
		Panel->SetupAttachment(PickupRange);
		Panel->SetStaticMesh(Plane.Object);
		Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel->SetCanEverAffectNavigation(false);
		Panel->SetCastShadow(false);
		Panel->SetVisibility(false);
		Panel->SetRelativeRotation(FRotator(0.00f, Index * 90.00f, -90.00f));
		BeamPanels.Add(Panel);
	}

	Interaction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("拾取交互"));
	Interaction->bCreateAssetInteractionRange = false;
	Interaction->FeatureConfig.bEnableItemTransfer = true;
	Interaction->FeatureConfig.ItemTransferConfig.bGroundPickup = true;
	if (HasAnyFlags(RF_ClassDefaultObject) && GetClass() == StaticClass())
	{
		auto* Tree = CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("拾取交互树"));
		auto* Node = CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("拾取节点"));
		Node->NodeId = FGuid(0x4918E42E, 0x4604C2EC, 0x915606AC, 0x1E52BA30);
		Node->Type = ELxInteractionActionType::ItemTransfer;
		Node->PromptText = NSLOCTEXT("GroundLoot", "PickUp", "拾取");
		Node->bCloseInteractionDialogue = true;
		Tree->Features.bEnableItemTransfer = true;
		Tree->Nodes.Add(Node);
		Tree->Roots.Add(Node->NodeId);
		Interaction->InteractionTreeAsset = Tree;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Potion(
		TEXT("/Game/关卡内容V1/主关卡资产/静态网格体/食物/SM_PROP_bottle_03.SM_PROP_bottle_03"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Bundle(
		TEXT("/Game/关卡内容V1/主关卡资产/静态网格体/食物/SM_PROP_sack_01.SM_PROP_sack_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Coin(
		TEXT("/Game/项目内容/美术资产/单体静态网格体/掉落物/金币堆.金币堆"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ore(
		TEXT("/Game/项目内容/美术资产/单体静态网格体/掉落物/矿石.矿石"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Beam(
		TEXT("/Game/项目内容/美术资产/特效资产/特效材质/掉落光柱.掉落光柱"));
	static ConstructorHelpers::FObjectFinder<UDataTable> Rarity(
		TEXT("/Game/项目内容/功能资产/数据表格/可视化表格/稀有度显示信息表.稀有度显示信息表"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Sound(
		TEXT("/Game/项目内容/功能资产/音效/宝箱/破坏掉落.破坏掉落"));
	PotionMesh = Potion.Object;
	BundleMesh = Bundle.Object;
	CoinMesh = Coin.Object;
	OreMesh = Ore.Object;
	BeamMaterial = Beam.Object;
	RarityTable = Rarity.Object;
	DropSound = Sound.Object;
}

ALxGroundLootActor* ALxGroundLootActor::SpawnDrop(AActor& Source, const FLxItemQuote& Item, int32 DropIndex,
	int32 DropCount, bool bPlayDropSound, ULxItemSlotData* PersistentSlot)
{
	UWorld* World = Source.GetWorld();
	if (!Source.HasAuthority() || !World || !World->IsGameWorld() || Item.ItemCount <= 0
		|| !LxItemConfig::GetItemData(Item.ItemIDTag)) return nullptr;

	// 均匀散开并随堆数扩大半径，贴地时排除来源本身。
	const float Angle = FMath::DegreesToRadians(Source.GetActorRotation().Yaw + 65.00f)
		+ 2.00f * UE_PI * DropIndex / FMath::Max(1, DropCount);
	const float RadiusMeters = FMath::Max(0.55f, 0.12f * DropCount);
	const FVector Origin = Source.GetActorLocation();
	const FVector Offset = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.00) * RadiusMeters * MetersToCentimeters;
	FVector Location = Origin + Offset;
	FHitResult Floor;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(LxLootFloor), false, &Source);
	const FCollisionObjectQueryParams FloorObjects(ECC_WorldStatic);
	const FVector Down = FVector::UpVector * (8.00f * MetersToCentimeters);
	const FVector Up = FVector::UpVector * (0.50f * MetersToCentimeters);
	if (World->LineTraceSingleByObjectType(Floor, Location + Up, Location - Down, FloorObjects, Query)
		|| World->LineTraceSingleByObjectType(Floor, Origin + Up, Origin - Down, FloorObjects, Query))
	{
		Location = Floor.ImpactPoint;
	}

	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
	FActorSpawnParameters Params;
	Params.OverrideLevel = Source.GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	ALxGroundLootActor* Drop = World->SpawnActor<ALxGroundLootActor>(StaticClass(), SpawnTransform, Params);
	if (!Drop) return nullptr;
	Drop->PickupItem = Item;
	Drop->bDropped = true;
	Drop->bUsesPersistentSlot = PersistentSlot != nullptr;
	Drop->SourceSlot = PersistentSlot;
	if (bPlayDropSound) Drop->SoundServerTime = static_cast<float>(GetLootServerTime(*World));
	Drop->FinishSpawning(SpawnTransform);
	return Drop;
}

void ALxGroundLootActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	const ULxInteractionTreeAsset* Tree = Interaction->InteractionTreeAsset;
	if (!Tree || Tree->GetOuter() == this)
	{
		// 动态 Actor 本身没有稳定网络路径，其内部资产不能作为复制引用。
		Interaction->InteractionTreeAsset = GetDefault<ALxGroundLootActor>()->Interaction->InteractionTreeAsset;
	}
}

void ALxGroundLootActor::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
		SetNetCullDistanceSquared(FMath::Square(GetDefault<ULxGameSettings>()->DedicatedReplicationDistanceMeters * 100.00f));
	Interaction->SetInteractionRangeColliders({PickupRange});
	OnRep_PickupPresentation();
}

void ALxGroundLootActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (ItemMeshOverride) ItemMesh->SetStaticMesh(ItemMeshOverride);
}

bool ALxGroundLootActor::TransferToBackpack(const ALxBaseCharacter& Character)
{
	ULxCharacterBackpackModule* Backpack = Character.GetCharacterBackpackComponent();
	if (!HasAuthority() || !Backpack || bTransferring || PickupItem.ItemCount <= 0) return false;
	TGuardValue<bool> Guard(bTransferring, true);
	if (bUsesPersistentSlot)
	{
		FText Failure;
		ULxItemTransferTicket* Ticket = LxSafeItemOperations::BeginSafeExtract(SourceSlot.Get(), Failure);
		if (!Ticket || !Backpack->AcceptSafeItem(Ticket, Failure)) return false;
	}
	else if (!Backpack->AddItemList({PickupItem}))
	{
		return false;
	}
	PickupItem.ItemCount = 0;
	return true;
}

void ALxGroundLootActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALxGroundLootActor, PickupItem);
	DOREPLIFETIME(ALxGroundLootActor, bDropped);
	DOREPLIFETIME(ALxGroundLootActor, SoundServerTime);
}

void ALxGroundLootActor::OnRep_PickupPresentation()
{
	Interaction->RefreshInteractionOptions();
	if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;
	const FLxItemInformationBase* Info = LxItemConfig::GetItemData(PickupItem.ItemIDTag);
	UStaticMesh* Mesh = ItemMeshOverride;
	if (!Mesh && Info)
	{
		if (const FLxEquipmentInformation* Equipment = LxItemConfig::GetEquipmentItemMap().Find(PickupItem.ItemIDTag))
		{
			Mesh = Equipment->ResolvedAssetMesh.LoadSynchronous();
			if (const ULxEquipmentVisualDefinition* Visual = !Mesh ? Equipment->VisualDefinition.LoadSynchronous() : nullptr)
				Mesh = Visual->Mesh.LoadSynchronous();
		}
		if (!Mesh)
		{
			static const FGameplayTag OreTag = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.矿石"), false);
			if (PickupItem.ItemIDTag == LxTag_Item_Material_Currency_Gold) Mesh = CoinMesh;
			else if (PickupItem.ItemIDTag.MatchesTag(OreTag)) Mesh = OreMesh;
			else if (Info->ItemType == ELxItemType::Consumable) Mesh = PotionMesh;
			if (!Mesh) Mesh = BundleMesh;
		}
	}
	ItemMesh->SetStaticMesh(Mesh);
	const bool bShowDrop = bDropped && Info && PickupItem.ItemCount > 0;
	if (Mesh && !ItemMeshOverride)
	{
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const float Scale = 0.44f * MetersToCentimeters / FMath::Max(1.00, Bounds.BoxExtent.GetMax() * 2.00);
		ItemMesh->SetRelativeScale3D(FVector(Scale));
	}
	if (Mesh && !bShowDrop)
	{
		const float Bottom = Mesh->GetBounds().GetBox().Min.Z * ItemMesh->GetRelativeScale3D().Z;
		ItemMesh->SetRelativeLocation(FVector(0.00, 0.00, -Bottom));
	}

	FLxRarityInfo Rarity;
	FLinearColor Color(0.72f, 0.76f, 0.85f);
	float HeightMeters = 1.15f;
	if (bShowDrop)
	{
		if (ULxItemShowInfoConfigFunctionLibrary::QueryItemRarityInfoByEnum(Info->ItemRarity, RarityTable, Rarity))
			Color = Rarity.RarityColor;
		HeightMeters += FMath::Clamp(static_cast<int32>(Info->ItemRarity) - 1, 0, 5) * 0.19f;
	}
	for (UStaticMeshComponent* Panel : BeamPanels)
	{
		Panel->SetVisibility(bShowDrop && BeamMaterial != nullptr);
		if (!bShowDrop || !BeamMaterial) continue;
		Panel->SetRelativeScale3D(FVector(0.42f, HeightMeters, 1.00f));
		Panel->SetRelativeLocation(FVector(0.00, 0.00, HeightMeters * 0.50f * MetersToCentimeters));
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Panel->GetMaterial(0));
		if (!Dynamic) Dynamic = Panel->CreateDynamicMaterialInstance(0, BeamMaterial);
		if (Dynamic) Dynamic->SetVectorParameterValue(TEXT("稀有度颜色"), Color);
	}
	SetActorTickEnabled(bShowDrop);
	if (bShowDrop && !bHandledDropSound && SoundServerTime >= 0.00f)
	{
		bHandledDropSound = true;
		if (DropSound && FMath::Abs(GetLootServerTime(*GetWorld()) - SoundServerTime) < 1.20)
			UGameplayStatics::PlaySoundAtLocation(this, DropSound, GetActorLocation());
	}
}

void ALxGroundLootActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UStaticMesh* Mesh = ItemMesh->GetStaticMesh();
	if (!Mesh) return;
	const double Phase = GetWorld()->GetTimeSeconds() + GetActorLocation().X / MetersToCentimeters;
	const double Height = (HoverMeters + 0.04 * FMath::Sin(Phase * 2.10)) * MetersToCentimeters;
	const double Bottom = Mesh->GetBounds().GetBox().Min.Z * ItemMesh->GetRelativeScale3D().Z;
	ItemMesh->SetRelativeLocationAndRotation(FVector(0.00, 0.00, Height - Bottom),
		FRotator(0.00, FMath::Fmod(Phase * 28.00, 360.00), 0.00));
}
