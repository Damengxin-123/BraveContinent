#include "LxHouseControl.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxGardenBed.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxHouseRaid.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Chat/Logic/LxPlayerChatComponent.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Components/StaticMeshComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/ComboBoxString.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Blueprint/WidgetTree.h"
#include "Materials/MaterialInterface.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "LxSource/Systems/LAN/LxLANPlayerComponent.h"
#include "LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxSource/UI/Manager/LxUIManager.h"

namespace
{
/** 加载住宅蓝图。 */
UClass* HouseClass()
{
    return LoadClass<ALxPlayerBuilding>(nullptr,TEXT("/Game/项目内容/玩家住宅/玩家建筑管理器.玩家建筑管理器_C"));
}
/** 只允许存活且已绑定角色的玩家操作。 */
ALxPlayerCharacter* Builder(ALxPlayerController* PC)
{
    auto* P=PC?Cast<ALxPlayerCharacter>(PC->GetPawn()):nullptr;
    return P&&PC->GetSessionCharacterIndex().IsValid()&&P->FindComponentByClass<ULxCharacterDataTransactionComponent>()&&
        P->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()?P:nullptr;
}
/** 地面起伏控制在地基厚度以内，检查建筑空间和相邻地界。 */
FString Site(UWorld* W,APawn* Pawn,FVector Center,int Step)
{
    if(!Pawn||Center.ContainsNaN()||FVector::Dist(Pawn->GetActorLocation(),Center)>1800)
        return TEXT("请靠近选址中心（18.00 米以内）");
    for(TActorIterator<ALxPlayerBuilding> It(W);It;++It)
    {
        auto Diff=It->GetActorLocation()+FVector(800,800,0)-Center;
        if(FMath::Abs(Diff.X)<1640&&FMath::Abs(Diff.Y)<1640) return TEXT("与已有地块重叠");
    }
    FCollisionQueryParams Q;
    Q.AddIgnoredActor(Pawn);
    if(W->OverlapBlockingTestByChannel(Center+FVector(0,0,1000),FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeBox(FVector(818,818,985)),Q))
        return TEXT("地块被占用或地面不平");
    for(int X=-800;X<=800;X+=Step) for(int Y=-800;Y<=800;Y+=Step)
    {
        FVector P=Center+FVector(X,Y,0);
        FHitResult H;
        if(!W->LineTraceSingleByChannel(H,P+FVector(0,0,16),P-FVector(0,0,16),ECC_Pawn,Q)||
            H.ImpactNormal.Z<.97||!H.GetComponent()||H.GetComponent()->Mobility!=EComponentMobility::Static||
            H.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic||FMath::Abs(H.ImpactPoint.Z-P.Z)>14)
            return TEXT("需要连续平坦的静态地面");
    }
    return {};
}
}

ULxHouseControl::ULxHouseControl()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
}

ALxPlayerBuilding* ULxHouseControl::Home() const
{
    auto ID=CastChecked<ALxPlayerController>(GetOwner())->GetSessionCharacterIndex();
    if(ID.IsValid()) for(TActorIterator<ALxPlayerBuilding> It(GetWorld());It;++It)
        if(It->Resident==ID) return *It;
    return nullptr;
}

void ULxHouseControl::TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Delta,Tick,Fn);
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    if(!Started&&PC->HasAuthority()&&Builder(PC))
    {
        Started=true;
        if(!GetWorld()->GetSubsystem<ULxHouseWorld>()->Restore(HouseClass()))
            UE_LOG(LogTemp,Error,TEXT("住宅存档恢复失败，已暂停建造"));
    }
    if(!PC->IsLocalController()) return;
    if(SeedPanel && (!Builder(PC) || PC->WasInputKeyJustPressed(EKeys::Escape))) CloseSeeds();
    if(SeedPanel && SelectedSeed && !FindSeed(SelectedSeed))
    {
        SelectedSeed=0;
        if(auto* P=Builder(PC)) if(auto* Module=P->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Module->RefreshInteractionOptions();
    }
    if(Panel&&!Builder(PC)) Panel->Close();
    if(!Panel&&PC->WasInputKeyJustPressed(EKeys::B)) Open(false);
}

void ULxHouseControl::EndPlay(EEndPlayReason::Type Reason)
{
    CloseSeeds();
    if(Panel) Panel->Close();
    Super::EndPlay(Reason);
}

void ULxHouseControl::Open(bool Claim)
{
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    if(!PC->IsLocalController()||Panel||!PC->GetPawn()) return;
    if(!Builder(PC)){PC->ClientMessage(TEXT("请先进入已保存的角色"));return;}
    CloseSeeds();
    auto* H=Home();
    if(!H&&!Claim){PC->ClientMessage(TEXT("请靠近住宅，或向商人购买地契并右键使用"));return;}
    if(H&&FVector::Dist(H->GetActorLocation()+FVector(800,800,0),PC->GetPawn()->GetActorLocation())>2200)
    { PC->ClientMessage(TEXT("请靠近住宅中心（22.00 米以内）")); return; }
    auto* Type=LoadClass<ULxHousePanel>(nullptr,TEXT("/Game/项目内容/玩家住宅/建造面板.建造面板_C"));
    if(!Type) return;
    if(auto* Local=ULxLocalPlayerSubsystem::GetFromLocalPlayer(PC->GetLocalPlayer()))
        if(auto* UI=Local->GetUIManager()) UI->CloseTopGameplayWindow();
    Panel=CreateWidget<ULxHousePanel>(PC,Type);
    Panel->Control=this;
    Panel->AddToViewport(1500);
    PC->SetShowMouseCursor(true);
    PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Panel->TakeWidget()));
}

ULxItemBase* ULxHouseControl::FindSeed(int32 Crop) const
{
    auto* P=Cast<ALxPlayerCharacter>(CastChecked<ALxPlayerController>(GetOwner())->GetPawn());
    auto* Bag=P?P->FindComponentByClass<ULxCharacterDataTransactionComponent>():nullptr;
    if(!Bag || (Crop!=1 && Crop!=2)) return nullptr;
    const FName Tag(Crop==1?TEXT("物品.材料.小麦种子"):TEXT("物品.材料.胡萝卜种子"));
    for(const auto& Slot : Bag->GetAllItems())
        if(auto* Item=Slot?Slot->GetItem():nullptr)
            if(Item->ItemIDTag().GetTagName()==Tag) return Item;
    return nullptr;
}

void ULxHouseControl::CloseSeeds()
{
    if(!SeedPanel) return;
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    if(auto* View=GetWorld()->GetGameViewport()) View->RemoveViewportWidgetContent(SeedPanel.ToSharedRef());
    SeedPanel.Reset();
    SelectedSeed=0;
    PC->SetShowMouseCursor(SeedHadCursor);
    PC->SetInputMode(FInputModeGameOnly());
    if(auto* P=Cast<ALxPlayerCharacter>(PC->GetPawn()))
        if(auto* Module=P->FindComponentByClass<ULxCharacterDataTransactionComponent>()) Module->RefreshInteractionOptions();
}

void ULxHouseControl::OpenSeeds()
{
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    auto* View=GetWorld()->GetGameViewport();
    if(SeedPanel || !PC->IsLocalController() || !View) return;
    auto List=SNew(SVerticalBox);
    List->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString(TEXT("播种 · 我的种子")))];
    for(int32 Crop=1; Crop<=2; ++Crop)
    {
        List->AddSlot().AutoHeight().Padding(4)[SNew(SButton).IsFocusable(false)
            .Visibility_Lambda([this,Crop]{return FindSeed(Crop)?EVisibility::Visible:EVisibility::Collapsed;})
            .Text(FText::FromString(Crop==1?TEXT("小麦种子"):TEXT("胡萝卜种子")))
            .OnClicked_Lambda([this,PC,Crop]{
                if(FindSeed(Crop)) SelectedSeed=Crop;
                if(auto* P=Builder(PC)) if(auto* M=P->FindComponentByClass<ULxCharacterDataTransactionComponent>()) M->RefreshInteractionOptions();
                return FReply::Handled();})];
    }
    List->AddSlot().AutoHeight().Padding(4)[SNew(SButton).IsFocusable(false).Text(FText::FromString(TEXT("结束播种")))
        .OnClicked_Lambda([this]{CloseSeeds();return FReply::Handled();})];
    SeedPanel=SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(22)
        [SNew(SBorder).Padding(12).BorderBackgroundColor(FLinearColor(.019f,.069f,.11f,.96f))
        [SNew(SHorizontalBox)+SHorizontalBox::Slot().AutoWidth()[List]
        +SHorizontalBox::Slot().AutoWidth().Padding(16,4)[SNew(STextBlock).WrapTextAt(200).Text_Lambda([this]{
            auto* Item=FindSeed(SelectedSeed);
            if(!Item) return FText::FromString(FindSeed(1)||FindSeed(2)?TEXT("选择种子后，靠近空地按 F 播种。"):TEXT("背包里没有种子，可向商人购买。"));
            FLxGardenState State; State.Crop=SelectedSeed;
            return FText::FromString(FString::Printf(TEXT("%s\n稀有度　%s\n浇水后 %.2f 秒成熟\n%s"),
                *Item->ItemDisplayName().ToString(),*StaticEnum<ELxItemRarityType>()->GetDisplayNameTextByValue(int64(Item->ItemRarity())).ToString(),
                double(State.Duration()),*Item->ItemDisplayDescription().ToString()));
        })]]];
    SeedHadCursor=PC->bShowMouseCursor;
    View->AddViewportWidgetContent(SeedPanel.ToSharedRef(),1400);
    PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    PC->SetShowMouseCursor(true);
}

void ULxHouseControl::ClientResult_Implementation(const FString& Message)
{
    if(Panel) Panel->Report(Message);
}

void ULxHouseControl::ServerClaim_Implementation(FVector Center)
{
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    auto* P=Builder(PC);
    auto* Store=GetWorld()->GetSubsystem<ULxHouseWorld>();
    if(!P||!Store->Ready||Home()) return ClientResult(TEXT("已有住宅或世界尚未就绪"));
    double Now=GetWorld()->GetTimeSeconds();
    if(Now<NextRequest) return ClientResult(TEXT("请稍后重试"));
    NextRequest=Now+.50;
    auto* Bag=P->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    auto Tag=FGameplayTag::RequestGameplayTag(TEXT("物品.消耗品.地契"));
    if(!Bag||LxSafeItemOperations::IsContainerBusy(Bag)||!Bag->CheckHaveItemList({FLxItemQuote(Tag,1)}))
        return ClientResult(TEXT("背包没有可用地契"));
    FString Error=Site(GetWorld(),P,Center,50);
    if(!Error.IsEmpty()) return ClientResult(Error);
    auto* H=GetWorld()->SpawnActor<ALxPlayerBuilding>(HouseClass(),Center+FVector(-800,-800,25),FRotator::ZeroRotator);
    if(!H) return ClientResult(TEXT("创建地块失败"));
    H->Resident=PC->GetSessionCharacterIndex();
    if(!H->Commit()){H->Destroy();return ClientResult(TEXT("保存失败，地契未扣除"));}
    if(!Bag->RemoveItemList({FLxItemQuote(Tag,1)}))
    {
        if(!IFileManager::Get().Delete(*(Store->Directory/(H->Resident.ToString()+TEXT(".a"))))) Store->Ready=false;
        H->Destroy();
        return ClientResult(TEXT("地契无法扣除"));
    }
    if(auto* LAN=PC->FindComponentByClass<ULxLANPlayerComponent>()) LAN->ScheduleHouseSnapshot();
    ClientResult(TEXT("地块已保存，选择地基开始建造"));
}

void ULxHouseControl::ClientHouseNotice_Implementation(const FString& Message)
{
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    if(auto* Chat=PC->GetPlayerChatComponent()) Chat->AddLocalSystemMessage(FText::FromString(Message));
    else PC->ClientMessage(Message);
}

void ULxHouseControl::ServerGarden_Implementation(ALxGardenBed* Bed,int32 Action,int32 Revision)
{
    auto* PC=CastChecked<ALxPlayerController>(GetOwner());
    auto* P=Builder(PC);
    if(!P||!IsValid(Bed)||!GetWorld()->GetSubsystem<ULxHouseWorld>()->Ready)
        return ClientHouseNotice(TEXT("农田尚未就绪"));
    auto* H=Cast<ALxPlayerBuilding>(Bed->GetOwner());
    if(!H||H->Resident!=PC->GetSessionCharacterIndex())
        return ClientHouseNotice(TEXT("只能照料自己的农田"));
    auto* Interaction=Bed->FindComponentByClass<ULxInteractableComponent>();
    if(!Interaction||!Interaction->IsActorInsidePassiveRange(P))
        return ClientHouseNotice(TEXT("请靠近这块农田"));
    double Now=GetWorld()->GetTimeSeconds();
    if(Now<NextRequest) return ClientHouseNotice(TEXT("请稍后重试"));
    NextRequest=Now+.20;
    const int32 Before=H->Revision;
    FString Message=H->Tend(Bed,Action,Revision,P->FindComponentByClass<ULxCharacterDataTransactionComponent>());
    if(H->Revision!=Before&&Action!=3)
        if(auto* LAN=PC->FindComponentByClass<ULxLANPlayerComponent>()) LAN->ScheduleHouseSnapshot();
    ClientHouseNotice(Message);
}

void ULxHouseControl::ServerEdit_Implementation(FLxHousePiece Piece,int32 RemoveIndex,int32 Revision,bool Repair)
{
    auto* P=Builder(CastChecked<ALxPlayerController>(GetOwner()));
    auto* H=Home();
    if(!P||!H||!GetWorld()->GetSubsystem<ULxHouseWorld>()->Ready||H->Revision!=Revision)
        return ClientResult(TEXT("住宅数据未就绪或已更新，请重新选择"));
    if(FVector::Dist(H->GetActorLocation()+FVector(800,800,0),P->GetActorLocation())>2200)
        return ClientResult(TEXT("请靠近住宅中心（22.00 米以内）"));
    double Now=GetWorld()->GetTimeSeconds();
    if(Now<NextRequest) return ClientResult(TEXT("请稍后重试"));
    NextRequest=Now+.20;
    FString Error;
    if(Repair) Error=H->Repair(RemoveIndex);
    else if(RemoveIndex!=-1) Error=H->Remove(RemoveIndex);
    else
    {
        H->SnapSurface(Piece);
        Error=H->Check(Piece);
        if(Error.IsEmpty()&&!H->Place(H->FindPart(Piece.Kind),FVector(Piece.Grid),Piece.Turn*90.f))
            Error=TEXT("放置或保存失败");
    }
    ClientResult(Error.IsEmpty()?TEXT("已保存"):Error);
}
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMeshActor.h"

#if WITH_EDITOR
bool ULxHousePanel::MakeLayout(UObject* Asset)
{
    auto* Tree=FindObject<UWidgetTree>(Asset,TEXT("WidgetTree"));
    if(!Tree) return false;
    auto* Canvas=Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("住宅画布"));
    Tree->RootWidget=Canvas;
    // 靠左居中布局，留出地块视野。
    auto Put=[Canvas](UWidget* W,int X,int Y,int Width,int Height)
    {
        auto* S=Canvas->AddChildToCanvas(W);
        S->SetAnchors(FAnchors(0,.5f));
        S->SetPosition(FVector2D(X,Y-282));
        S->SetSize(FVector2D(Width,Height));
    };
    auto* Bg=Tree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("背景"));
    Bg->SetBrushColor(FLinearColor(.019f,.069f,.11f,.96f));
    Put(Bg,22,0,334,564);
    // 创建标签并设置字号。
    auto Label=[Tree](FName Name,const TCHAR* Text,int Size)
    {
        auto* T=Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);
        T->SetText(FText::FromString(Text));
        auto Font=T->GetFont(); Font.Size=Size; T->SetFont(Font);
        T->SetAutoWrapText(true);
        return T;
    };
    Put(Label(TEXT("标题"),TEXT("住宅  /  地契选址"),21),44,20,290,42);
    Put(Label(TEXT("指引"),TEXT("移动鼠标预览，左键锁定位置。\n右键重选 · Esc 退出"),14),44,70,290,68);
    Put(Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("组件")),44,148,290,45);
    Put(Tree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("高度")),44,205,290,45);
    Put(Label(TEXT("状态"),TEXT("选择平坦空地"),15),44,266,290,90);
    Put(Label(TEXT("反馈"),TEXT(""),13),44,360,290,66);
    // 生成可在蓝图中调整的操作按钮。
    auto Button=[&](const TCHAR* Name,const TCHAR* Text,int X,int Y)
    {
        auto* B=Tree->ConstructWidget<UButton>(UButton::StaticClass(),Name);
        B->SetBackgroundColor(FLinearColor(.05f,.39f,.47f));
        B->AddChild(Label(NAME_None,Text,14));
        Put(B,X,Y,138,45);
    };
    Button(TEXT("旋转"),TEXT("旋转 R"),44,432);
    Button(TEXT("重选"),TEXT("重选"),196,432);
    Button(TEXT("退出"),TEXT("退出"),44,492);
    Button(TEXT("确认"),TEXT("确认 Enter"),196,492);
    return true;
}
#endif

#define HOUSE_WIDGET(T,N) CastChecked<T>(GetWidgetFromName(TEXT(N)))

void ULxHousePanel::NativeConstruct()
{
    Super::NativeConstruct();
    SetIsFocusable(true);
    SetVisibility(ESlateVisibility::Visible);
    HOUSE_WIDGET(UButton,"旋转")->OnClicked.AddUniqueDynamic(this,&ULxHousePanel::Rotate);
    HOUSE_WIDGET(UButton,"确认")->OnClicked.AddUniqueDynamic(this,&ULxHousePanel::Confirm);
    HOUSE_WIDGET(UButton,"退出")->OnClicked.AddUniqueDynamic(this,&ULxHousePanel::Close);
    HOUSE_WIDGET(UButton,"重选")->OnClicked.AddUniqueDynamic(this,&ULxHousePanel::ResetTarget);
    auto* PC=GetOwningPlayer();
    HadCursor=PC->bShowMouseCursor;
    OriginalView=PC->GetViewTarget();
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    if(Camera)
    {
        Camera->SetActorHiddenInGame(false);
        Camera->SetReplicates(false);
        auto* Cam=Camera->GetCameraComponent();
        Cam->bConstrainAspectRatio=false;
        Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
        Cam->SetOrthoWidth(6800);
        Camera->SetActorLocationAndRotation(PC->GetPawn()->GetActorLocation()+FVector(0,-600,4500),FRotator(-90,0,0));
        PC->SetViewTarget(Camera);
    }
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Red=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/玩家住宅/地界红.地界红"));
    for(int i=0;i<6;++i)
    {
        auto* G=NewObject<UStaticMeshComponent>(Camera.Get(),NAME_None,RF_Transient);
        G->SetMobility(EComponentMobility::Movable);
        G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        G->SetCanEverAffectNavigation(false);
        G->SetCastShadow(false);
        if(i<4){G->SetStaticMesh(Cube);G->SetMaterial(0,Red);}
        G->SetVisibility(false);
        G->RegisterComponentWithWorld(GetWorld());
        Ghosts.Add(G);
    }
}

void ULxHousePanel::Close()
{
    RemoveFromParent();
    if(Control) Control->Panel=nullptr;
}

void ULxHousePanel::NativeDestruct()
{
    SetInterior(false);
    for(auto G:Ghosts) if(IsValid(G)) G->DestroyComponent();
    Ghosts.Reset();
    if(auto* PC=GetOwningPlayer())
    {
        if(Camera&&PC->GetViewTarget()==Camera&&OriginalView.IsValid()) PC->SetViewTarget(OriginalView.Get());
        PC->SetShowMouseCursor(HadCursor);
        if(HadCursor) PC->SetInputMode(FInputModeGameAndUI());
        else PC->SetInputMode(FInputModeGameOnly());
    }
    if(IsValid(Camera)) Camera->Destroy();
    Super::NativeDestruct();
}

void ULxHousePanel::Report(const FString& Message)
{
    Pending=false;
    ResetTarget();
    HOUSE_WIDGET(UTextBlock,"反馈")->SetText(FText::FromString(Message));
    OnResult(Message);
}

void ULxHousePanel::ResetTarget(){ Locked=false; Valid=false; }
void ULxHousePanel::Rotate(){ Target.Turn=(Target.Turn+1)%4; Refresh(); }
void ULxHousePanel::Confirm()
{
    Refresh();
    if(Pending||!Locked||!Valid) return;
    Pending=true;
    if(Listed) Control->ServerEdit(Target,Removal,Version,HOUSE_WIDGET(UComboBoxString,"组件")->GetSelectedIndex()==1);
    else Control->ServerClaim(Center);
}

FReply ULxHousePanel::NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
    if(Event.GetKey()==EKeys::Escape||Event.GetKey()==EKeys::B) Close();
    else if(Event.GetKey()==EKeys::R) Rotate();
    else if(Event.GetKey()==EKeys::Enter) Confirm();
    else if(Event.GetKey()==EKeys::H&&Listed){SetInterior(InteriorVersion<0);ResetTarget();}
    else return Super::NativeOnKeyDown(Geometry,Event);
    return FReply::Handled();
}

FReply ULxHousePanel::NativeOnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if(Event.GetEffectingButton()==EKeys::RightMouseButton) ResetTarget();
    if(Event.GetEffectingButton()==EKeys::LeftMouseButton&&
       !HOUSE_WIDGET(UBorder,"背景")->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition()))
    {
        ResetTarget(); Refresh(); Locked=Valid;
    }
    return FReply::Handled().SetUserFocus(TakeWidget());
}

void ULxHousePanel::NativeTick(const FGeometry& Geometry,float Delta)
{
    Super::NativeTick(Geometry,Delta);
    Elapsed+=Delta;
    if(Elapsed>=.08f){Elapsed=0; Refresh();}
}

void ULxHousePanel::SetInterior(bool Enabled)
{
    auto* PC=GetOwningPlayer();
    if(!PC) return;
    for(auto A:Covered) PC->HiddenActors.Remove(A.Get());
    Covered.Reset();
    InteriorVersion=INDEX_NONE;
    auto* H=Enabled&&Control?Control->Home():nullptr;
    if(!H) return;
    InteriorVersion=H->Revision;
    for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)
    {
        if(It->GetOwner()!=H||PC->HiddenActors.Contains(*It)) continue;
        UStaticMesh* M=It->GetStaticMeshComponent()->GetStaticMesh();
        if(!M) continue;
        const auto Name=M->GetName();
        if(!Name.StartsWith(TEXT("青瓦"))&&Name!=TEXT("塔座")&&
            !(Name==TEXT("民用防御塔")&&It->GetActorLocation().Z>H->GetActorLocation().Z+10)) continue;
        PC->HiddenActors.Add(*It);
        Covered.Add(*It);
    }
}

void ULxHousePanel::Refresh()
{
    if(!Control||Ghosts.Num()!=6||Pending) return;
    auto* PC=GetOwningPlayer();
    auto* H=Control->Home();
    auto* Types=HOUSE_WIDGET(UComboBoxString,"组件");
    auto* Height=HOUSE_WIDGET(UComboBoxString,"高度");
    if(!Listed&&H)
    {
        Listed=true;
        ResetTarget();
        HOUSE_WIDGET(UTextBlock,"指引")->SetText(FText::FromString(TEXT("左键锁定 · 右键重选\nH 显隐屋顶 · Esc 退出")));
        Types->AddOption(TEXT("拆除"));
        Types->AddOption(TEXT("查看耐久与修缮"));
        for(auto M:H->Parts) if(M) Types->AddOption(M->GetName());
        Types->SetSelectedOption(TEXT("地基4乘4"));
        for(int i=0;i<=15;++i) Height->AddOption(FString::Printf(TEXT("底部高度   %.2f 米"),double(i)));
        Height->SetSelectedIndex(0);
        if(Camera)
        {
            Camera->GetCameraComponent()->SetOrthoWidth(4400);
            Camera->SetActorLocationAndRotation(H->GetActorLocation()+FVector(-800,320,4400),FRotator(-70,0,0));
        }
    }
    if(Listed&&!H){Close();return;}
    Types->SetVisibility(Listed?ESlateVisibility::Visible:ESlateVisibility::Hidden);
    Height->SetVisibility(Listed?ESlateVisibility::Visible:ESlateVisibility::Hidden);
    FLxHousePiece Preview;
    Preview.Kind=FName(Types->GetSelectedOption());
    const bool Decor=Preview.FurnitureWidth()>0;
    const bool Tower=Preview.Kind==TEXT("民用防御塔");
    const bool Auto=Preview.Kind==TEXT("农田")||Decor;
    if(Auto&&Height->GetSelectedIndex()!=0) Height->SetSelectedIndex(0);
    Height->SetIsEnabled(!Auto&&Types->GetSelectedIndex()>1);
    if(H&&H->Raid)
        HOUSE_WIDGET(UTextBlock,"标题")->SetText(FText::FromString(H->Raid->IsRaiding()?TEXT("住宅 · 怪物来袭"):
            H->Raid->IsWilderness()?TEXT("住宅 · 野外"):TEXT("住宅 · 安全区")));
    FString Choice=Types->GetSelectedOption()+Height->GetSelectedOption();
    if(Choice!=Selection)
    {
        Selection=Choice;
        ResetTarget();
        if(Decor) SetInterior(!Tower);
        else if(Types->GetSelectedIndex()>1) SetInterior(false);
    }
    if(H&&InteriorVersion>=0&&InteriorVersion!=H->Revision) SetInterior(true);
    bool Repair=Listed&&Types->GetSelectedIndex()==1;
    bool Remove=Listed&&(Repair||Types->GetSelectedIndex()==0);
    HOUSE_WIDGET(UButton,"旋转")->SetIsEnabled(Listed&&!Remove);
    FVector Ray,Dir;
    bool Aim=PC->DeprojectMousePositionToWorld(Ray,Dir)&&Dir.Z<-.01;
    FHitResult Hit;
    if(Aim&&!Locked&&(!H||Remove||Decor))
    {
        FCollisionQueryParams Q;
        Q.AddIgnoredActor(PC->GetPawn());
        for(auto A:Covered) if(A.IsValid()) Q.AddIgnoredActor(A.Get());
        const bool Found=GetWorld()->LineTraceSingleByChannel(Hit,Ray,Ray+Dir*200000,ECC_Visibility,Q);
        if(!Decor) Aim=Found;
    }
    FString Error,Info;
    auto* Ghost=Ghosts.Last().Get();
    if(!H)
    {
        if(!Locked&&Aim) Center=Hit.ImpactPoint;
        Info=ULxHouseRaid::IsWildSite(GetWorld(),Center)?TEXT("野外 · 怪物可能袭击"):TEXT("安全区 · 无住宅袭击");
        Info+=TEXT("\n16.00 米见方 · 消耗地契");
        Error=Site(GetWorld(),PC->GetPawn(),Center,200);
    }
    else
    {
        Center=H->GetActorLocation()+FVector(800,800,0);
        if(!Locked)
        {
            Version=H->Revision;
            Removal=-1;
            if(Remove)
            {
                Removal=H->IndexOf(Hit.GetActor());
            }
            else if(Aim)
            {
                Target.Kind=FName(Types->GetSelectedOption());
                int Z=Height->GetSelectedIndex();
                FVector Point=Ray+Dir*((Center.Z+Z*100-Ray.Z)/Dir.Z);
                Target.Grid=FIntVector(((Point-H->GetActorLocation())/100).GridSnap(1.));
                if(Decor)
                {
                    // 桌面和坡面优先按鼠标命中点选格，避免俯视角投影偏移。
                    auto* Part=Cast<UStaticMeshComponent>(Hit.GetComponent());
                    if(Part&&Part->GetStaticMesh()&&Hit.GetActor()->GetOwner()==H&&
                        ((Tower&&Part->GetStaticMesh()->GetName().StartsWith(TEXT("青瓦")))||
                         (Target.CanSitOnTable()&&Part->GetStaticMesh()->GetFName()==TEXT("木桌"))))
                        Point=Hit.ImpactPoint;
                    FVector Local=(Point-H->GetActorLocation())/100;
                    Target.Grid=FIntVector(FMath::FloorToInt(Local.X)+(Target.Turn==1||Target.Turn==2),
                        FMath::FloorToInt(Local.Y)+(Target.Turn>=2),0);
                }
            }
        }
        if(Remove)
        {
            if(!H->Pieces.IsValidIndex(Removal)) Error=TEXT("请指向构件");
            else
            {
                const auto& P=H->Pieces[Removal];
                Info=FString::Printf(TEXT("%s %s · %d/%d"),Repair?TEXT("修缮"):TEXT("拆除"),
                    *P.Kind.ToString(),P.Durability,P.MaxDurability());
                if(Repair&&P.Durability==P.MaxDurability()) Error=TEXT("该构件完好");
                auto* M=H->FindPart(P.Kind);
                if(Ghost->GetStaticMesh()!=M) Ghost->SetStaticMesh(M);
                Ghost->SetWorldTransform(H->PoseOf(P));
                Ghost->SetOverlayMaterial(Ghosts[0]->GetMaterial(0));
            }
        }
        else
        {
            auto* M=H->FindPart(Target.Kind);
            H->SnapSurface(Target);
            Ghost->SetOverlayMaterial(nullptr);
            if(Ghost->GetStaticMesh()!=M) Ghost->SetStaticMesh(M);
            Ghost->SetWorldTransform(H->PoseOf(Target));
            Info=FString::Printf(TEXT("%.2f, %.2f 米 · %d°"),double(Target.Grid.X),double(Target.Grid.Y),Target.Turn*90);
            Error=H->Check(Target);
            if(Decor) Info+=Target.Slope>=0?TEXT(" · 屋顶"):Target.Lift>0?TEXT(" · 桌面"):Target.Lift<0?TEXT(" · 地面"):TEXT(" · 地基");
        }
        if(H->Revision!=Version) Error=TEXT("数据已更新，请重选");
    }
    Ghost->SetVisibility(H&&(!Remove||H->Pieces.IsValidIndex(Removal))&&(Locked||Aim));
    auto* Seat=Ghosts[4].Get();
    const bool Mounted=H&&!Remove&&Target.Slope>=0&&(Locked||Aim);
    if(Mounted)
    {
        if(!Seat->GetStaticMesh()) Seat->SetStaticMesh(ALxPlayerBuilding::TowerSeat());
        Seat->SetWorldTransform(H->SeatPose(Target));
    }
    Seat->SetVisibility(Mounted);
    for(int i=0;i<4;++i)
    {
        auto* G=Ghosts[i].Get();
        int Offset=i%2?800:-800;
        G->SetWorldLocation(Center+FVector(i<2?Offset:0,i<2?0:Offset,35));
        G->SetWorldScale3D(i<2?FVector(.08f,16,.08f):FVector(16,.08f,.08f));
        G->SetVisibility(H||Locked||Aim);
    }
    if(!Locked&&!Aim) Error=TEXT("请指向地面或组件");
    Valid=Error.IsEmpty();
    auto* Status=HOUSE_WIDGET(UTextBlock,"状态");
    Status->SetColorAndOpacity(Valid?FLinearColor(.42f,1,.74f):FLinearColor(1,.52f,.34f));
    Status->SetText(FText::FromString(Info+TEXT("\n")+(Valid?(Locked?TEXT("已锁定，点击确认"):TEXT("左键锁定")):*Error)));
    HOUSE_WIDGET(UButton,"确认")->SetIsEnabled(Valid&&Locked);
}
#undef HOUSE_WIDGET