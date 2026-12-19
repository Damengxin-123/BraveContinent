#include "LxHouseFurniture.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxPlayerBuilding.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/Logic/LxWarehouseInteractionComponent.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/Systems/LAN/LxLANPlayerComponent.h"

namespace
{
/** 区分需要独立交互类型的家具。 */
UClass* FurnitureClass(FName Name)
{
    if(Name==TEXT("储物箱")) return ALxHouseChest::StaticClass();
    if(Name==TEXT("室内灯")||Name==TEXT("庭院灯")) return ALxHouseLamp::StaticClass();
    if(Name==TEXT("木椅")||Name==TEXT("长凳")||Name==TEXT("床铺")) return ALxHouseSeat::StaticClass();
    return nullptr;
}

/** 读取已绑定的家具功能模块；客户端网络绑定可能稍晚到达。 */
template<class T> T* FurnitureAction(ULxInteractableComponent* Interaction)
{
    for(auto* Feature:Interaction->GetInteractionFeatures())
        if(auto* Action=Cast<T>(Feature)) return Action;
    return nullptr;
}
}

bool LxHouseFurniture::Handles(FName Kind)
{
    return FurnitureClass(Kind)!=nullptr;
}

AActor* LxHouseFurniture::Spawn(ALxPlayerBuilding* Building,UStaticMesh* Part,const FTransform& Pose,bool bOn)
{
    UClass* Type=Part?FurnitureClass(Part->GetFName()):nullptr;
    if(!Type||!Building||!Building->HasAuthority()) return nullptr;
    FActorSpawnParameters Params;
    Params.Owner=Building;
    auto* Actor=Building->GetWorld()->SpawnActor<AActor>(Type,Pose,Params);
    if(auto* Chest=Cast<ALxHouseChest>(Actor))
    {
        Chest->GetStaticMeshComponent()->SetStaticMesh(Part);
        Chest->GetStaticMeshComponent()->SetIsReplicated(true);
        if(!Chest->Restore()){ Chest->Destroy(); return nullptr; }
    }
    else if(auto* Seat=Cast<ALxHouseSeat>(Actor))
    {
        Seat->Part=Part;
        Seat->RefreshSeat();
    }
    else if(auto* Lamp=Cast<ALxHouseLamp>(Actor))
    {
        Lamp->Part=Part;
        Lamp->Restore(bOn);
    }
    return Actor;
}

bool LxHouseFurniture::CanUse(const AActor* Object,const APawn* Player)
{
    if(!Cast<ALxHouseChest>(Object)&&!Cast<ALxHouseLamp>(Object)) return true;
    auto* House=Cast<ALxPlayerBuilding>(Object->GetOwner());
    auto* PC=Player?Cast<ALxPlayerController>(Player->GetController()):nullptr;
    if(!IsValid(Object)||!IsValid(House)||!PC||!House->Resident.IsValid()||
        House->Resident!=PC->GetSessionCharacterIndex()) return false;
    return !Object->HasAuthority()||House->IndexOf(Object)!=INDEX_NONE;
}

void ALxHouseSeat::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if(auto* Type=LoadClass<ALxRestSeat>(nullptr,TEXT("/Game/项目内容/功能资产/交互对象/休息/休息长椅.休息长椅_C")))
    {
        const auto* Defaults=Type->GetDefaultObject<ALxRestSeat>();
        SitAnimations=Defaults->SitAnimations;
        RestWidgetClass=Defaults->RestWidgetClass;
    }
}

void ALxHouseSeat::RefreshSeat()
{
    if(!Part) return;
    SeatMesh->SetMobility(EComponentMobility::Movable);
    SeatMesh->SetStaticMesh(Part);
    const FName Kind=Part->GetFName();
    SeatYaw=-90.00f;
    SeatPositionMeters=Kind==TEXT("床铺")?FVector(1.00,0.25,0.50):
        FVector(Kind==TEXT("木椅")?0.50:1.00,0.50,0.45);
    if(auto* Actions=FindComponentByClass<ULxInteractableComponent>()) Actions->RefreshInteractionOptions();
}

void ALxHouseSeat::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxHouseSeat,Part);
}

ALxHouseChest::ALxHouseChest(const FObjectInitializer& Init) : Super(Init)
{
    bReplicates=true;
    SetMobility(EComponentMobility::Movable);
    Interaction=CreateDefaultSubobject<ULxInteractableComponent>(TEXT("储物交互"));
    auto* Tree=CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("储物交互树"));
    auto* Node=CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("储物节点"));
    Node->NodeId=FGuid(0xFB24D911,0xDD873C2A,0xBB65D1A5,0x25F94217);
    Node->Type=ELxInteractionActionType::Warehouse;
    Node->PromptText=FText::FromString(TEXT("打开储物箱"));
    Tree->Nodes.Add(Node);
    Tree->Roots.Add(Node->NodeId);
    Tree->Features.bEnableWarehouse=true;
    Interaction->InteractionTreeAsset=Tree;
    Interaction->FeatureConfig.bEnableWarehouse=true;
    Interaction->FeatureConfig.WarehouseConfig.SlotCount=32;
    Interaction->AssetInteractionRangeRadius=200.00f;
}

ULxWarehouseInteractionComponent* ALxHouseChest::Warehouse() const
{
    return FurnitureAction<ULxWarehouseInteractionComponent>(Interaction);
}

bool ALxHouseChest::Restore()
{
    auto* House=Cast<ALxPlayerBuilding>(GetOwner());
    Interaction->InitializeInteractionFeatures();
    auto* Store=Warehouse();
    if(!House||!Store||House->Storage.Num()>Store->GetWarehouseItemSlots().Num()) return false;
    // 只在新建箱子时恢复。记录无效时拒绝创建，原始存档保持不变。
    for(int i=0;i<House->Storage.Num();++i)
    {
        const auto& Record=House->Storage[i];
        if(!Record.ItemIDTag.IsValid()&&Record.ItemCount==0) continue;
        auto* Item=LxItemSaveData::CreateItem(Store,Record);
        auto* Slot=Store->GetWarehouseSlotAt(i);
        if(!Item||!Slot||!Slot->SetItem(Item,false)) return false;
    }
    Store->RefreshWarehouseSlots();
    return true;
}

ALxHouseChest* LxHouseFurniture::ChestOf(UObject* Container)
{
    auto* Store=Cast<ULxWarehouseInteractionComponent>(Container);
    return Store?Cast<ALxHouseChest>(Store->GetOwner()):nullptr;
}

APawn* LxHouseFurniture::ResolveStoragePlayer(UObject* Container)
{
    auto* Pawn = Container ? Container->GetTypedOuter<APawn>() : nullptr;
    const auto* Data = Pawn ? Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
    const auto* Slot = Data ? Data->GetBackpackSlotAt(0) : nullptr;
    return Slot && Slot->GetOuter() == Container && Data->OwnsBackpackSlot(Slot) ? Pawn : nullptr;
}

bool LxHouseFurniture::CommitStorage(UObject* Source,UObject* Target)
{
    auto* Chest=ChestOf(Source);
    if(!Chest){Swap(Source,Target);Chest=ChestOf(Source);}
    if(!Chest) return true;
    auto* House=Cast<ALxPlayerBuilding>(Chest->GetOwner());
    if(!IsValid(House)||!Chest->HasAuthority()||Chest->Warehouse()!=Source) return false;
    auto* Pawn = Source != Target ? ResolveStoragePlayer(Target) : nullptr;
    if(Source!=Target&&(!Pawn||!CanUse(Chest,Pawn))) return false;
    TArray<FLxItemSaveRecord> Snapshot;
    for(auto Slot:Chest->Warehouse()->GetWarehouseItemSlots())
        if(!Slot||!LxItemSaveData::CaptureItem(Slot->GetItem(),Snapshot.AddDefaulted_GetRef())) return false;
    if(!House->SaveStorage(Chest,Snapshot)) return false;
    if(Pawn&&Pawn->GetController())
        if(auto* Session=Pawn->GetController()->FindComponentByClass<ULxLANPlayerComponent>())
            Session->ScheduleHouseSnapshot();
    return true;
}

ALxHouseLamp::ALxHouseLamp(const FObjectInitializer& Init) : Super(Init)
{
    bReplicates=true;
    SetMobility(EComponentMobility::Movable);
    Interaction=CreateDefaultSubobject<ULxInteractableComponent>(TEXT("灯具交互"));
    auto* Tree=CreateDefaultSubobject<ULxInteractionTreeAsset>(TEXT("灯具交互树"));
    auto* Node=CreateDefaultSubobject<ULxInteractionTreeNodeData>(TEXT("开关节点"));
    Node->NodeId=FGuid(0x2B595A0B,0xBA22B201,0x36212560,0xBAB22008);
    Node->Type=ELxInteractionActionType::TriggerMechanism;
    Node->PromptText=FText::FromString(TEXT("切换灯光"));
    Node->bCloseInteractionDialogue=true;
    Tree->Nodes.Add(Node);
    Tree->Roots.Add(Node->NodeId);
    Tree->Features.bEnableTriggerMechanism=true;
    Interaction->InteractionTreeAsset=Tree;
    Interaction->AssetInteractionRangeRadius=200.00f;
    Interaction->FeatureConfig.bEnableTriggerMechanism=true;
    auto& Config=Interaction->FeatureConfig.TriggerMechanismConfig;
    Config.InitialState=ELxMechanismState::Opened;
    for(auto State:{ELxMechanismState::Closed,ELxMechanismState::Opened})
    {
        auto& Entry=Config.StatePromptTexts.AddDefaulted_GetRef();
        Entry.MechanismState=State;
        Entry.PromptText=FText::FromString(State==ELxMechanismState::Closed?TEXT("点灯"):TEXT("熄灯"));
    }
    Light=CreateDefaultSubobject<UPointLightComponent>(TEXT("暖光"));
    Light->SetupAttachment(GetRootComponent());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetLightColor(FLinearColor(1.00f,0.71f,0.40f));
    Light->SetCastShadows(false);
    Light->SetVisibility(false);
}

void ALxHouseLamp::BeginPlay()
{
    Super::BeginPlay();
    Interaction->OnInteractableOptionsChanged.AddUObject(this,&ALxHouseLamp::RefreshLamp);
    RefreshLamp();
}

void ALxHouseLamp::Restore(bool bOn)
{
    Interaction->InitializeInteractionFeatures();
    if(auto* Action=FurnitureAction<ULxTriggerMechanismInteractionComponent>(Interaction))
        Action->SetMechanismState(bOn?ELxMechanismState::Opened:ELxMechanismState::Closed);
    RefreshLamp();
}

bool ALxHouseLamp::SaveSwitch(bool bOn)
{
    auto* House=Cast<ALxPlayerBuilding>(GetOwner());
    return HasAuthority()&&IsValid(House)&&House->SaveLight(this,bOn);
}

void ALxHouseLamp::RefreshLamp()
{
    if(!Part) return;
    auto* Mesh=GetStaticMeshComponent();
    if(Mesh->GetStaticMesh()!=Part) Mesh->SetStaticMesh(Part);
    if(GetNetMode()==NM_DedicatedServer) return;
    bool Outside=Part->GetFName()==TEXT("庭院灯");
    Light->SetRelativeLocation(FVector(50,50,Outside?190:28));
    Light->SetAttenuationRadius(Outside?540.00f:340.00f);
    Light->SetIntensity(Outside?950.00f:450.00f);
    const auto* Action=FurnitureAction<ULxTriggerMechanismInteractionComponent>(Interaction);
    bool On=Action&&Action->GetMechanismState()==ELxMechanismState::Opened;
    Light->SetVisibility(On);
    if(!Glow&&Mesh->GetNumMaterials()>1) Glow=Mesh->CreateDynamicMaterialInstance(1);
    if(Glow) Glow->SetScalarParameterValue(TEXT("亮度"),On?3.00f:0.00f);
}

void ALxHouseLamp::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxHouseLamp,Part);
}
