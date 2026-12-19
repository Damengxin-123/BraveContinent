#include "Modules/ModuleManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/BookMark.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "WorldPartition/WorldPartition.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, WorldMapBake)

// 导入原生网格分区。
bool BuildContinentTerrain(UWorld* World, UMaterialInterface* Surface, const FString& HeightPath);
// 生成扩建地图的地形和远景配置。
bool BuildExpanse(UWorld* W, UMaterialInterface* Surface, const FString& Folder);
// 按制作清单放置空间分组。
bool PlaceExpanseBatches(UWorld* W,const FString& Folder,TArray<AActor*>& Interiors);

namespace {
// 同一区域、同一原型的批处理实例。
struct FWorldBatch
{
    FString Zone; // 关卡中的分组名称。
    FString Asset; // 原型网格体。
    TArray<FTransform> Instances; // 统一转换到引擎坐标的世界变换。
    TArray<FLinearColor> Colors; // 可选的逐实例颜色。
};

// 仅在指定的新关卡上工作，并防止同一类内容被重复添加。
UWorld* TargetWorld(const FString& Marker)
{
    UWorld* World = GEditor->GetEditorWorldContext().World();
    if (!World || !World->GetWorldPartition() || World->GetPackage()->GetName() != TEXT("/Game/项目内容/关卡/勇者大陆地图"))
        return nullptr;
    for (TActorIterator<AActor> It(World); It; ++It)
        if (It->ActorHasTag(*Marker)) return nullptr;
    return World;
}

// 按网格原型和区域合批，用实例颜色共享同一材质。
void PlaceDetails()
{
    UWorld* W = TargetWorld(TEXT("大陆景物"));
    if (!W) return;
    const FString Source = FPaths::ProjectSavedDir() / TEXT("WorldBuild/details.tsv");
    TArray<FString> Rows;
    UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/彩绘.彩绘"));
    if (!Paint || !FFileHelper::LoadFileToStringArray(Rows,*Source)) return;
    TMap<FString,FWorldBatch> Batches;
    TMap<FString,UStaticMesh*> Loaded;
    TMap<FString,FString> Shapes={{TEXT("cube"),TEXT("Cube")},{TEXT("block"),TEXT("Cube")},{TEXT("cone"),TEXT("Cone")},{TEXT("cylinder"),TEXT("Cylinder")},{TEXT("sphere"),TEXT("Sphere")}};
    for (const FString& Line : Rows)
    {
        TArray<FString> Col;
        Line.ParseIntoArray(Col,TEXT("\t"),false);
        if (Col.Num()!=12) {UE_LOG(LogTemp, Error,TEXT("场景数据格式错误"));return;}
        const FString& Asset=Col[1];
        if (!Loaded.Contains(Asset))
        {
            FString Path=Shapes.Contains(Asset) ? TEXT("/Engine/BasicShapes/")+Shapes[Asset] : Asset;
            if (!Path.Contains(TEXT("."))) Path += TEXT(".")+FPaths::GetBaseFilename(Path);
            UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
            if (!Mesh) {UE_LOG(LogTemp,Error,TEXT("缺少原型 %s"),*Path);return;}
            Loaded.Add(Asset,Mesh);
        }
        auto N=[&](int32 I){return FCString::Atod(*Col[I]);}; // 读取米制尺寸与角度。
        const bool bTint=!Col[2].IsEmpty();
        FWorldBatch& Batch=Batches.FindOrAdd(Col[0]+TEXT("|")+Asset+(bTint?TEXT("|色"):TEXT("")));
        Batch.Zone=Col[0];
        Batch.Asset=Asset;
        Batch.Instances.Emplace(FRotator(N(10),N(9),N(11)),FVector(N(3),N(4),N(5))*100.0,FVector(N(6),N(7),N(8)));
        if(bTint) Batch.Colors.Add(FLinearColor(FColor::FromHex(Col[2])));
    }
    TMap<FString,AActor*> Groups;
    for (auto& Entry : Batches)
    {
        const FWorldBatch& Batch=Entry.Value;
        AActor*& Owner=Groups.FindOrAdd(Batch.Zone);
        if(!Owner)
        {
            Owner=W->SpawnActor<AActor>();
            Owner->Tags.Add(TEXT("大陆景物"));
            Owner->SetActorLabel(Batch.Zone);
            Owner->SetFolderPath(Batch.Zone.StartsWith(TEXT("白石"))?FName(TEXT("白石城")):FName(TEXT("大陆风物")));
            auto* Root=NewObject<USceneComponent>(Owner,TEXT("场景原点"),RF_Transactional);
            Owner->AddInstanceComponent(Root);
            Owner->SetRootComponent(Root);
            Root->SetMobility(EComponentMobility::Static);
            Root->SetWorldLocation(Batch.Instances[0].GetTranslation());
            Root->RegisterComponent();
        }
        auto* Comp=NewObject<UHierarchicalInstancedStaticMeshComponent>(Owner,NAME_None,RF_Transactional);
        Owner->AddInstanceComponent(Comp);
        Comp->SetMobility(EComponentMobility::Static);
        Comp->SetupAttachment(Owner->GetRootComponent());
        Comp->SetStaticMesh(Loaded[Batch.Asset]);
        Comp->SetCollisionProfileName(TEXT("BlockAll"));
        if(Batch.Asset==TEXT("block")){Comp->SetVisibility(false);Comp->SetHiddenInGame(true);Comp->SetCastShadow(false);}
        if(Batch.Zone.StartsWith(TEXT("草丛")))
        {
            Comp->SetCullDistances(11000,15000);
            Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Comp->SetCastShadow(false);
        }
        if(!Batch.Colors.IsEmpty())
        {
            Comp->NumCustomDataFloats=3;
            for(int32 Slot=0;Slot<Comp->GetNumMaterials();++Slot) Comp->SetMaterial(Slot,Paint);
        }
        Comp->RegisterComponent();
        Comp->bAutoRebuildTreeOnInstanceChanges=false;
        Comp->AddInstances(Batch.Instances,false,true,false);
        for(int32 Index=0;Index<Batch.Colors.Num();Index++)
            for(int32 Channel=0;Channel<3;Channel++)
                Comp->SetCustomDataValue(Index,Channel,Batch.Colors[Index].Component(Channel),false);
        Comp->bAutoRebuildTreeOnInstanceChanges=true;
        Comp->BuildTreeIfOutdated(false,true);
        Comp->MarkRenderStateDirty();
        Owner->MarkPackageDirty();
    }
    UE_LOG(LogTemp,Display,TEXT("ContinentDetails %d instances, %d zones"),Rows.Num(),Groups.Num());
}

// 保持完整大陆可见，交由 Nanite 与实例层级进行可见性和细节选择。
void PlaceTerrain()
{
    UWorld* W = TargetWorld(TEXT("大陆基底"));
    if(!W) return;
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/地表.地表"));
    if(!Mat) return;
    W->GetWorldPartition()->SetEnableStreaming(false);
    if(BuildContinentTerrain(W,Mat,FPaths::ProjectSavedDir()/TEXT("WorldBuild/height.bin")))
    {
        W->GetWorldSettings()->Tags.AddUnique(TEXT("大陆基底"));
        W->MarkPackageDirty();
        UE_LOG(LogTemp,Display,TEXT("ContinentTerrain OK"));
    }
}
// 编辑器专用的一次性制作命令。
FAutoConsoleCommand TerrainCommand(TEXT("Continent.Terrain"),TEXT("建立网格地形"),FConsoleCommandDelegate::CreateStatic(&PlaceTerrain));
FAutoConsoleCommand DetailCommand(TEXT("Continent.Details"),TEXT("布置区域景物"),FConsoleCommandDelegate::CreateStatic(&PlaceDetails));

// 沿用原城和港口，保证玩家与环境在第一次流送前即可初始化。
void BuildLargeMap()
{
    UWorld* W=TargetWorld(TEXT("大陆三十"));
    if(!W) return;
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/大世界/地表.地表"));
    if(!Mat) return;
    for(TActorIterator<AActor> It(W);It;++It)
    {
        AActor* A=*It;
        if(A->GetActorLabel()==TEXT("大陆地形")) return;
        const bool Player=A->ActorHasTag(TEXT("动作试验玩家")) || A->GetActorLabel()==TEXT("港城出生点");
        const bool Env=A->GetFolderPath().ToString().StartsWith(TEXT("海洋与天空"));
        if(Player||Env||A->GetFolderPath().ToString().StartsWith(TEXT("白石城")))
        {
            A->Modify();
            A->bEnableAutoLODGeneration=false;
            if(Player||Env) A->SetIsSpatiallyLoaded(false);
            A->MarkPackageDirty();
        }
    }
    if(BuildExpanse(W,Mat,FPaths::ProjectSavedDir()/TEXT("Continent30")))
    {
        W->GetWorldSettings()->Tags.AddUnique(TEXT("大陆三十"));
        W->MarkPackageDirty();
        UE_LOG(LogTemp,Display,TEXT("Expanse terrain OK"));
    }
}
// 扩图入口使用单独标记，不覆盖已完成的地图。
FAutoConsoleCommand ExpandCommand(TEXT("Continent.Expand"),TEXT("建立大世界分区地形"),FConsoleCommandDelegate::CreateStatic(&BuildLargeMap));

// 只在已备份并移出旧地形的扩建关卡重建大地，城区和山腹原样保留。
void Widen()
{
    UWorld* W=TargetWorld(TEXT("大陆宽版"));
    if(!W || !W->GetWorldSettings()->ActorHasTag(TEXT("天柱山腹"))) return;
    for(TActorIterator<AActor> It(W);It;++It)
        if(It->GetActorLabel()==TEXT("大陆地形")) return;
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/勇者大陆/大世界/地表.地表"));
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if(!Mat || !Cube || !BuildExpanse(W,Mat,FPaths::ProjectSavedDir()/TEXT("WideWorld"))) return;
    auto* Floor=W->SpawnActor<AStaticMeshActor>(FVector(268800,1446400,-5851),FRotator::ZeroRotator);
    Floor->SetActorLabel(TEXT("深海海床"));
    Floor->SetFolderPath(TEXT("海洋与天空"));
    Floor->SetIsSpatiallyLoaded(false);
    Floor->bEnableAutoLODGeneration=false;
    auto* Comp=Floor->GetStaticMeshComponent();
    Comp->SetStaticMesh(Cube);
    Comp->SetCastShadow(false);
    Comp->SetCanEverAffectNavigation(false);
    Comp->SetVisibleInRayTracing(false);
    Comp->SetMaterial(0,Mat);
    Floor->SetActorScale3D(FVector(25600,32000,1));
    Floor->MarkPackageDirty();
    W->GetWorldSettings()->Tags.AddUnique(TEXT("大陆宽版"));
    W->MarkPackageDirty();
}

// 依新高程重排森林、岩石与它们的远景，不动任务场景和地下城数据层。
void WideDetails()
{
    UWorld* W=TargetWorld(TEXT("宽版林地"));
    if(!W || !W->GetWorldSettings()->ActorHasTag(TEXT("大陆宽版"))) return;
    TArray<AActor*> Interiors;
    if(PlaceExpanseBatches(W,FPaths::ProjectSavedDir()/TEXT("WideWorld"),Interiors))
    {
        W->GetWorldSettings()->Tags.AddUnique(TEXT("宽版林地"));
        W->MarkPackageDirty();
    }
}
// 宽版分区和景物的独立制作命令。
FAutoConsoleCommand WideCommand(TEXT("Continent.Widen"),TEXT("拓宽大陆"),FConsoleCommandDelegate::CreateStatic(&Widen));
FAutoConsoleCommand WideDetailCommand(TEXT("Continent.WideDetails"),TEXT("布置宽版林地"),FConsoleCommandDelegate::CreateStatic(&WideDetails));

// 仅布置离岸群岛的远近景，不重复铺设大陆、港城或雪谷的景物。
void PortScenes()
{
    UWorld* W=TargetWorld(TEXT("岛上景物"));
    if(!W || (!W->GetWorldSettings()->ActorHasTag(TEXT("独立群岛")) && !W->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆")))) return;
    TArray<AActor*> Interiors;
    if(PlaceExpanseBatches(W,FPaths::ProjectSavedDir()/TEXT("Islands"),Interiors))
    {
        W->GetWorldSettings()->Tags.AddUnique(TEXT("岛上景物"));
        W->MarkPackageDirty();
    }
}
// 岛上独立景物制作入口。
FAutoConsoleCommand ShoreDetailCommand(TEXT("Continent.IslandLife"),TEXT("布置近海群岛"),FConsoleCommandDelegate::CreateStatic(&PortScenes));

// 仅布置潮礁上的少量自然物，重复执行不会叠加。
void SkerryDecor()
{
    UWorld* W=TargetWorld(TEXT("碎岛风物"));
    if(!W || (!W->GetWorldSettings()->ActorHasTag(TEXT("独立近岸碎岛")) && !W->GetWorldSettings()->ActorHasTag(TEXT("群岛已并入大陆")))) return;
    TArray<AActor*> Unused;
    if(PlaceExpanseBatches(W,FPaths::ProjectSavedDir()/TEXT("Skerries"),Unused))
    {
        W->GetWorldSettings()->Tags.AddUnique(TEXT("碎岛风物"));
        W->MarkPackageDirty();
    }
}
// 小岛植被与风化石的单独制作命令。
FAutoConsoleCommand SkerryDecorCommand(TEXT("Continent.SkerryDecor"),TEXT("布置近岸碎岛景物"),FConsoleCommandDelegate::CreateStatic(&SkerryDecor));

// 在空余的原生视口书签中保存一个实测观景位。位置参数为米，先俯仰后偏航。
void RememberSkerryView(const TArray<FString>& Args)
{
    if(Args.Num()!=6 || !(Args[0]==TEXT("湾岛") || Args[0]==TEXT("大道"))) return;
    UWorld* W=GEditor->GetEditorWorldContext().World();
    if(!W || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")) return;
    AWorldSettings* WS=W->GetWorldSettings();
    if(!WS->ActorHasTag(TEXT("独立近岸碎岛")) && !WS->ActorHasTag(TEXT("群岛已并入大陆"))) return;
    for(int32 I=1;I<10 && I<WS->GetMaxNumberOfBookmarks();++I)
    {
        FName Key(*FString::Printf(TEXT("碎岛视角_%s_%d"),*Args[0],I));
        const auto& Existing=WS->GetBookmarks();
        if(Existing.IsValidIndex(I) && Existing[I] && !WS->ActorHasTag(Key)) continue;
        WS->Modify();
        auto* Mark=Cast<UBookMark>(WS->GetOrAddBookmark(I,false));
        if(!Mark) return;
        Mark->Modify();
        Mark->Location=FVector(FCString::Atod(*Args[1]),FCString::Atod(*Args[2]),FCString::Atod(*Args[3]))*100.00;
        Mark->Rotation=FRotator(FCString::Atod(*Args[4]),FCString::Atod(*Args[5]),0.00);
        WS->Tags.AddUnique(Key);
        W->MarkPackageDirty();
        UE_LOG(LogTemp,Display,TEXT("碎岛视口书签 %s %d"),*Args[0],I);
        return;
    }
}
// 视口跳转为编辑器原生功能，不新增游戏按键。
FAutoConsoleCommand SkerryViewCommand(TEXT("Continent.SkerryView"),TEXT("登记碎岛观景视角"),FConsoleCommandWithArgsDelegate::CreateStatic(&RememberSkerryView));
}
