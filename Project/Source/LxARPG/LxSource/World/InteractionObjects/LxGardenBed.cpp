#include "LxGardenBed.h"
#include "LxHouseControl.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "Net/UnrealNetwork.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"

namespace
{
/** 复用已烘焙的正式网格，作物无需单独生成 Actor。 */
UStaticMesh* GardenMesh(const FString& Name)
{
    return LoadObject<UStaticMesh>(nullptr,*(TEXT("/Game/项目内容/玩家住宅/农田/")+Name+TEXT(".")+Name));
}

/** 返回本季作物的中文名称。 */
FString GardenCropName(int32 Crop)
{
    return Crop==1?TEXT("小麦"):TEXT("胡萝卜");
}
}

ALxGardenBed::ALxGardenBed(const FObjectInitializer& Init) : Super(Init)
{
    bReplicates=true;
    SetMobility(EComponentMobility::Movable);
    Plant=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("作物"));
    Plant->SetupAttachment(GetRootComponent());
    Plant->SetRelativeLocation(FVector(50,50,20));
    Plant->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Plant->SetCanEverAffectNavigation(false);
    Range=CreateDefaultSubobject<USphereComponent>(TEXT("农田范围"));
    Range->SetupAttachment(GetRootComponent());
    Range->SetRelativeLocation(FVector(50,50,20));
    Range->InitSphereRadius(110.00f);
    Range->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Range->SetCollisionObjectType(ECC_WorldDynamic);
    Range->SetCollisionResponseToAllChannels(ECR_Ignore);
    Range->SetGenerateOverlapEvents(false);
    Range->SetCanEverAffectNavigation(false);
    Interaction=CreateDefaultSubobject<ULxInteractableComponent>(TEXT("农田交互"));
    Interaction->bCreateAssetInteractionRange=false;
}

void ALxGardenBed::BeginPlay()
{
    // 每端从农田快照生成轻量菜单，不复制临时交互树。
    Interaction->SetIsReplicated(false);
    Super::BeginPlay();
    Interaction->SetInteractionRangeColliders({Range.Get()});
    RefreshGarden();
}

void ALxGardenBed::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Queue->Cancel(GrowthTimer);
    Super::EndPlay(Reason);
}

void ALxGardenBed::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxGardenBed,View);
}

void ALxGardenBed::UpdateGarden(const FLxGardenState& State)
{
    if(!HasAuthority()) return;
    View.State=State;
    if(auto* House=Cast<ALxPlayerBuilding>(GetOwner()))
    {
        FVector Local=House->GetActorTransform().InverseTransformPosition(Range->GetComponentLocation());
        View.Cell=FIntPoint(FMath::FloorToInt(Local.X/100)+1,FMath::FloorToInt(Local.Y/100)+1);
    }
    View.Stage=255;
    Advance();
}

void ALxGardenBed::Advance()
{
    auto& S=View.State;
    int64 Now=FDateTime::UtcNow().ToUnixTimestamp();
    int32 Left=S.Remaining(Now);
    uint8 Stage=!S.Crop?0:!S.WateredAt?1:Left==0?4:Left>S.Duration()/2?2:3;
    if (auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Queue->Cancel(GrowthTimer);
    if(Stage==2||Stage==3)
    {
        // 半程和成熟时刷新；定期复核 UTC，兼容暂停游戏或世界时间缩放。
        float Delay=FMath::Min(5.00f,float(Stage==2?Left-S.Duration()/2:Left));
        GrowthTimer = GetWorld()->GetSubsystem<ULxWorldScheduler>()->Add(this, FSimpleDelegate::CreateUObject(this, &ThisClass::Advance), Delay, ELxWork::Background, false);
    }
    if(View.Stage==Stage) return;
    View.Stage=Stage;
    View.EpochOffset=double(Now)-GetWorld()->GetTimeSeconds();
    ForceNetUpdate();
    RefreshGarden();
}

FText ALxGardenBed::Describe() const
{
    auto& S=View.State;
    if(!S.Crop) return FText::FromString(TEXT("播种需要一份种子，可向商人购买。浇水一次后，离线也会生长。"));
    FString Crop=GardenCropName(S.Crop);
    if(!S.WateredAt)
        return FText::FromString(FString::Printf(TEXT("%s待浇水。浇水后 %.2f 秒成熟。"),*Crop,double(S.Duration())));
    if(View.Stage==4) return FText::FromString(Crop+TEXT("已成熟。请留出背包空间后收获。"));
    const auto* Clock=GetWorld()->GetGameState();
    double Time=Clock?Clock->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    int64 Now=HasAuthority()?FDateTime::UtcNow().ToUnixTimestamp():int64(Time+View.EpochOffset);
    return FText::FromString(FString::Printf(TEXT("%s生长中，预计剩余 %.2f 秒。"),*Crop,double(S.Remaining(Now))));
}

void ALxGardenBed::RefreshGarden()
{
    // 首包复制可能早于组件初始化。服务端先生成对象，再由管理器指定格号。
    if(!Interaction->HasBegunPlay()||View.Cell==FIntPoint::ZeroValue) return;
    const uint8 Stage=View.Stage;
    const FString Crop=GardenCropName(View.State.Crop);
    if(auto* Soil=GardenMesh(Stage>=2?TEXT("湿土"):TEXT("农田")))
        GetStaticMeshComponent()->SetStaticMesh(Soil);
    if(GetNetMode()!=NM_DedicatedServer)
    {
        FString Name=Stage<=2?FString(TEXT("幼苗")):Crop+(Stage==3?TEXT("生长"):TEXT("成熟"));
        Plant->SetStaticMesh(Stage?GardenMesh(Name):nullptr);
    }

    auto* Tree=NewObject<ULxInteractionTreeAsset>(Interaction,NAME_None,RF_Transient);
    // 节点标识末段固定为操作编号，不依赖动态菜单排序或翻译后的显示文字。
    auto Add=[Tree](int32 Action,const FString& Label)
    {
        auto* Node=NewObject<ULxInteractionTreeNodeData>(Tree);
        Node->NodeId=FGuid(1,0,0,Action);
        Node->PromptText=FText::FromString(Label);
        Node->Type=Action?ELxInteractionActionType::Dialogue:ELxInteractionActionType::Entrance;
        if(Action) Tree->Nodes[0]->Children.Add(Node->NodeId);
        else Tree->Roots.Add(Node->NodeId);
        Tree->Nodes.Add(Node);
        return Node;
    };
    FString Status=Stage==0?FString(TEXT("待播种")):Crop+(Stage==1?TEXT("待浇水"):Stage==4?TEXT("成熟"):TEXT("生长中"));
    Add(0,FString::Printf(TEXT("农田 %d-%d · %s"),View.Cell.X,View.Cell.Y,*Status))->NpcDialogueText=Describe();
    if(Stage==1) Add(3,TEXT("浇水"));
    if(Stage==2||Stage==3) Add(5,TEXT("查看生长进度"));
    if(!IsDirectEntry()) Add(6,TEXT("离开"))->Type=ELxInteractionActionType::InteractionExit;
    Interaction->InteractionTreeAsset=Tree;
    Interaction->InitializeInteractionFeatures();
}

FText ALxGardenBed::DirectPrompt(APawn* Player) const
{
    const auto* PC=Player?Player->GetController():nullptr;
    const auto* Control=PC?PC->FindComponentByClass<ULxHouseControl>():nullptr;
    const int32 Seed=Control?Control->SelectedSeed:0;
    FString Label=View.Stage==4?TEXT("收获")+GardenCropName(View.State.Crop):
        Seed?TEXT("种下")+GardenCropName(Seed)+TEXT("种子"):FString(TEXT("播种"));
    return FText::FromString(FString::Printf(TEXT("%s · 地块 %d-%d"),*Label,View.Cell.X,View.Cell.Y));
}

bool ALxGardenBed::SelectGardenNode(APawn* Player,ULxInteractionNode* Node)
{
    if(!Player||!Interaction->OwnsInteractionNode(Node)) return false;
    int32 Action=Node->GetPersistentNodeID().D;
    if(Action==0 && IsDirectEntry())
    {
        auto* PC=Player->GetController();
        auto* Control=PC?PC->FindComponentByClass<ULxHouseControl>():nullptr;
        if(!Control) return false;
        if(View.Stage==4) Control->ServerGarden(this,4,View.State.Revision);
        else if(Control->SelectedSeed && Control->FindSeed(Control->SelectedSeed))
            Control->ServerGarden(this,Control->SelectedSeed,View.State.Revision);
        else Control->OpenSeeds();
        return true;
    }
    if(Action==0)
    {
        Node->SetNpcDialogueText(Describe());
        return true;
    }
    if(Action<1||Action>5) return false;
    auto* PC=Cast<ALxPlayerController>(Player->GetController());
    auto* Control=PC?PC->FindComponentByClass<ULxHouseControl>():nullptr;
    if(!Control) return false;
    Control->ServerGarden(this,Action,View.State.Revision);
    return true;
}
