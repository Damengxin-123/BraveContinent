#include "LxPlayerBuilding.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxGardenBed.h"
#include "LxHouseRaid.h"
#include "LxHouseFurniture.h"
#include "LxSource/Model/Item/Logic/LxSafeItemOperations.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"

void ALxBuildingLeaf::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    auto* Frame = CastChecked<UStaticMeshComponent>(GetRootComponent());
    Frame->SetMobility(EComponentMobility::Movable);
    Frame->SetStaticMesh(nullptr);
    auto* Leaf = CastChecked<UStaticMeshComponent>(GetDefaultSubobjectByName(TEXT("Leaf")));
    Leaf->GetAttachParent()->SetRelativeLocation(FVector::ZeroVector);
    Leaf->SetRelativeLocation(FVector::ZeroVector);
    Leaf->SetStaticMesh(Panel);
    auto* Control = FindComponentByClass<ULxInteractableComponent>();
    Control->InteractionTreeAsset = Actions;
    auto& Prompts = Control->FeatureConfig.TriggerMechanismConfig.StatePromptTexts;
    Prompts.Reset();
    const FString Label = Panel ? Panel->GetName().LeftChop(1) : TEXT("门窗");
    for (auto State : {ELxMechanismState::Closed, ELxMechanismState::Opened})
    {
        auto& Entry = Prompts.AddDefaulted_GetRef();
        Entry.MechanismState = State;
        Entry.PromptText = FText::FromString(FString(State==ELxMechanismState::Closed ? TEXT("打开") : TEXT("关闭")) + Label);
    }
}

ALxPlayerBuilding::ALxPlayerBuilding()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    Raid=CreateDefaultSubobject<ULxHouseRaid>(TEXT("野外袭击"));
    bReplicates = true;
}

bool FLxHousePiece::CanSitOnTable() const
{
    return Kind==TEXT("室内灯")||Kind==TEXT("铁锅")||Kind==TEXT("陶碗")||
        Kind==TEXT("木瓢")||Kind==TEXT("木盆");
}

int32 FLxHousePiece::FurnitureWidth() const
{
    if(Kind==TEXT("木桌")||Kind==TEXT("长凳")||Kind==TEXT("床铺")||Kind==TEXT("衣柜")) return 2;
    return (Kind==TEXT("民用防御塔")||Kind==TEXT("庭院灯")||Kind==TEXT("储物箱")||
        Kind==TEXT("木椅")||CanSitOnTable())?1:0;
}

int32 FLxHousePiece::MaxDurability() const
{
    if(Kind==TEXT("民用防御塔")) return 150;
    if(Kind.ToString().StartsWith(TEXT("地基"))) return 200;
    if(Kind==TEXT("农田")||Kind==TEXT("木栅栏")||FurnitureWidth()) return 60;
    return 100;
}

namespace
{
/** 可直接布置在裸地上的物件。 */
bool CanStandOnGround(FName Kind)
{
    return Kind==TEXT("民用防御塔")||Kind==TEXT("庭院灯");
}

/** 平面转向后的局部正轴。 */
FIntPoint AxisOf(int32 Turn)
{
    static const FIntPoint Axes[]={{1,0},{0,1},{-1,0},{0,-1}};
    return Axes[Turn&3];
}

/** 四分之一圈转向后首格的最小角。 */
FIntPoint FirstCell(const FLxHousePiece& P)
{
    auto Diagonal=AxisOf(P.Turn)+AxisOf(P.Turn+1);
    return {P.Grid.X+FMath::Min(0,Diagonal.X),P.Grid.Y+FMath::Min(0,Diagonal.Y)};
}

/** 单位边两端的底高、顶高。 */
struct FHouseEdge
{
    FIntPoint A,B; // 平面端点
    double Low,High,EndLow,EndHigh; // 两端的高度（米）
};

/** 结构占用的水平格和竖直边。 */
struct FHouseShape
{
    TArray<FIntPoint> Cells; // 地基或坡面投影
    TArray<FHouseEdge> Edges; // 墙线或屋顶边
    bool Floor,Roof,Fence,Triangle,Bed; // 支撑类别
    int Z; // 起始层
    FName Kind; // 原始类型
    bool Decor; // 家具或塔，不作为墙体支点
    int32 Slope,Turn; // 支座和构件本身的朝向
    float Lift; // 基础面以上高度
    FBox Swing{ForceInit}; // 门窗向局部正侧开启所需的空间
    FBox WallBounds{ForceInit}; // 墙或栅栏的实体范围
    /** 由正式网格尺寸生成逻辑轮廓。 */
    FHouseShape(const FLxHousePiece& P,const UStaticMesh* Mesh)
    {
        FString N=P.Kind.ToString();
        Kind=P.Kind;
        Slope=P.Slope;
        Turn=P.Turn;
        Lift=P.Lift;
        Decor=P.FurnitureWidth()>0;
        Floor=N.StartsWith(TEXT("地基"));
        Roof=N.StartsWith(TEXT("青瓦"));
        Fence=N==TEXT("木栅栏");
        Triangle=N==TEXT("斜墙");
        Bed=N==TEXT("农田");
        Z=P.Grid.Z;
        FVector Size=Mesh->GetBoundingBox().GetSize()/100;
        auto X=AxisOf(P.Turn),Y=AxisOf(P.Turn+1);
        FIntPoint Start(P.Grid.X,P.Grid.Y);
        int W=FMath::RoundToInt(Size.X);
        if(Decor)
        {
            for(int i=0;i<P.FurnitureWidth();++i) Cells.Add(FirstCell(P)+X*i);
            FTransform Local(FRotator(0,P.Turn*90.,0),FVector(P.Grid)+FVector(0,0,P.Lift),FVector(.01));
            WallBounds=Mesh->GetBoundingBox().TransformBy(Local).ExpandBy(-.002);
            return;
        }
        if(Bed)
        {
            const FIntPoint End=Start+X+Y;
            const FIntPoint Cell(FMath::Min(Start.X,End.X),FMath::Min(Start.Y,End.Y));
            Cells.Add(Cell);
            // 土块不承重。给成熟作物预留高度，允许相邻农田连续铺设。
            WallBounds=FBox(FVector(Cell.X+.005,Cell.Y+.005,0),FVector(Cell.X+.995,Cell.Y+.995,1.20));
            return;
        }
        if(!Roof&&!Floor)
        {
            FTransform Local(FRotator(0,P.Turn*90.,0),FVector(P.Grid));
            WallBounds=FBox(FVector(.01,-.09,.01),FVector(W-.01,.09,Size.Z-.01)).TransformBy(Local);
            const bool Window=N==TEXT("木窗墙");
            if(Window||N==TEXT("大门墙")||N==TEXT("小门墙"))
            {
                const double Width=Window?1.25:W*.50;
                const double Left=(W-Width)*.50;
                Swing=FBox(FVector(Left-.03,-.08,Window?1.01:.01),
                    FVector(Left+Width,.03+Width,W==4?2.49:2.24)).TransformBy(Local);
            }
        }
        for(int i=0;i<W;++i)
        {
            auto A=Start+X*i, B=A+X;
            if(Floor||Roof)
                for(int j=0;j<FMath::RoundToInt(Size.Y);++j)
                {
                    auto C=A+Y*j,D=C+X+Y;
                    Cells.Emplace(FMath::Min(C.X,D.X),FMath::Min(C.Y,D.Y));
                }
            if(Roof)
            {
                double H=Z+i;
                Edges.Add({A,A+Y,H,H+.14,H,H+.14});
                for(auto Offset:{FIntPoint::ZeroValue,Y})
                    Edges.Add({A+Offset,B+Offset,H,H+.14,H+1,H+1.14});
                if(i==W-1) Edges.Add({B,B+Y,H+1,H+1.14,H+1,H+1.14});
            }
            else if(!Floor)
            {
                double H=Z+FMath::RoundToInt(Size.Z);
                Edges.Add({A,B,double(Z),Triangle?double(Z):H,double(Z),H});
            }
        }
    }
};

/** 按顺序复验，拆除不能让后建的结构失去支点。 */
FString ValidateShape(const FHouseShape& S,const TArray<FHouseShape>& Prior,int Limit)
{
    if((S.Floor||S.Fence)&&S.Z!=0) return TEXT("地基和栅栏放在零层");
    if(S.Bed&&S.Z!=0) return TEXT("农田只能铺在地基顶面");
    if(S.Decor&&S.Z!=0) return TEXT("家具与防御塔自动选择支撑面");
    bool Mounted=S.Slope<0&&S.Lift<=0;
    for(const auto& O:Prior)
    {
        if(!S.Decor&&!O.Decor) continue;
        if(S.Kind==TEXT("储物箱")&&O.Kind==S.Kind) return TEXT("每户可放置一个储物箱");
        if(S.WallBounds.IsValid&&O.WallBounds.IsValid&&S.WallBounds.Intersect(O.WallBounds))
            return TEXT("陈设与已有组件重叠");
        if(S.Decor&&O.Kind==TEXT("木桌")&&FMath::IsNearlyEqual(S.Lift,.80f)&&O.Cells.Contains(S.Cells[0]))
            Mounted=true;
        const auto& Item=S.Decor?S:O;
        const auto& Other=S.Decor?O:S;
        for(auto Cell:Item.Cells)
        {
            int32 At=Other.Cells.IndexOfByKey(Cell);
            if(At<0) continue;
            if(Other.Floor&&Item.Lift<0) return TEXT("地面已有构件，请先移走");
            if(!Other.Roof) continue;
            if(Item.Slope>=0)
            {
                if(S.Decor&&Other.Turn==Item.Slope&&FMath::IsNearlyEqual(Item.Lift,Other.Z+At+1.14f))
                    Mounted=true;
            }
            else if(Item.WallBounds.Max.Z>Other.Z+At)
                return TEXT("陈设与屋顶重叠");
        }
    }
    if(S.Decor&&!Mounted) return TEXT("缺少桌面或屋顶支座");
    for(const auto& O:Prior)
    {
        if(!S.Bed&&!O.Bed) continue;
        if(S.WallBounds.IsValid&&O.WallBounds.IsValid&&S.WallBounds.Intersect(O.WallBounds))
            return TEXT("农田与组件重叠，请留出空位");
        if((S.Roof&&S.Cells.Contains(O.Cells[0]))||(O.Roof&&O.Cells.Contains(S.Cells[0])))
            return TEXT("农田需要露天空地");
    }
    TSet<FIntPoint> Base;
    for(auto& O:Prior)
        if((S.Swing.IsValid&&O.WallBounds.IsValid&&S.Swing.Intersect(O.WallBounds))||
           (O.Swing.IsValid&&S.WallBounds.IsValid&&O.Swing.Intersect(S.WallBounds))||
           (O.Swing.IsValid&&S.Swing.IsValid&&O.Swing.Intersect(S.Swing)))
            return TEXT("请留出门窗开启空间");
    for(auto& O:Prior) if(O.Floor) for(auto C:O.Cells) Base.Add(C);
    for(auto C:S.Cells)
    {
        if(C.X<0||C.Y<0||C.X>=Limit||C.Y>=Limit) return TEXT("超出地界");
        if(Base.Contains(C)==S.Floor&&!(S.Decor&&S.Lift<0&&CanStandOnGround(S.Kind)))
            return S.Floor?TEXT("地基重叠"):TEXT("下方缺少地基");
        if(S.Roof) for(auto& O:Prior)
            if(O.Roof&&O.Cells.Contains(C)) return TEXT("屋顶投影重叠");
    }
    for(int i=0;i<S.Edges.Num();++i)
    {
        const auto& E=S.Edges[i];
        FIntPoint C(FMath::Min(E.A.X,E.B.X),FMath::Min(E.A.Y,E.B.Y));
        FIntPoint D=C-(E.A.X==E.B.X?FIntPoint(1,0):FIntPoint(0,1));
        if(!Base.Contains(C)&&!Base.Contains(D)) return TEXT("下方缺少地基");
        bool Supported=S.Roof?i!=0:S.Z==0;
        for(auto& O:Prior) for(auto F:O.Edges)
        {
            if(E.A==F.B&&E.B==F.A)
            {
                Swap(F.A,F.B); Swap(F.Low,F.EndLow); Swap(F.High,F.EndHigh);
            }
            if(E.A!=F.A||E.B!=F.B) continue;
            if(S.Roof&&O.Roof)
            {
                if(i==0&&F.Low==S.Z&&F.EndLow==S.Z&&O.Z<S.Z &&
                    O.Edges.Last().Low==S.Z) Supported=true;
                continue;
            }
            if(!((E.High<=F.Low&&E.EndHigh<=F.EndLow)||(F.High<=E.Low&&F.EndHigh<=E.EndLow)))
                return TEXT("组件相互穿插");
            if(!O.Roof&&!O.Fence&&F.High==E.Low&&F.EndHigh==E.EndLow) Supported=true;
        }
        if(!Supported) return S.Roof?TEXT("坡底需要墙顶或相接的坡顶"):TEXT("墙底需要连续承托");
    }
    // 两片完整墙不能在内部十字相穿，端点允许转角和丁字连接。
    if(!S.Roof) for(auto& O:Prior) if(!O.Roof)
        for(int i=1;i<S.Edges.Num();++i) for(int j=1;j<O.Edges.Num();++j)
        {
            auto E=S.Edges[i],F=O.Edges[j];
            if(E.A==F.A&&E.Low<F.High&&F.Low<E.High) return TEXT("墙体交叉");
        }
    return {};
}
}

void ALxPlayerBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxPlayerBuilding,Resident);
    DOREPLIFETIME(ALxPlayerBuilding,Revision);
    DOREPLIFETIME(ALxPlayerBuilding,Pieces);
}

UStaticMesh* ALxPlayerBuilding::FindPart(FName Kind) const
{
    for(auto M:Parts) if(M&&M->GetFName()==Kind) return M.Get();
    return nullptr;
}

FTransform ALxPlayerBuilding::PoseOf(const FLxHousePiece& P) const
{
    return FTransform(FRotator(0,P.Turn*90.,0),(FVector(P.Grid)+FVector(0,0,P.Lift))*100)*GetActorTransform();
}

FTransform ALxPlayerBuilding::SeatPose(const FLxHousePiece& P) const
{
    auto T=PoseOf(P);
    FVector Center=T.TransformPosition(FVector(50,50,0));
    T.SetRotation(GetActorQuat()*FRotator(0,P.Slope*90.,0).Quaternion());
    T.SetLocation(Center-T.TransformVector(FVector(50,50,0)));
    return T;
}

UStaticMesh* ALxPlayerBuilding::TowerSeat()
{
    return LoadObject<UStaticMesh>(nullptr,TEXT("/Game/项目内容/玩家住宅/陈设/塔座.塔座"));
}

/** 采样占地中心和四角，选择最矮点，避免柱脚悬空。 */
static bool SampleFoot(const ALxPlayerBuilding* H,FIntPoint C,float& Height)
{
    float Low=0,High=-1;
    for(auto Point:{FVector2D(.5,.5),FVector2D(.15,.15),FVector2D(.15,.85),FVector2D(.85,.15),FVector2D(.85,.85)})
    {
        FVector Top=H->GetActorTransform().TransformPosition(FVector((C.X+Point.X)*100,(C.Y+Point.Y)*100,-6));
        FHitResult Hit;
        if(!H->GetWorld()->LineTraceSingleByChannel(Hit,Top,Top-FVector(0,0,43),ECC_Pawn)||
            !Hit.GetComponent()||Hit.GetComponent()->Mobility!=EComponentMobility::Static||
            Hit.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic||Hit.ImpactNormal.Z<.97) return false;
        float Z=float((Hit.ImpactPoint.Z-H->GetActorLocation().Z)/100);
        Low=FMath::Min(Low,Z);
        High=FMath::Max(High,Z);
    }
    Height=Low;
    return High-Low<=.12f;
}

void ALxPlayerBuilding::SnapSurface(FLxHousePiece& P) const
{
    P.Lift=0;
    P.Slope=-1;
    // 客户端提交的高度、支座及耐久不能作为权威数据。
    if(P.Turn<0||P.Turn>3||P.Grid.X<0||P.Grid.Y<0||P.Grid.X>Side||P.Grid.Y>Side||
        (!CanStandOnGround(P.Kind)&&!P.CanSitOnTable())) return;
    const FIntPoint C=FirstCell(P);
    bool Paved=false;
    for(const auto& Existing:Pieces)
    {
        const auto N=Existing.Kind.ToString();
        if(!N.StartsWith(TEXT("地基"))&&!N.StartsWith(TEXT("青瓦"))&&Existing.Kind!=TEXT("木桌")) continue;
        auto* M=FindPart(Existing.Kind);
        if(!M) continue;
        FHouseShape S(Existing,M);
        int32 At=S.Cells.IndexOfByKey(C);
        if(At<0) continue;
        if(S.Floor) Paved=true;
        if(S.Roof&&P.Kind==TEXT("民用防御塔"))
        {
            P.Lift=S.Z+At+1.14f;
            P.Slope=Existing.Turn;
            return;
        }
        if(S.Kind==TEXT("木桌")&&P.CanSitOnTable()){ P.Lift=.80f; return; }
    }
    if(!Paved&&CanStandOnGround(P.Kind))
    {
        P.Lift=-.25f;
        SampleFoot(this,C,P.Lift);
    }
}

FString ALxPlayerBuilding::Check(const FLxHousePiece& P,bool Scene) const
{
    UStaticMesh* M=FindPart(P.Kind);
    if(!M||P.Turn<0||P.Turn>3||P.Grid.Z<0||P.Grid.Z>15||P.Grid.X<0||P.Grid.Y<0||
        P.Grid.X>Side||P.Grid.Y>Side||Pieces.Num()>=512||!FMath::IsFinite(P.Lift)||
        P.Slope< -1||P.Slope>3) return TEXT("超出地块或组件上限");
    FHouseShape Shape(P,M);
    TArray<FHouseShape> Prior;
    for(auto& O:Pieces) Prior.Emplace(O,FindPart(O.Kind));
    FString Error=ValidateShape(Shape,Prior,int(Side));
    if(!Scene||!Error.IsEmpty()) return Error;
    auto Pose=PoseOf(P);
    FBox Box=M->GetBoundingBox();
    if(Shape.Floor) Box.Min.Z=-6;
    if(Shape.Bed) Box.Max.Z=120;
    if(P.Lift<0)
    {
        float Ground=0;
        if(!SampleFoot(this,FirstCell(P),Ground)) return TEXT("请找平稳的塔基或灯柱落点");
        Box.Min.Z=12;
    }
    FCollisionQueryParams Query;
    if(Shape.Floor)
    {
        // 选址后地形可能变化，逐格复查地基底部。
        for(auto C:Shape.Cells)
        {
            FVector Top=GetActorTransform().TransformPosition(FVector(C.X*100+50,C.Y*100+50,-6));
            FHitResult Ground;
            if(!GetWorld()->LineTraceSingleByChannel(Ground,Top,Top-FVector(0,0,43),ECC_Pawn,Query)||
                !Ground.GetComponent()||Ground.GetComponent()->Mobility!=EComponentMobility::Static||
                Ground.GetComponent()->GetCollisionObjectType()!=ECC_WorldStatic||Ground.ImpactNormal.Z<.97)
                return TEXT("地基下方没有稳定地面");
        }
    }
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByChannel(Hits,Pose.TransformPosition(Box.GetCenter()),Pose.GetRotation(),
        ECC_Pawn,FCollisionShape::MakeBox(Box.GetExtent()-FVector(0.5)),Query);
    for(auto& Hit:Hits)
        if(Hit.bBlockingHit&&Hit.GetActor()&&Hit.GetActor()->GetOwner()!=this)
            return TEXT("位置被角色或场景物体占用");
    return {};
}

AActor* ALxPlayerBuilding::Place(UStaticMesh* Part,FVector Position,float Angle)
{
    if(!HasAuthority()||!Part||!Parts.Contains(Part)||Position.ContainsNaN()||
        Position.GetAbsMax()>129||!FMath::IsFinite(Angle)) return nullptr;
    FLxHousePiece P;
    P.Kind=Part->GetFName();
    P.Grid=FIntVector(Position.GridSnap(1.0));
    P.Turn=FMath::RoundToInt(FRotator::ClampAxis(Angle)/90.f)%4;
    SnapSurface(P);
    P.Durability=P.MaxDurability();
    return Install(P);
}

AActor* ALxPlayerBuilding::Install(const FLxHousePiece& P)
{
    if(!Check(P,!Replaying).IsEmpty()) return nullptr;
    auto* Part=FindPart(P.Kind);
    // 标准结构件和塔座走相同的网格复制流程。
    auto SpawnMesh=[this](UStaticMesh* M,const FTransform& Pose,bool Farm)->AActor*
    {
        if(!M) return nullptr;
        FActorSpawnParameters Params;
        Params.Owner=this;
        auto* Piece=GetWorld()->SpawnActor<AStaticMeshActor>(
            Farm?ALxGardenBed::StaticClass():AStaticMeshActor::StaticClass(),Pose,Params);
        if(!Piece) return nullptr;
        Piece->SetMobility(EComponentMobility::Movable);
        Piece->GetStaticMeshComponent()->SetStaticMesh(M);
        Piece->GetStaticMeshComponent()->SetIsReplicated(!Farm);
        Piece->SetReplicates(true);
        return Piece;
    };
    auto* Piece=LxHouseFurniture::Handles(P.Kind)?
        LxHouseFurniture::Spawn(this,Part,PoseOf(P),P.bLightOn):
        SpawnMesh(Part,PoseOf(P),P.Kind==TEXT("农田"));
    if(!Piece) return nullptr;
    Built.Add(Piece);
    Pieces.Add(P);
    if(auto* Bed=Cast<ALxGardenBed>(Piece)) Bed->UpdateGarden(P.Garden);
    bool Complete=true;
    if(P.Slope>=0)
    {
        if(auto* Seat=SpawnMesh(TowerSeat(),SeatPose(P),false)) Fitted.Add(Piece,Seat);
        else Complete=false;
    }
    if(Resident.IsValid()&&Panels.Contains(P.Kind)&&!Fit(Piece)) Complete=false;
    if(!Complete||(Resident.IsValid()&&!Replaying&&!Commit()))
    {
        if(auto* Extra=Fitted.FindRef(Piece)) Extra->Destroy();
        Fitted.Remove(Piece);
        Piece->Destroy();
        Built.Pop(); Pieces.Pop();
        return nullptr;
    }
    return Piece;
}

AActor* ALxPlayerBuilding::ActorAt(int32 Index) const
{
    return Built.IsValidIndex(Index)?Built[Index].Get():nullptr;
}

int32 ALxPlayerBuilding::IndexOf(const AActor* Actor) const
{
    if(!IsValid(Actor)||Actor->GetOwner()!=this) return INDEX_NONE;
    if(HasAuthority())
    {
        if(auto Key=Fitted.FindKey(const_cast<AActor*>(Actor))) Actor=*Key;
        return Built.IndexOfByKey(Actor);
    }
    // 客户端根据同步的类型与变换定位；湿土和附属件也属于原记录。
    const auto* Mesh=Actor->FindComponentByClass<UStaticMeshComponent>();
    for(int32 i=0;i<Pieces.Num();++i)
    {
        const auto& P=Pieces[i];
        if(Mesh&&PoseOf(P).Equals(Actor->GetTransform(),.10)&&
            (FindPart(P.Kind)==Mesh->GetStaticMesh()||(P.Kind==TEXT("农田")&&Actor->IsA<ALxGardenBed>()))) return i;
        if(P.Slope>=0&&Mesh&&Mesh->GetStaticMesh()==TowerSeat()&&SeatPose(P).Equals(Actor->GetTransform(),.10)) return i;
        if(Actor->IsA<ALxBuildingLeaf>()&&Panels.Contains(P.Kind)&&Actor->IsA(Panels.FindRef(P.Kind)))
            if(const auto* Socket=FindPart(P.Kind)->FindSocket(TEXT("铰链")))
                if(PoseOf(P).TransformPosition(Socket->RelativeLocation).Equals(Actor->GetActorLocation(),.10)) return i;
    }
    return INDEX_NONE;
}

bool ALxPlayerBuilding::SaveStorage(AActor* Chest,const TArray<FLxItemSaveRecord>& Slots)
{
    const int32 Index=IndexOf(Chest);
    if(!HasAuthority()||Replaying||!Pieces.IsValidIndex(Index)||Pieces[Index].Kind!=TEXT("储物箱")) return false;
    auto Old=MoveTemp(Storage);
    Storage=Slots;
    if(Commit()) return true;
    Storage=MoveTemp(Old);
    return false;
}

bool ALxPlayerBuilding::SaveLight(AActor* Lamp,bool On)
{
    const int32 Index=IndexOf(Lamp);
    if(!HasAuthority()||Replaying||!Pieces.IsValidIndex(Index)) return false;
    auto& P=Pieces[Index];
    if(P.Kind!=TEXT("庭院灯")&&P.Kind!=TEXT("室内灯")) return false;
    if(P.bLightOn==On) return true;
    P.bLightOn=On;
    if(Commit()) return true;
    P.bLightOn=!On;
    return false;
}

FString ALxPlayerBuilding::Remove(int32 Index)
{
    return Erase(Index,false);
}

FString ALxPlayerBuilding::Erase(int32 Index,bool Cascade)
{
    if(LxSafeItemOperations::IsContainerBusy(this)) return TEXT("住宅正在结算，请稍后重试");
    if(!HasAuthority()||!Built.IsValidIndex(Index)) return TEXT("未选中组件");
    if(!Cascade&&Pieces[Index].Garden.Crop!=0) return TEXT("请先收获作物再拆除农田");
    TArray<FHouseShape> Prior;
    TArray<int32> Lost{Index};
    for(int i=0;i<Pieces.Num();++i)
    {
        if(i==Index) continue;
        FHouseShape S(Pieces[i],FindPart(Pieces[i].Kind));
        if(i>Index&&!ValidateShape(S,Prior,int(Side)).IsEmpty())
        {
            if(!Cascade) return TEXT("请先拆除上方依赖的组件");
            Lost.Add(i);
            continue;
        }
        Prior.Add(MoveTemp(S));
    }
    // 按同一版本保存全部倒塌构件，提交后才撤下实例。库存不依附箱体。
    auto Old=Pieces;
    for(int i=Lost.Num()-1;i>=0;--i) Pieces.RemoveAt(Lost[i]);
    if(!Commit()){Pieces=MoveTemp(Old);return TEXT("存档失败，已取消移除");}
    TArray<AActor*> Removed;
    for(int i=Lost.Num()-1;i>=0;--i)
    {
        auto* Piece=Built[Lost[i]].Get();
        if(auto* Extra=Fitted.FindRef(Piece)) Removed.Add(Extra);
        Fitted.Remove(Piece);
        Removed.Add(Piece);
        Built.RemoveAt(Lost[i]);
    }
    for(auto* Actor:Removed) if(IsValid(Actor)) Actor->Destroy();
    return {};
}

bool ALxPlayerBuilding::DamagePart(int32 Index,int32 Damage,bool Trampled)
{
    if(!HasAuthority()||!Pieces.IsValidIndex(Index)||Damage<0||LxSafeItemOperations::IsContainerBusy(this))
        return false;
    auto& P=Pieces[Index];
    if(Damage>=P.Durability) return Erase(Index,true).IsEmpty();
    bool Clear=Trampled&&P.Garden.Crop!=0&&P.Kind==TEXT("农田");
    if(!Damage&&!Clear) return false;
    const auto Old=P;
    P.Durability-=Damage;
    if(Clear)
    {
        P.Garden.Crop=0;
        P.Garden.WateredAt=0;
        ++P.Garden.Revision;
    }
    if(!Commit()){P=Old;return false;}
    if(Clear) CastChecked<ALxGardenBed>(ActorAt(Index))->UpdateGarden(P.Garden);
    return true;
}

FString ALxPlayerBuilding::Repair(int32 Index)
{
    if(!HasAuthority()||!Pieces.IsValidIndex(Index)) return TEXT("请选择要修缮的构件");
    if(Raid&&Raid->IsRaiding()) return TEXT("请先击退袭击");
    auto& P=Pieces[Index];
    auto Old=P.Durability;
    if(Old==P.MaxDurability()) return TEXT("该构件完好");
    P.Durability=P.MaxDurability();
    if(Commit()) return {};
    P.Durability=Old;
    return TEXT("保存失败，已取消修缮");
}

FString ALxPlayerBuilding::Tend(ALxGardenBed* Bed,int32 Action,int32 Expected,ULxCharacterDataTransactionComponent* Bag)
{
    if(LxSafeItemOperations::IsContainerBusy(this)) return TEXT("农田正在结算，请稍后重试");
    const int32 Index=Built.IndexOfByKey(Bed);
    if(!HasAuthority()||!Resident.IsValid()||!IsValid(Bed)||Bed->GetOwner()!=this||
        !Pieces.IsValidIndex(Index)||Pieces[Index].Kind!=TEXT("农田"))
        return TEXT("这块农田已经不存在");
    const auto Current=Pieces[Index].Garden;
    if(Current.Revision!=Expected) return TEXT("农田已更新，请重新选择");
    const int64 Now=FDateTime::UtcNow().ToUnixTimestamp();
    const int32 Left=Current.Remaining(Now);
    const int32 Crop=Current.Crop?Current.Crop:Action;
    const FString Name=Crop==1?TEXT("小麦"):TEXT("胡萝卜");
    if(Action==5)
    {
        if(!Current.Crop) return TEXT("空农田，可播种小麦或胡萝卜");
        if(!Current.WateredAt) return Name+TEXT("已播种，浇水后开始生长");
        if(!Left) return Name+TEXT("已经成熟，可以收获");
        return FString::Printf(TEXT("%s生长中，距离成熟还有 %.2f 秒"),*Name,double(Left));
    }
    auto Next=Current;
    ++Next.Revision;
    FString Result;
    if(Action==1||Action==2)
    {
        if(Current.Crop) return TEXT("已有作物，请先收获");
        Next.Crop=Action;
        Next.WateredAt=0;
        Result=TEXT("播下了")+Name+TEXT("，请浇水");
    }
    else if(Action==3)
    {
        if(!Current.Crop||Current.WateredAt) return TEXT("现在无需浇水");
        Next.WateredAt=Now;
        Result=FString::Printf(TEXT("已浇水，%s将在 %.2f 秒后成熟"),*Name,double(Next.Duration()));
    }
    else if(Action==4)
    {
        if(!Current.Crop||!Current.WateredAt||Left) return TEXT("作物尚未成熟");
        Next.Crop=0;
        Next.WateredAt=0;
        Result=Name+TEXT(" × 3 已放入背包");
    }
    else return TEXT("无效的农田操作");

    // 背包计划预检失败时不进入写盘步骤。写盘失败时不发布任何物品或农田变更。
    bool SaveFailed=false;
    auto Save=[&]()
    {
        Pieces[Index].Garden=Next;
        if(Commit()) return true;
        Pieces[Index].Garden=Current;
        SaveFailed=true;
        return false;
    };
    if(Action==3) Save();
    else
    {
        const bool Harvest=Action==4;
        FString Item=TEXT("物品.材料.")+Name+(Harvest?TEXT(""):TEXT("种子"));
        auto Tag=FGameplayTag::RequestGameplayTag(FName(Item),false);
        if(!LxSafeItemOperations::CommitWorldItemChange(this,Bag,FLxItemQuote(Tag,Harvest?3:1),Harvest,Save)&&!SaveFailed)
            return Harvest?TEXT("背包暂时放不下，作物保留在农田"):TEXT("请先在商店购买")+Name+TEXT("种子并放入背包");
    }
    if(SaveFailed) return TEXT("住宅保存失败，本次操作已取消");
    Bed->UpdateGarden(Next);
    // 只有自有农田完成写盘及入包的黄金小麦收获才记录教学目标。
    if (Action == 4 && Crop == 1 && Bag)
        if (const auto* Character = Cast<ALxBaseCharacter>(Bag->GetOwner()))
            if (auto* Content = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>())
                if (auto* Quests = Content)
                    Quests->RecordItemUse(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.收获黄金小麦"), false));
    return Result;
}

bool ALxPlayerBuilding::Commit()
{
    auto* Store=GetWorld()->GetSubsystem<ULxHouseWorld>();
    if(!HasAuthority()||!Resident.IsValid()||!Store||!Store->Ready) return false;
    auto* Save=NewObject<ULxHouseSave>();
    Save->Resident=Resident;
    Save->Origin=GetActorLocation()/100;
    Save->Pieces=Pieces;
    Save->Storage=Storage;
    Save->Revision=Revision+1;
    FString Path=Store->Directory/(Resident.ToString()+(Save->Revision%2?TEXT(".a"):TEXT(".b")));
    TArray<uint8> Bytes;
    if(!UGameplayStatics::SaveGameToMemory(Save,Bytes)||
        !FFileHelper::SaveArrayToFile(Bytes,*(Path+TEXT(".tmp")))||
        !IFileManager::Get().Move(*Path,*(Path+TEXT(".tmp")),true)) return false;
    Revision=Save->Revision;
    ForceNetUpdate();
    return true;
}

bool ALxPlayerBuilding::Replay(const ULxHouseSave& Save)
{
    Resident=Save.Resident;
    Revision=Save.Revision;
    Storage=Save.Storage;
    TGuardValue<bool> Guard(Replaying,true);
    for(auto P:Save.Pieces)
    {
        if(P.Garden.Crop<0||P.Garden.Crop>2||P.Garden.WateredAt<0||P.Durability==0) return false;
        if(P.Durability<0) P.Durability=P.MaxDurability();
        if(!Install(P)) return false;
    }
    return true;
}

bool ULxHouseWorld::Restore(TSubclassOf<ALxPlayerBuilding> Type)
{
    if(!Directory.IsEmpty()) return Ready;
    auto* W=GetWorld();
    if(!Type||W->GetNetMode()==NM_Client) return false;
    auto* Menu=W->GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>();
    FString Scope=W->GetNetMode()==NM_DedicatedServer?TEXT("Server"):
        (Menu?Menu->GetSelectedWorldID().ToString():TEXT("Local"));
    FString Map=FPackageName::GetLongPackagePath(W->GetOutermost()->GetName())/UGameplayStatics::GetCurrentLevelName(W,true);
    Directory=FPaths::ProjectSavedDir()/TEXT("Housing")/Scope/FMD5::HashBytes(reinterpret_cast<const uint8*>(*Map), Map.Len()*sizeof(TCHAR));
    auto& Files=IFileManager::Get();
    if(!Files.MakeDirectory(*Directory,true)) return false;
    TArray<FString> Names;
    Files.FindFiles(Names,*(Directory/TEXT("*")),true,false);
    TSet<FString> Seen;
    for(auto& File:Names)
    {
        if(!File.EndsWith(TEXT(".a"))&&!File.EndsWith(TEXT(".b"))) continue;
        FString ID=FPaths::GetBaseFilename(File);
        if(Seen.Contains(ID)) continue;
        Seen.Add(ID);
        ULxHouseSave* Latest=nullptr;
        for(const TCHAR* Ext:{TEXT(".a"),TEXT(".b")})
        {
            TArray<uint8> Data;
            if(!FFileHelper::LoadFileToArray(Data,*(Directory/(ID+Ext)))) continue;
            auto* S=Cast<ULxHouseSave>(UGameplayStatics::LoadGameFromMemory(Data));
            if(S&&S->Resident.IsValid()&&S->Resident.ToString()==ID&&!S->Origin.ContainsNaN()&&
                (!Latest||Latest->Revision<S->Revision)) Latest=S;
        }
        if(!Latest) return false;
        auto* House=W->SpawnActor<ALxPlayerBuilding>(Type,Latest->Origin*100,FRotator::ZeroRotator);
        if(!House) return false;
        if(!House->Replay(*Latest)){House->Destroy();return false;}
    }
    Ready=true;
    return true;
}

AActor* ALxPlayerBuilding::Fit(AActor* Wall)
{
    if (!HasAuthority() || !IsValid(Wall) || !Built.Contains(Wall) || Fitted.Contains(Wall)) return nullptr;
    auto* Mesh = Cast<UStaticMeshComponent>(Wall->GetRootComponent());
    if(!Mesh||!Mesh->GetStaticMesh()) return nullptr;
    auto Class = Panels.FindRef(Mesh->GetStaticMesh()->GetFName());
    if (!Class || !Mesh->DoesSocketExist(TEXT("铰链"))) return nullptr;
    auto* Door = GetWorld()->SpawnActor<ALxBuildingLeaf>(Class,Mesh->GetSocketTransform(TEXT("铰链")));
    if (Door) { Door->SetOwner(this); Fitted.Add(Wall,Door); }
    return Door;
}

void ALxPlayerBuilding::EndPlay(EEndPlayReason::Type Reason)
{
    for (auto Pair : Fitted) if (IsValid(Pair.Value)) Pair.Value->Destroy();
    for (auto Actor : Built) if (IsValid(Actor)) Actor->Destroy();
    Super::EndPlay(Reason);
}
