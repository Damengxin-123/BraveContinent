#include "LxEnergyBeamUnit.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillDetectionComponent.h"
#include "LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillTriggerComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    /** 束体与阵面都只显示，不参与物理、导航或技能命中查询。 */
    void PrepareVisual(UStaticMeshComponent* Mesh)
    {
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->bDisallowNanite = true;
        Mesh->SetCastShadow(false);
        Mesh->SetVisibility(false);
    }

    /** 为每个材质槽设置独立的辉光颜色，保留自定义材质的其他参数。 */
    void SetGlow(UStaticMeshComponent* Mesh, UMaterialInterface* Material, const FLinearColor& Color)
    {
        for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
            if (auto* Instance = Mesh->CreateDynamicMaterialInstance(Slot, Material))
                Instance->SetVectorParameterValue(TEXT("辉光颜色"), Color);
    }

    /** 取得与服务端同一时间轴的游戏时间。 */
    double BeamTime(UWorld* World)
    {
        const AGameStateBase* State = World->GetGameState();
        return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
    }
}

ALxEnergyBeamUnit::ALxEnergyBeamUnit()
{
    SkillUnitDisplayName = NSLOCTEXT("技能单元", "定向能量光束", "定向能量光束");
    PrimaryActorTick.bCanEverTick = true;
    SetReplicateMovement(false);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("光束锚点")));
    Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("光束外层"));
    Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("光束核心"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    for (UStaticMeshComponent* Part : {Shell.Get(), Core.Get()})
    {
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(Cylinder.Object);
        PrepareVisual(Part);
    }
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Disc(TEXT("/Engine/BasicShapes/Plane"));
    Plane = Disc.Object;
    CreateDefaultSubobject<ULxSkillTriggerComponent>(TEXT("光束命中触发"));
}

void ALxEnergyBeamUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ALxEnergyBeamUnit, Beam);
}

void ALxEnergyBeamUnit::Configure(const FLxEnergyBeamSpec& Spec, AActor* Target, const FVector& FixedAnchor)
{
    Beam.Spec = Spec;
    Beam.Target = Target;
    LastAnchor = FixedAnchor;
    Beam.FixedAnchor = FixedAnchor;
}

void ALxEnergyBeamUnit::ActivateSkillUnit_Implementation()
{
    if (IsSkillUnitActive()) return;
    SetActorHiddenInGame(false);
    if (HasAuthority())
    {
        Beam.StartTime = BeamTime(GetWorld());
        Beam.bStarted = true;
        auto* Trigger = GetSkillTriggerComponent();
        auto& Detection = GetSkillDetectionComponent()->OnDetectionResult;
        Detection.RemoveAll(Trigger);
        Detection.AddUObject(Trigger, &ULxSkillTriggerComponent::HandleDetectionResult);
        ForceNetUpdate();
    }
    Super::ActivateSkillUnit_Implementation();
    if (Beam.bStarted) UpdateBeam();
}

void ALxEnergyBeamUnit::OnRep_BeamState()
{
    LastAnchor = Beam.FixedAnchor;
    if (IsSkillUnitActive() && Beam.bStarted) UpdateBeam();
}

void ALxEnergyBeamUnit::BuildVisuals()
{
    bVisualsReady = true;
    UMaterialInterface* ShellMaterial = BeamMaterial.Get();
    if (!ShellMaterial)
        ShellMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/项目内容/功能资产/技能资产/光束表现/能量束光.能量束光"));
    CoreMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/项目内容/功能资产/技能资产/光束表现/束心辉光.束心辉光"));
    GlyphMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/项目内容/功能资产/技能资产/光束表现/阵纹辉光.阵纹辉光"));
    SetGlow(Shell, ShellMaterial, Beam.Spec.Color);
    SetGlow(Core, CoreMaterial, Beam.Spec.Color * 2.50f + FLinearColor(0.5f,0.5f,0.5f,0));
    for (const FLxEnergyBeamLayer& Layer : Beam.Spec.Layers)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(Layer.Mesh ? Layer.Mesh.Get() : Plane.Get());
        PrepareVisual(Part);
        Part->RegisterComponent();
        SetGlow(Part, Layer.Material ? Layer.Material.Get() : (Layer.Mesh ? nullptr : GlyphMaterial.Get()), Layer.Color);
        Ornaments.Add(Part);
    }
}

FVector ALxEnergyBeamUnit::ResolveAnchor()
{
    if (Beam.Spec.Anchor == ELxEnergyBeamAnchor::Caster)
    {
        if (const auto* Character = Cast<ALxBaseCharacter>(GetOwner()))
        {
            const auto* Equipment = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            if (!Equipment || !Equipment->TryGetStaffTip(Beam.Spec.StaffTipSocket, LastAnchor))
                LastAnchor = Character->GetSkillReleaseAnchorTransform().GetLocation();
        }
    }
    else if (IsValid(Beam.Target))
    {
        LastAnchor = Beam.Target->GetActorLocation();
        if (const auto* Character = Cast<ACharacter>(Beam.Target))
            LastAnchor.Z += Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.80f;
    }
    return LastAnchor;
}

void ALxEnergyBeamUnit::StopSkillUnit_Implementation()
{
    SetActorHiddenInGame(true);
    Super::StopSkillUnit_Implementation();
}

void ALxEnergyBeamUnit::CancelSkillUnit_Implementation()
{
    SetActorHiddenInGame(true);
    Super::CancelSkillUnit_Implementation();
}

void ALxEnergyBeamUnit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsSkillUnitActive() && Beam.bStarted) UpdateBeam();
}

void ALxEnergyBeamUnit::UpdateBeam()
{
    const FLxEnergyBeamSpec& Spec = Beam.Spec;
    const double Elapsed = FMath::Max(0.0, BeamTime(GetWorld()) - Beam.StartTime);
    const FVector Anchor = ResolveAnchor();
    if (Spec.bTrackTarget)
    {
        const bool bHasTarget = IsValid(Beam.Target);
        const bool bHasCaster = IsValid(GetOwner());
        SetActorHiddenInGame(!bHasTarget || !bHasCaster);
        if (!bHasTarget || !bHasCaster)
        {
            if (HasAuthority()) StopSkillUnit();
            return;
        }
    }
    const FVector TrackedOffset = Spec.bTrackTarget ? Beam.Target->GetActorLocation() - Anchor : FVector::ZeroVector;
    const FVector Axis = Spec.bTrackTarget ? TrackedOffset.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)
        : Spec.Direction.GetSafeNormal();
    const FVector Outward = Spec.bAnchorAtEnd ? -Axis : Axis;
    double Length = Spec.bTrackTarget ? TrackedOffset.Size() : Spec.LengthMeters * 100.00;
    if (Spec.bUseCloudHeight && !FMath::IsNearlyZero(Outward.Z))
    {
        const double Distance = (Spec.CloudHeightMeters * 100.00 - Anchor.Z) / Outward.Z;
        if (Distance > 0.00) Length = Distance;
    }
    const FVector From = Spec.bAnchorAtEnd ? Anchor - Axis * Length : Anchor;
    const FVector To = From + Axis * Length;
    const double Front = Spec.TravelSeconds > 0 ? FMath::Min(1.0, Elapsed / Spec.TravelSeconds) : 1.0;
    const double Radius = Spec.RadiusMeters * 100.00 * GetReleaseSizeScale();
    SetActorLocation(Anchor);
    if (GetNetMode() != NM_DedicatedServer)
    {
        if (!bVisualsReady) BuildVisuals();
        const FQuat Face = FRotationMatrix::MakeFromZ(Axis).ToQuat();
        for (UStaticMeshComponent* Part : {Shell.Get(), Core.Get()})
        {
            const double R = Part == Shell ? Radius : Radius * CoreRadiusRatio;
            Part->SetVisibility(Front > 0.00);
            Part->SetWorldTransform(FTransform(Face, From + Axis * (Length * Front * 0.50),
                FVector(R / 50.00, R / 50.00, Length * Front / 100.00)));
        }
        for (int32 Index = 0; Index < Ornaments.Num(); ++Index)
        {
            auto* Part = Ornaments[Index].Get();
            const auto& Layer = Spec.Layers[Index];
            if (!Part->GetStaticMesh()) continue;
            const FVector Extent = Part->GetStaticMesh()->GetBounds().BoxExtent;
            const double Scale = Layer.RadiusMeters * 100.00 * GetReleaseSizeScale() / FMath::Max(0.01, FMath::Max(Extent.X,Extent.Y));
            const FQuat Spin(FVector::UpVector, FMath::DegreesToRadians(Layer.AngleDegrees + Elapsed * Layer.DegreesPerSecond));
            Part->SetWorldTransform(FTransform(Face * Spin, From + Axis * (Length * Layer.Position), FVector(Scale)));
            Part->SetVisibility(Front >= Layer.Position);
        }
    }
    if (!HasAuthority() || Front < 1.00) return;
    if (Spec.bHitEnabled)
    {
        // 贯通时命中一次；持续时间右端点不重复结算，低帧率下补齐已经跨过的周期。
        const double Held = Elapsed - Spec.TravelSeconds;
        int32 Due = 1;
        if (Spec.HitIntervalSeconds > 0.00f)
        {
            Due += FMath::FloorToInt(FMath::Min(Held / Spec.HitIntervalSeconds, double(MAX_int32 - 1)));
            if (!Spec.bTrackTarget)
                Due = FMath::Min(Due, FMath::CeilToInt(Spec.HoldSeconds / Spec.HitIntervalSeconds));
        }
        for (int32 Step = 0; Pulses < Due && Step < 8; ++Step)
        {
            ++Pulses;
            Pulse(From, To, Radius);
            if (!IsSkillUnitActive() || IsActorBeingDestroyed()) return;
        }
        if (Pulses < Due) return;
    }
    if (!Spec.bTrackTarget && Elapsed >= Spec.TravelSeconds + Spec.HoldSeconds)
    {
        auto Result = MakeSkillUnitResult(ELxSkillUnitResultType::Completed,true);
        Result.EndLocation = To;
        FinishSkillUnit(Result);
    }
}

void ALxEnergyBeamUnit::Pulse(const FVector& From, const FVector& To, float Radius)
{
    if (Beam.Spec.bTrackTarget)
    {
        GetSkillDetectionComponent()->PublishManualDetectionResult({Beam.Target.Get()});
        return;
    }
    TArray<FOverlapResult> Hits;
    const FVector Axis = (To - From).GetSafeNormal();
    GetWorld()->OverlapMultiByObjectType(Hits, (From + To) * 0.50, FRotationMatrix::MakeFromZ(Axis).ToQuat(),
        FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeCapsule(Radius, FVector::Distance(From, To) * 0.50 + Radius));
    TArray<AActor*> Candidates;
    for (const auto& Hit : Hits)
        if (AActor* Actor = Hit.GetActor()) Candidates.AddUnique(Actor);
    GetSkillDetectionComponent()->PublishManualDetectionResult(Candidates);
}
