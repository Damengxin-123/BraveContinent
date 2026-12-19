#include "LxManagedArrow.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
ALxManagedArrow::ALxManagedArrow()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetReplicateMovement(true);
    auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("箭身"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Arrow(TEXT("/Game/项目内容/功能资产/技能资产/战技表现/羽箭/羽箭/StaticMeshes/羽箭"));
    Mesh->SetStaticMesh(Arrow.Object);
}

bool ALxManagedArrow::IsPhysicalAmmo(FGameplayTag Ammo)
{
    const FName Name = Ammo.GetTagName();
    return Name == TEXT("物品.材料.箭矢") || Name == TEXT("物品.材料.锯齿骨箭") || Name == TEXT("物品.材料.秘银破魔矢");
}

void ALxManagedArrow::Configure(float Draw, bool bMagic, FGameplayTag Ammo, FName LauncherId)
{
    ConsumedAmmo = bMagic ? FGameplayTag() : Ammo;
    Launcher = bMagic ? NAME_None : LauncherId;
    RemainingMeters = FMath::Lerp(6.00f, 30.00f, Draw);
    // 林间步履仅加长实体箭矢的飞行距离。
    const auto* Archer = Cast<ALxPlayerCharacter>(GetInstigator());
    if (!bMagic && Archer && Archer->GetCharacterRace() == ELxCharacterRaceType::Elves) RemainingMeters *= 1.10f;
    Speed = FMath::Lerp(12.00f, 36.00f, Draw);
    Damage = FMath::Lerp(6.00f, 24.00f, Draw) * (bMagic ? 1.25f : 1.00f);
    if (Launcher == TEXT("物品.装备.武器.弓.海风猎弓"))
    {
        Speed *= 1.20f;
        CriticalChanceBonus = 0.05f;
    }
    if (Launcher == TEXT("物品.装备.武器.弓.星耀猎弓"))
    {
        RemainingMeters *= 1.35f;
        Damage *= 1.25f;
    }
    if (Launcher == TEXT("物品.装备.武器.弩.矮人连发机关弩"))
    {
        // 机关弩使用相同箭种；以单发伤害换取整匣射速。
        Damage *= 0.75f;
        RemainingMeters *= 0.80f;
    }
}

bool ALxManagedArrow::ApplyArrowDamage(AActor* Target, float Amount, FVector Point, bool bInitialHit, bool bBlocked)
{
    auto* Source = Shooter.Get();
    auto* Process = Source ? Source->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
    if (!Process) return false;
    if (!IsValid(Source) || !IsValid(Target)) return false;
    FLxEffectPackage Base, Out;
    Base.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
    Base.SourceContext.SourceActor = Source;
    Base.SourceContext.SourceObject = bInitialHit ? static_cast<UObject*>(this) : Source;
    Base.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
    auto& Effect = Base.DamageEffects.AddDefaulted_GetRef();
    Effect.DamageValue = Amount;
    if (bInitialHit && Launcher == TEXT("物品.装备.武器.弓.星耀猎弓")) Effect.ArmorPenetration = 0.15f;
    // 琥珀猎弓加成作用于完整的首次命中输出，流血后续结算沿用原规则。
    bool bAmberTarget = false;
    if (bInitialHit && Launcher == TEXT("物品.装备.武器.弓.琥珀猎弓"))
    {
        const auto* Beast = Cast<ALxAICharacter>(Target);
        const FGameplayTag Plant = FGameplayTag::RequestGameplayTag(TEXT("目标种类.植物"), false);
        bAmberTarget = (Beast && Beast->HasTameableNature()) || (Plant.IsValid() && Cast<ALxBaseCharacter>(Target) && Cast<ALxBaseCharacter>(Target)->TargetKinds.HasTag(Plant));
    }
    if (bInitialHit && ConsumedAmmo.GetTagName() == TEXT("物品.材料.锯齿骨箭"))
        Effect.ArmorPenetration = 0.15f;
    if (bInitialHit && ConsumedAmmo.GetTagName() == TEXT("物品.材料.秘银破魔矢"))
    {
        Effect.ShieldPenetration = 0.35f;
        const auto Abyss = FGameplayTag::RequestGameplayTag(TEXT("目标种类.深渊"), false);
        if (Abyss.IsValid() && Cast<ALxBaseCharacter>(Target) && Cast<ALxBaseCharacter>(Target)->TargetKinds.HasTag(Abyss)) Effect.DamageValue *= 1.20f;
    }
    // 无甲目标会跳过护甲计算，箭矢伤害也必须有独立明细供最终结算读取。
    Effect.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
    FLxDamageValue& ArrowDamage = Effect.DamageValues.AddDefaulted_GetRef();
    ArrowDamage.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
    ArrowDamage.DamageValue = Effect.DamageValue;
    if (!Process->BuildOutgoingEffectPackage(Base, Target, Out)) return false;
    if (bAmberTarget)
    {
        constexpr float AmberDamageMultiplier = 1.15f;
        for (FLxDamageEffect& OutEffect : Out.DamageEffects)
        {
            OutEffect.DamageValue *= AmberDamageMultiplier;
            for (FLxDamageValue& Value : OutEffect.DamageValues)
                Value.DamageValue *= AmberDamageMultiplier;
        }
    }
    // 由服务端实际盾面接触得出，继续走现有格挡减伤计算。
    for (FLxDamageEffect& OutEffect : Out.DamageEffects) OutEffect.bBlocked = bBlocked;
    Out.Impact.Direction = GetActorForwardVector();
    Out.Impact.Point = Point;
    Out.Impact.bHasPoint = true;
    return Process->SendEffectPackageToTarget(Out, Target);
}

void ALxManagedArrow::TickBleeding()
{
    auto* Target = BleedingTarget.Get();
    auto* T = Target ? Target->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
    if (!T || !T->IsCharacterAlive()
        || !ApplyArrowDamage(Target, Damage * 0.20f, Target->GetActorLocation(), false)
        || --BleedingTicksRemaining <= 0)
        Destroy();
}

void ALxManagedArrow::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;
    const float Travel = FMath::Min(RemainingMeters, Speed * DeltaSeconds);
    const FVector Start = GetActorLocation();
    const FVector Direction = GetActorForwardVector();
    const FVector End = Start + Direction * (Travel * 100.00f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LxManagedArrow), false, Shooter.Get());
    Query.AddIgnoredActor(this);
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Objects, FCollisionShape::MakeSphere(2.00f), Query))
    {
        auto* Target = Hit.GetActor();
        auto* T = Target ? Target->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
        if (T && Shooter.IsValid())
        {
            bool bBlocked = T->CanBlockContact(Hit.GetComponent(), Direction);
            if (bBlocked)
            {
                FLxBlockHitResult Block;
                Block.AttackerActor = Shooter.Get();
                Block.HitLocation = Hit.ImpactPoint;
                bBlocked = T->ConfirmBlock(Block);
            }
            if (T->IsCharacterAlive() && ApplyArrowDamage(Target, Damage, Hit.ImpactPoint, true, bBlocked)
                && !bBlocked && ConsumedAmmo.GetTagName() == TEXT("物品.材料.锯齿骨箭") && T->IsCharacterAlive())
            {
                BleedingTarget = Target;
                BleedingTicksRemaining = 3;
                SetActorHiddenInGame(true);
                SetActorTickEnabled(false);
                GetWorldTimerManager().SetTimer(BleedingTimer, this, &ThisClass::TickBleeding, 1.00f, true);
                SetLifeSpan(4.00f);
                return;
            }
        }
        else if (Hit.GetActor()) UGameplayStatics::ApplyDamage(Hit.GetActor(), Damage, Shooter.IsValid() ? Shooter->GetInstigatorController() : nullptr, this, nullptr);
        Destroy();
        return;
    }
    SetActorLocation(End);
    RemainingMeters -= Travel;
    if (RemainingMeters <= 0.00f) Destroy();
}
