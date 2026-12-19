#include "LxBattleSkillUnits.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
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
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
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
    if (auto *Attributes = GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>())
        Attributes->RefreshCharacterMovementSpeed();
}

void ULxSkillMovementRestriction::Apply(ACharacter *Target, bool bRoot, float SlowFactor, float SlowSeconds)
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
        Control->SlowExpiries.Add(FMath::Clamp(SlowFactor, 0.00f, 1.00f), Now + FMath::Max(SlowSeconds, 0.01f));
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
    Factor = RootUntil > Now ? 0.00f : 1.00f;
    float Bonus = 0.00f;
    double End = TNumericLimits<double>::Max();
    if (RootUntil > Now) End = RootUntil;
    for (auto It = SlowExpiries.CreateIterator(); It; ++It)
    {
        if (It.Value() <= Now) { It.RemoveCurrent(); continue; }
        Factor = FMath::Min(Factor, It.Key());
        End = FMath::Min(End, It.Value());
    }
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
            if (auto* Data = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>())
                Data->LaunchByVelocity(Push * (Action == ELxBattleFieldAction::Shield ? 6.50 : 1.80) + FVector(0.00, 0.00, 2.00),
                                    true, true);
        }
    }
}

void ALxLightningRayUnit::EmitHammerChain(ALxBaseCharacter& Caster, const FLxSkillUnitResult& Hit)
{
    UWorld* World = Caster.GetWorld();
    const auto* Faction = Caster.FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!Caster.HasAuthority() || !World || !Faction || Hit.HitTargets.IsEmpty() || !IsValid(Hit.HitTargets[0])) return;

    TSet<AActor*> Touched;
    for (AActor* Target : Hit.HitTargets) Touched.Add(Target);
    AActor* Origin = Hit.HitTargets[0];
    for (int32 Hop = 0; Hop < 2; ++Hop)
    {
        if (!IsValid(Origin)) break;
        const FVector Start = Origin->GetActorLocation();
        TArray<FOverlapResult> Overlaps;
        World->OverlapMultiByObjectType(Overlaps, Start, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
            FCollisionShape::MakeSphere(600.00f));
        ALxBaseCharacter* Next = nullptr;
        double Closest = FMath::Square(600.00);
        for (const FOverlapResult& Overlap : Overlaps)
        {
            auto* Candidate = Cast<ALxBaseCharacter>(Overlap.GetActor());
            const auto* Attributes = IsValid(Candidate) ? Candidate->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
            if (!Attributes || Candidate == &Caster || Touched.Contains(Candidate) || Candidate->IsInvulnerable()
                || !Attributes->IsCharacterAlive()
                || Faction->GetCharacterFactionRelation(Candidate) != ELxCharacterFactionRelation::Hostile) continue;
            const FVector End = Candidate->GetActorLocation();
            const double Distance = FVector::DistSquared(Start, End);
            if (Distance >= Closest) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(HammerLightning), true, &Caster);
            Query.AddIgnoredActor(Origin);
            Query.AddIgnoredActor(Candidate);
            if (World->LineTraceTestByChannel(Start, End, ECC_Visibility, Query)) continue;
            Next = Candidate;
            Closest = Distance;
        }
        if (!Next) break;

        FLxEffectPackage Source, Out;
        Source.SourceContext.SourceActor = &Caster;
        Source.SourceContext.SourceObject = &Caster;
        Source.SourceContext.SourceType = ELxEffectPackageSource::Equipment;
        Source.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
        auto& Damage = Source.DamageEffects.AddDefaulted_GetRef();
        Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
        Damage.DamageValue = Hop == 0 ? 24.00f : 16.00f;
        auto& Value = Damage.DamageValues.AddDefaulted_GetRef();
        Value.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.雷霆伤害"));
        Value.DamageValue = Damage.DamageValue;
        const FVector Segment = Next->GetActorLocation() - Start;
        if (Caster.FindComponentByClass<ULxCharacterDataTransactionComponent>()->BuildOutgoingEffectPackage(Source, Next, Out))
            Caster.FindComponentByClass<ULxCharacterDataTransactionComponent>()->SendEffectPackageToTarget(Out, Next);

        const FTransform Transform(Segment.Rotation(), Start);
        auto* Arc = World->SpawnActorDeferred<ALxLightningRayUnit>(ALxLightningRayUnit::StaticClass(), Transform,
            &Caster, &Caster, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Arc)
        {
            Arc->SetAutoActivateSkillUnit(false);
            Arc->FinishSpawning(Transform);
            FLxSkillRaySpec Visual;
            // 现有雷弧胶囊的长度为 18.00 米，按两目标间的实际距离缩放表现。
            Visual.RayLengthMultiplier = static_cast<float>(Segment.Size() / 1800.00);
            Arc->InitializeRayParameters(Visual);
            Arc->SetLifeSpan(0.30f);
        }
        Touched.Add(Next);
        Origin = Next;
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
