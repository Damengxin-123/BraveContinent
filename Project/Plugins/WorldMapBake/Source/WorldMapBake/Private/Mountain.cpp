#include "CoreMinimal.h"
#include "Editor.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DataLayer/DataLayerEditorSubsystem.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "ValleyRoute.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "HAL/IConsoleManager.h"

// 建造洞穴模型与分区景物的内部接口。
bool CreateTourMeshes(const FString& Folder);
bool PlaceExpanseBatches(UWorld* W,const FString& Folder,TArray<AActor*>& Interiors);

namespace
{
// 保存独立的运行时数据层，它的加载状态由天柱山游历对象管理。
UDataLayerAsset* GetInteriorAsset()
{
    const TCHAR* Name=TEXT("/Game/项目内容/勇者大陆/大世界/山腹");
    if(FPackageName::DoesPackageExist(Name))
        return LoadObject<UDataLayerAsset>(nullptr,TEXT("/Game/项目内容/勇者大陆/大世界/山腹.山腹"));
    auto* Data=NewObject<UDataLayerAsset>(CreatePackage(Name),TEXT("山腹"),RF_Public|RF_Standalone|RF_Transactional);
    Data->SetType(EDataLayerType::Runtime);
    FAssetRegistryModule::AssetCreated(Data);
    FSavePackageArgs Args;
    Args.TopLevelFlags=RF_Public|RF_Standalone;
    const FString File=FPackageName::LongPackageNameToFilename(Name,FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Data->GetPackage(),Data,*File,Args) ? Data : nullptr;
}

// 一次创建洞厅照明、区域数据层、升降台和试玩传送点。
void BuildMountain()
{
    UWorld* W=GEditor->GetEditorWorldContext().World();
    if(!W || W->GetPackage()->GetName()!=TEXT("/Game/项目内容/关卡/勇者大陆地图")
        || !W->GetWorldSettings()->ActorHasTag(TEXT("大陆三十"))
        || W->GetWorldSettings()->ActorHasTag(TEXT("天柱山腹"))) return;
    const FString Folder=FPaths::ProjectSavedDir()/TEXT("Continent30");
    FString S;
    TSharedPtr<FJsonObject> Stops;
    TArray<TSharedPtr<FJsonValue>> Lights;
    if(!FFileHelper::LoadFileToString(S,*(Folder/TEXT("dpoints.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S),Stops)) return;
    if(!FFileHelper::LoadFileToString(S,*(Folder/TEXT("lights.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S),Lights)) return;
    auto* Layers=GEditor->GetEditorSubsystem<UDataLayerEditorSubsystem>();
    UDataLayerAsset* Asset=GetInteriorAsset();
    if(!Layers||!Asset||!CreateTourMeshes(Folder)) return;
    FDataLayerCreationParameters Params;
    Params.DataLayerAsset=Asset;
    auto* Layer=Layers->CreateDataLayerInstance(Params);
    if(!Layer) return;
    Layer->SetInitialRuntimeState(EDataLayerRuntimeState::Unloaded);
    TArray<AActor*> Interiors;
    if(!PlaceExpanseBatches(W,Folder,Interiors)) return;
    int32 Index=0;
    for(auto Row:Lights)
    {
        const auto& V=Row->AsArray();
        if(V.Num()!=7) return;
        const FString Zone=V[0]->AsString();
        FVector P(V[1]->AsNumber(),V[2]->AsNumber(),V[3]->AsNumber());
        APointLight* Light=W->SpawnActor<APointLight>(P*100.00,FRotator::ZeroRotator);
        Light->SetActorLabel(FString::Printf(TEXT("%s灯%03d"),*Zone,++Index));
        Light->SetFolderPath(TEXT("天柱山/灯光"));
        Light->bEnableAutoLODGeneration=false;
        auto* Comp=CastChecked<UPointLightComponent>(Light->GetLightComponent());
        Comp->SetMobility(EComponentMobility::Movable);
        Comp->SetLightColor(FLinearColor(FColor::FromHex(V[4]->AsString())));
        Comp->SetCastShadows(false);
        Comp->SetIntensityUnits(ELightUnits::Lumens);
        // 关卡使用固定日光曝光，洞厅只用额定光通量的五分之一保留水晶高光。
        Comp->SetIntensity(V[5]->AsNumber()*0.20);
        Comp->SetAttenuationRadius(V[6]->AsNumber()*100.00);
        Comp->MaxDrawDistance=30000.00f;
        Comp->MaxDistanceFadeRange=5000.00f;
        if(Zone.StartsWith(TEXT("山腹"))) Interiors.Add(Light);
        Light->MarkPackageDirty();
    }
    for(AActor* Actor:Interiors)
    {
        Actor->SetIsSpatiallyLoaded(false);
        if(!Layers->AddActorToDataLayer(Actor,Layer))
        {
            UE_LOG(LogTemp,Error,TEXT("无法分配地下城数据层：%s"),*Actor->GetActorLabel());
            return;
        }
        Actor->MarkPackageDirty();
    }
    auto* Route=W->SpawnActor<AValleyRoute>();
    Route->SetIsSpatiallyLoaded(false);
    Route->bEnableAutoLODGeneration=false;
    Route->SetActorLabel(TEXT("天柱山游历"));
    Route->SetFolderPath(TEXT("天柱山"));
    Route->Interior=Asset;
    Route->Landings.Add(FVector(-50.00,-525.00,6.09));
    for(const TCHAR* Key:{TEXT("low"),TEXT("high"),TEXT("lift_low"),TEXT("lift_high")})
    {
        const auto& V=Stops->GetArrayField(Key);
        Route->Landings.Emplace(V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber());
    }
    Route->MarkPackageDirty();
    W->GetWorldSettings()->Tags.Add(TEXT("天柱山腹"));
    W->MarkPackageDirty();
    UE_LOG(LogTemp,Display,TEXT("Valley ready, %d interiors"),Interiors.Num());
}

// 供独立制作会话调用。
FAutoConsoleCommand MountainCommand(TEXT("Continent.Mountain"),TEXT("构造天柱山和新大陆景物"),FConsoleCommandDelegate::CreateStatic(&BuildMountain));
}
