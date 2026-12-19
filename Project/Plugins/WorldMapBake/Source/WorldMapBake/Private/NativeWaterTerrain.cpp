#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "MeshPartitionCompiledSection.h"
#include "WaterTerrainComponent.h"
#include "WaterZoneActor.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace NativeWaterTerrain
{
/** 把水系下方的实际近、远景渲染表面登记给 Water 插件，用于写入原生水深纹理。 */
static void Register()
{
    UWorld* W=GEditor?GEditor->GetEditorWorldContext().World():nullptr;
    if(!W || !W->GetWorldPartition() || W->GetOutermost()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")) return;
    bool bZone=false;
    for(TActorIterator<AWaterZone> It(W);It;++It) if(It->GetActorLabel()==TEXT("大陆水域")) bZone=true;
    TArray<FString> Lines;
    if(!bZone || !FFileHelper::LoadFileToStringArray(Lines,*(FPaths::ProjectSavedDir()/TEXT("NativeWaters/terrain_receivers.txt")))) return;
    TSet<FString> Tiles;
    for(const FString& Name:Lines) if(!Name.IsEmpty()) Tiles.Add(Name);
    TArray<FGuid> Candidates;
    FWorldPartitionHelpers::ForEachActorDescInstance<AActor>(W->GetWorldPartition(),[&](const FWorldPartitionActorDescInstance* D)
    {
        const UClass* C=D->GetActorNativeClass();
        if(!C || !(C->IsChildOf(UE::MeshPartition::ACompiledSection::StaticClass()) ||
             (C->IsChildOf(AWorldPartitionHLOD::StaticClass()) && D->GetActorLabel().ToString().StartsWith(TEXT("地形远景/"))))) return true;
        Candidates.Add(D->GetGuid());
        return true;
    });
    int32 Near=0,Far=0;
    for(const auto& Id:Candidates)
    {
        FWorldPartitionReference Ref(W->GetWorldPartition(),Id);AActor* A=Ref.GetActor();
        if(!A || A->GetPackage()==W->GetPackage()) return;
        FBox Box(ForceInit);
        TInlineComponentArray<UStaticMeshComponent*> Meshes(A);
        for(UStaticMeshComponent* M:Meshes) if(M->GetStaticMesh())
            Box+=M->GetStaticMesh()->GetBoundingBox().TransformBy(M->GetComponentTransform());
        if(!Box.IsValid) continue;
        const FVector P=Box.GetCenter()/100.0;
        const int32 X=FMath::FloorToInt((P.X+10112.0)/1280.0),Y=FMath::FloorToInt((P.Y+1536.0)/1280.0);
        if(!Tiles.Contains(FString::Printf(TEXT("地形_%02d_%02d"),X+1,Y+1))) continue;
        if(!A->FindComponentByClass<UWaterTerrainComponent>())
        {
            A->Modify();
            UWaterTerrainComponent* Receiver=NewObject<UWaterTerrainComponent>(A,TEXT("河湖地表"),RF_Transactional);
            A->AddInstanceComponent(Receiver);Receiver->OnComponentCreated();Receiver->RegisterComponent();
            A->MarkPackageDirty();UPackage* Package=A->GetPackage();
            FSavePackageArgs Save;Save.TopLevelFlags=RF_Standalone;
            const FString Filename=FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension());
            if(!UPackage::SavePackage(Package,nullptr,*Filename,Save)) return;
        }
        if(A->IsA<AWorldPartitionHLOD>()) ++Far;else ++Near;
    }
    UE_LOG(LogTemp,Display,TEXT("NativeWater terrain receivers near=%d far=%d"),Near,Far);
}
/** 为静态网格地形配置原生水体的水深输入。 */
static FAutoConsoleCommand Command(TEXT("Continent.RegisterWaterTerrain"),TEXT("注册河湖下方的静态网格地表"),FConsoleCommandDelegate::CreateStatic(&Register));
}
