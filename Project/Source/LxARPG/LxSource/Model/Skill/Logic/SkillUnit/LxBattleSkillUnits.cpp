#include "LxBattleSkillUnits.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillDetectionComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

ULxSkillMovementRestriction::ULxSkillMovementRestriction()
{
    SetIsReplicatedByDefault(true);
}

void ULxSkillMovementRestriction::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ULxSkillMovementRestriction, Factor);
}

void ULxSkillMovementRestriction::RefreshSpeed()
{
    if (auto *Attributes = GetOwner()->FindComponentByClass<ULxCharacterAttributeComponent>())
        Attributes->RefreshCharacterMovementSpeed();
}

void ULxSkillMovementRestriction::Apply(ACharacter *Target, bool bRoot)
{
    if (!Target || !Target->HasAuthority())
        return;
    auto *Control = Target->FindComponentByClass<ULxSkillMovementRestriction>();
    if (!Control)
    {
        Control = NewObject<ULxSkillMovementRestriction>(Target);
        Target->AddInstanceComponent(Control);
        Control->RegisterComponent();
    }
    const double Now = Target->GetWorld()->GetTimeSeconds();
    if (bRoot)
        Control->RootUntil = Now + 2.50;
    else
        Control->SlowUntil = Now + 2.00;
    Control->UpdateTimers();
}

void ULxSkillMovementRestriction::ApplyHaste(ACharacter* Target, float Bonus, float Duration)
{
    if (!Target || !Target->HasAuthority()) return;
    auto* Control = Target->FindComponentByClass<ULxSkillMovementRestriction>();
    if (!Control)
    {
        Control = NewObject<ULxSkillMovementRestriction>(Target);
        Target->AddInstanceComponent(Control);
        Control->RegisterComponent();
    }
    Control->HasteExpiries.Add(Bonus, Target->GetWorld()->GetTimeSeconds() + Duration);
    Control->UpdateTimers();
}

void ULxSkillMovementRestriction::UpdateTimers()
{
    const double Now = GetWorld()->GetTimeSeconds();
    Factor = RootUntil > Now ? 0.00f : (SlowUntil > Now ? 0.50f : 1.00f);
    float Bonus = 0.00f;
    double End = TNumericLimits<double>::Max();
    if (RootUntil > Now) End = RootUntil;
    if (SlowUntil > Now) End = FMath::Min(End, SlowUntil);
    for (auto It = HasteExpiries.CreateIterator(); It; ++It)
    {
        if (It.Value() <= Now) { It.RemoveCurrent(); continue; }
        Bonus = FMath::Max(Bonus, It.Key());
        End = FMath::Min(End, It.Value());
    }
    Factor *= 1.00f + Bonus;
    RefreshSpeed();
    if (End < TNumericLimits<double>::Max())
    {
        GetWorld()->GetTimerManager().SetTimer(Expiry, this, &ThisClass::UpdateTimers, FMath::Max(0.01, End - Now), false);
    }
}

ALxBattleFieldUnit::ALxBattleFieldUnit()
{
    Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("范围判定"));
    Sphere->SetupAttachment(GetRootComponent());
    Sphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("范围光环"));
    Ring->SetupAttachment(GetRootComponent());
    Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Ring->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
        TEXT("/Game/项目内容/功能资产/技能资产/技能单元实体/光环效果/可视化模型/光环圆环_1米"));
    Ring->SetStaticMesh(Mesh.Object);
}

void ALxBattleFieldUnit::ActivateSkillUnit_Implementation()
{
    if (IsSkillUnitActive())
        return;
    ACharacter *Caster = Cast<ACharacter>(GetOwner());
    if (!Caster)
        Caster = Cast<ACharacter>(GetInstigator());
    Sphere->SetSphereRadius(RadiusMeters * 100.00f);
    if (HasAuthority() && Caster)
    {
        const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
        if (Action == ELxBattleFieldAction::Dash)
        {
            FHitResult Stop;
            Caster->AddActorWorldOffset(Forward * 420.00, true, &Stop);
        }
        FVector Center = Caster->GetActorLocation();
        if (Action == ELxBattleFieldAction::Shield || Action == ELxBattleFieldAction::Slam ||
            Action == ELxBattleFieldAction::Dash || Action == ELxBattleFieldAction::Roots)
            Center += Forward * (RadiusMeters * 100.00f);
        SetActorLocation(Center);
        OnSkillUnitHit.AddUObject(this, &ThisClass::ReactToHit);
    }
    if (Ring->GetStaticMesh())
    {
        const float Width = FMath::Max(1.0f, float(Ring->GetStaticMesh()->GetBounds().BoxExtent.X));
        Ring->SetRelativeScale3D(FVector(RadiusMeters * 100.0f / Width, RadiusMeters * 100.0f / Width, 0.25f));
        Ring->SetRelativeLocation(FVector(0, 0, -55));
    }
    if (Effect && GetNetMode() != NM_DedicatedServer)
        UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, GetRootComponent(), NAME_None, FVector::ZeroVector,
                                                     FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset, true);
    Super::ActivateSkillUnit_Implementation();
    if (Action == ELxBattleFieldAction::Spin && HasAuthority() && IsSkillUnitActive())
        GetWorldTimerManager().SetTimer(SpinTimer, this, &ThisClass::SweepAgain, 0.30f, true);
}

void ALxBattleFieldUnit::SweepAgain()
{
    if (!IsSkillUnitActive() || !IsValid(GetOwner()))
    {
        GetWorldTimerManager().ClearTimer(SpinTimer);
        return;
    }
    SetActorLocation(GetOwner()->GetActorLocation());
    ScanCurrentAreaTargets();
}

void ALxBattleFieldUnit::ReactToHit(ALxSkillUnitActor *, const FLxSkillUnitResult &Hit)
{
    for (AActor *Actor : Hit.HitTargets)
    {
        ACharacter *Target = Cast<ACharacter>(Actor);
        if (!Target)
            continue;
        if (Action == ELxBattleFieldAction::Frost || Action == ELxBattleFieldAction::Roots)
            ULxSkillMovementRestriction::Apply(Target, Action == ELxBattleFieldAction::Roots);
        if (Action == ELxBattleFieldAction::Shield || Action == ELxBattleFieldAction::Slam)
        {
            const FVector Push = GetActorForwardVector().GetSafeNormal2D();
            Target->LaunchCharacter(Push * (Action == ELxBattleFieldAction::Shield ? 650.00 : 180.00) + FVector(0, 0, 200),
                                    true, true);
        }
    }
}

ALxSkeletonGuardUnit::ALxSkeletonGuardUnit()
{
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 0.05f;
    USphereComponent *Body = CreateDefaultSubobject<USphereComponent>(TEXT("守卫碰撞"));
    USceneComponent *OriginalRoot = GetRootComponent();
    SetRootComponent(Body);
    OriginalRoot->SetupAttachment(Body);
    Body->InitSphereRadius(30);
    Body->SetCollisionProfileName(TEXT("Pawn"));
    Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    Figure = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("守卫外观"));
    Figure->SetupAttachment(Body);
    Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
        TEXT("/Game/项目内容/功能资产/技能资产/战技表现/骨卫/骨卫/StaticMeshes/骨卫"));
    Figure->SetStaticMesh(Mesh.Object);
}

void ALxSkeletonGuardUnit::ActivateSkillUnit_Implementation()
{
    Super::ActivateSkillUnit_Implementation();
    if (!HasAuthority())
        return;
    Expires = GetWorld()->GetTimeSeconds() + 8.00;
    if (AActor *Source = GetOwner())
        SetActorLocation(Source->GetActorLocation() + Source->GetActorRightVector() * 90.00, true);
}

void ALxSkeletonGuardUnit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority() || !IsSkillUnitActive())
        return;
    const double Now = GetWorld()->GetTimeSeconds();
    AActor *Caster = GetOwner();
    if (!IsValid(Caster) || Now >= Expires)
    {
        FinishSkillUnit(MakeSkillUnitResult(ELxSkillUnitResultType::Completed, true));
        Destroy();
        return;
    }
    TArray<FOverlapResult> Nearby;
    GetWorld()->OverlapMultiByObjectType(Nearby, GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
                                         FCollisionShape::MakeSphere(800.00f));
    AActor *Enemy = nullptr;
    double Best = FMath::Square(800.00);
    for (const FOverlapResult &Overlap : Nearby)
    {
        AActor *Candidate = Overlap.GetActor();
        if (!IsValid(Candidate) || !GetSkillDetectionComponent()->IsTargetCandidateValid(Candidate))
            continue;
        const double Dist = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
        if (Dist < Best)
        {
            Enemy = Candidate;
            Best = Dist;
        }
    }
    const FVector Goal = Enemy ? Enemy->GetActorLocation() : Caster->GetActorLocation();
    const FVector Delta = Goal - GetActorLocation();
    const FVector Direction = Delta.GetSafeNormal2D();
    if (!Direction.IsNearlyZero())
        SetActorRotation(Direction.Rotation());
    FHitResult Ground;
    FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(SkeletonFooting), false, this);
    GroundQuery.AddIgnoredActor(Caster);
    const FVector Position = GetActorLocation();
    if (GetWorld()->LineTraceSingleByObjectType(Ground, Position + FVector(0, 0, 75), Position - FVector(0, 0, 250),
                                                FCollisionObjectQueryParams(ECC_WorldStatic), GroundQuery))
        AddActorWorldOffset(
            FVector(0, 0,
                    FMath::Clamp(Ground.ImpactPoint.Z + 85.00 - Position.Z, -200.00 * DeltaSeconds, 200.00 * DeltaSeconds)),
            true);
    if (Delta.Size2D() > 110.00)
        AddActorWorldOffset(Direction * FMath::Min(Delta.Size2D() - 100.00, DeltaSeconds * 360.00), true);
    else if (Enemy && Delta.SizeSquared() <= FMath::Square(150.00) && Now >= NextAttack)
    {
        NotifySpawnedEntityHitTarget(this, Enemy);
        NextAttack = Now + 1.00;
    }
}

ALxPiercingArrowUnit::ALxPiercingArrowUnit()
{
    auto *Tip = CreateDefaultSubobject<USphereComponent>(TEXT("箭头判定"));
    Tip->SetupAttachment(GetRootComponent());
    Tip->InitSphereRadius(18.00f);
    Tip->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    Tip->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    auto *Shaft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("箭身"));
    Shaft->SetupAttachment(Tip);
    Shaft->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
        TEXT("/Game/项目内容/功能资产/技能资产/战技表现/羽箭/羽箭/StaticMeshes/羽箭"));
    Shaft->SetStaticMesh(Mesh.Object);
}

ALxLightningOrbUnit::ALxLightningOrbUnit()
{
    auto* Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("雷球判定"));
    Sphere->SetupAttachment(GetRootComponent());
    Sphere->InitSphereRadius(32.00f);
    Sphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    Sphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    auto* Orb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("雷球"));
    Orb->SetupAttachment(Sphere);
    Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/项目内容/功能资产/技能资产/战技表现/雷弧/雷弧/Materials/雷弧材质"));
    Orb->SetStaticMesh(Mesh.Object);
    Orb->SetMaterial(0, Material.Object);
    Orb->SetRelativeScale3D(FVector(0.64f));
    Orb->SetCastShadow(false);
}

void ALxLightningOrbUnit::ConfigureProjectilePrimaryCollision()
{
    ConfigureProjectileCollisionAsRoot();
}

ALxLightningRayUnit::ALxLightningRayUnit()
{
    auto *Beam = CreateDefaultSubobject<UCapsuleComponent>(TEXT("电弧判定"));
    Beam->SetupAttachment(GetRootComponent());
    Beam->InitCapsuleSize(32.00f, 900.00f);
    Beam->SetRelativeRotation(FRotator(90, 0, 0));
    Beam->SetRelativeLocation(FVector(900, 0, 0));
    Beam->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    auto *Arc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("雷霆电弧"));
    Arc->SetupAttachment(GetRootComponent());
    Arc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(
        TEXT("/Game/项目内容/功能资产/技能资产/战技表现/雷弧/雷弧/StaticMeshes/雷弧"));
    Arc->SetStaticMesh(Mesh.Object);
    Arc->SetCastShadow(false);
}

void ALxPiercingArrowUnit::ConfigureProjectilePrimaryCollision()
{
    ConfigureProjectileCollisionAsRoot();
}
