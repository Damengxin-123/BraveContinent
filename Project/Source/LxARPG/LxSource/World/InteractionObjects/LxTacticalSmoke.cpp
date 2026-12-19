#include "LxTacticalSmoke.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    /** 关卡配置和引擎碰撞之间的长度换算。 */
    constexpr float UnitsPerMeter = 100.00f;
    /** 战术弹所覆盖的半径。 */
    constexpr float SmokeRadiusMeters = 5.00f;
    /** 投放烟雾弹的最远距离。 */
    constexpr float ThrowDistanceMeters = 8.00f;
    /** 烟雾保留的游戏时间。 */
    constexpr float SmokeDurationSeconds = 8.00f;
}

ALxTacticalSmoke::ALxTacticalSmoke()
{
    bReplicates = true;
    SetReplicateMovement(false);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("烟雾位置")));
    Visual = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("烟雾表现"));
    Visual->SetupAttachment(RootComponent);
    Visual->SetRelativeScale3D(FVector(3.00));
    Visual->SetAutoActivate(true);
    static ConstructorHelpers::FObjectFinder<UParticleSystem> Asset(TEXT("/Game/关卡内容V1/主关卡资产/特效/PS_FX_smoke"));
    if (Asset.Succeeded()) Visual->SetTemplate(Asset.Object);
}

void ALxTacticalSmoke::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) SetLifeSpan(SmokeDurationSeconds);
}

bool ALxTacticalSmoke::Deploy(ALxPlayerCharacter& Player)
{
    if (!Player.HasAuthority() || !Player.GetWorld()) return false;
    UWorld& World = *Player.GetWorld();
    const FVector Origin = Player.GetPawnViewLocation();
    const FVector End = Origin + Player.GetBaseAimRotation().Vector() * (ThrowDistanceMeters * UnitsPerMeter);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(LxTacticalSmokePlacement), false, &Player);
    FHitResult First;
    FVector Position = World.LineTraceSingleByChannel(First, Origin, End, ECC_Visibility, Query) ? First.ImpactPoint : End;
    FHitResult Floor;
    const FVector Down = Position - FVector::UpVector * (5.00f * UnitsPerMeter);
    if (World.LineTraceSingleByChannel(Floor, Position + FVector::UpVector * (0.05f * UnitsPerMeter), Down, ECC_Visibility, Query))
        Position = Floor.ImpactPoint;
    FActorSpawnParameters SmokeParams;
    SmokeParams.Owner = &Player;
    SmokeParams.Instigator = &Player;
    SmokeParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    return World.SpawnActor<ALxTacticalSmoke>(StaticClass(), Position, FRotator::ZeroRotator, SmokeParams) != nullptr;
}

bool ALxTacticalSmoke::Obscures(const AActor& Viewer, const AActor& Target)
{
    const auto* World = Viewer.GetWorld();
    if (!World || Target.GetWorld() != World) return false;
    const FVector From = Viewer.GetActorLocation();
    const FVector To = Target.GetActorLocation();
    for (TActorIterator<ALxTacticalSmoke> It(World); It; ++It)
    {
        const FVector Center = It->GetActorLocation();
        const FVector Nearest = FMath::ClosestPointOnSegment(Center, From, To);
        if (FVector::DistSquared(Center, Nearest) <= FMath::Square(SmokeRadiusMeters * UnitsPerMeter)) return true;
    }
    return false;
}
