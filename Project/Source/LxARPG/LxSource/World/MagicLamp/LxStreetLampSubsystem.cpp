#include "LxStreetLampSubsystem.h"
#include "LxLampScheduleComponent.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace LxStreetLamp
{
    /** 单臂路灯灯面中央下方的局部位置，单位为米。 */
    const FVector SourceMeters(1.89, 0.00, 4.97);
    /** 与材质的自定义图元数据参数对应，不占用逐实例数据。 */
    const FName GlowName(TEXT("单臂晶灯亮度"));
    /** 广角照明的单灯光通量，单位为流明。 */
    constexpr float Lumens = 570.f;

    /** 灯具仅保留渐变组件，光源随原有实例组一起卸载。 */
    void ConnectGroup(UInstancedStaticMeshComponent& Group)
    {
        const UStaticMesh* Mesh = Group.GetStaticMesh();
        if (!Mesh || Mesh->GetFName() != TEXT("单臂路灯") || !Group.GetInstanceCount()) return;
        const int32 GlowIndex = Group.GetCustomPrimitiveDataIndexForScalarParameter(GlowName);
        if (GlowIndex == INDEX_NONE) return;

        AActor* Owner = Group.GetOwner();
        const FName ScheduleName(*FString::Printf(TEXT("晶灯时钟_%s"), *Group.GetName()));
        if (FindObjectFast<ULxLampScheduleComponent>(Owner, ScheduleName)) return;
        constexpr EObjectFlags Flags = RF_Transient | RF_DuplicateTransient | RF_TextExportTransient;
        auto* Clock = NewObject<ULxLampScheduleComponent>(Owner, ScheduleName, Flags);
        TArray<TWeakObjectPtr<USpotLightComponent>> Lights;
        Lights.Reserve(Group.GetInstanceCount());
        for (int32 Index = 0; Index < Group.GetInstanceCount(); ++Index)
        {
            FTransform Instance;
            if (!Group.GetInstanceTransform(Index, Instance)) continue;
            auto* Light = NewObject<USpotLightComponent>(Owner, NAME_None, Flags);
            Light->SetupAttachment(&Group);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetRelativeLocation(Instance.TransformPosition(SourceMeters * 100.00));
            Light->SetRelativeRotation(Instance.GetRotation() * FRotator(-90.00, 0.00, 0.00).Quaternion());
            Light->SetCastShadows(false);
            Light->SetIntensityUnits(ELightUnits::Lumens);
            Light->SetLightColor(FLinearColor(1.f, 0.56f, 0.17f));
            Light->SetOuterConeAngle(68.f);
            Light->SetInnerConeAngle(38.f);
            Light->SetSourceRadius(0.32f * 100.f);
            Light->SetAttenuationRadius(13.00f * 100.f);
            Light->MaxDrawDistance = 80.00f * 100.f;
            Light->MaxDistanceFadeRange = 15.00f * 100.f;
            Light->SetIntensity(0.f);
            Light->SetVisibility(false);
            Light->RegisterComponent();
            Lights.Add(Light);
        }
        // 同步渐变整片水晶及路面光照，保持白天的灯具不参与光源渲染。
        Clock->OnBrightnessChanged.AddWeakLambda(&Group, [&Group, GlowIndex, Lights = MoveTemp(Lights)](float Alpha)
        {
            Group.SetCustomPrimitiveDataFloat(GlowIndex, Alpha);
            for (const auto& Entry : Lights)
                if (auto* Light = Entry.Get())
                {
                    Light->SetIntensity(Alpha * Lumens);
                    Light->SetVisibility(Alpha > 0.f);
                }
        });
        Clock->RegisterComponent();
    }
}

void ULxStreetLampSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!InWorld.IsGameWorld() || InWorld.GetNetMode() == NM_DedicatedServer) return;
    const auto* Global = ULxGameInstanceSubsystem::GetInstance(&InWorld);
    Calendar = Global ? Global->GetWorldInfoManager() : nullptr;
    if (Calendar.IsValid()) Calendar->OnDayNightChanged.AddUObject(this, &ThisClass::RefreshLighting);
    RefreshLighting();
    FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::ConnectLevel);
    for (ULevel* Level : InWorld.GetLevels()) ConnectLevel(Level, &InWorld);
}

void ULxStreetLampSubsystem::RegisterGroup(ULxLampScheduleComponent* Group)
{
    if (!IsValid(Group) || Group->GetWorld() != GetWorld()) return;
    Groups.AddUnique(Group);
    Group->SetNightLighting(!Calendar.IsValid() || Calendar->IsNightTime());
}

void ULxStreetLampSubsystem::RefreshLighting()
{
    const bool bOn = !Calendar.IsValid() || Calendar->IsNightTime();
    Groups.RemoveAllSwap([](const auto& Group) { return !Group.IsValid(); });
    for (auto Group : Groups)
        if (auto* Lamp = Group.Get(); Lamp && Lamp->HasBegunPlay()) Lamp->SetNightLighting(bOn);
}

void ULxStreetLampSubsystem::Deinitialize()
{
    if (Calendar.IsValid()) Calendar->OnDayNightChanged.RemoveAll(this);
    Calendar.Reset();
    Groups.Reset();
    FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
    Super::Deinitialize();
}

void ULxStreetLampSubsystem::ConnectLevel(ULevel* Level, UWorld* World)
{
    if (!Level || World != GetWorld()) return;
    for (AActor* Actor : Level->Actors)
    {
        if (!IsValid(Actor)) continue;
        // 注册灯光会改变所属 Actor 的组件集合，先取得实例组快照。
        TInlineComponentArray<UInstancedStaticMeshComponent*> MeshGroups(Actor);
        for (auto* Group : MeshGroups) LxStreetLamp::ConnectGroup(*Group);
    }
}
