#include "LxManagedAttackModules.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"
#include "LxManagedSkillCastModule.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitGroup.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxRetargetedCharacterMesh.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxBreakableComponent.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/OverlapResult.h"

/** 雷鸣战锤只在命中未被格挡时向可见的附近敌人传播。 */
static void ManagedHammerChain(ALxBaseCharacter& Caster, const FLxSkillUnitResult& Hit)
{
    UWorld* World = Caster.GetWorld();
    auto* Faction = Caster.FindComponentByClass<ULxCharacterDataTransactionComponent>();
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
            if (!Attributes || Candidate == &Caster || Touched.Contains(Candidate) || Attributes->HasStateTag(LxTag_CharacterState_Combat_Invulnerable)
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
        if (Faction->BuildOutgoingEffectPackage(Source, Next, Out))
            Faction->SendEffectPackageToTarget(Out, Next);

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

bool ULxManagedMeleeModule::Start(const FLxMeleeAttackRequest& Input, FGuid CastId)
{
	auto* C = Combat();
	if (!Input.IsValid() || !IsValid(Input.WeaponCollision) || !Owner() || !Owner()->HasAuthority()
		|| Input.WeaponCollision->GetOwner() != Owner() || !Data() || !Data()->IsCharacterAlive()
		|| C->State.Action != ELxCombatAction::Idle) return false;
	if (CastId.IsValid())
	{
		if (Data()->GetManagedCastId() != CastId) return false;
		C->State.Id = CastId;
		C->State.Skill = Input.SkillIDTag;
		C->State.Action = ELxCombatAction::Weapon;
		C->Started = GetWorld()->GetTimeSeconds();
	}
	else
	{
		if (!C->StartBody(ELxCombatAction::Weapon, ELxCharacterMotionType::Attack, Input.SkillIDTag, Input.AttackMontage)) return false;
		bFacing = true;
		Data()->SetCastFacing(true, Owner()->GetActorForwardVector());
	}
	Request = Input;
	Request.MaxHitCount = FMath::Max(0, Input.MaxHitCount);
	Data()->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Attacking, TEXT("战斗近身攻击"));
	Open();
	return true;
}

FTransform ULxManagedMeleeModule::Transform() const
{
	if (Request.WeaponCollision) return Request.WeaponCollision->GetComponentTransform();
	const FName Bone = Combat()->State.Action == ELxCombatAction::RightPunch ? TEXT("hand_r") : TEXT("hand_l");
	if (auto* Mesh = Owner()->FindComponentByClass<ULxRetargetedCharacterMesh>(); Mesh && Mesh->DoesSocketExist(Bone))
		return Mesh->GetSocketTransform(Bone);
	if (auto* Mesh = Owner()->FindComponentByClass<USkeletalMeshComponent>(); Mesh && Mesh->DoesSocketExist(Bone))
		return Mesh->GetSocketTransform(Bone);
	return FTransform(Owner()->GetActorRotation(), Owner()->GetActorLocation() + Owner()->GetActorForwardVector() * 60.00);
}

void ULxManagedMeleeModule::Open()
{
	auto* C = Combat();
	if (C->State.bWindow || !C->State.Id.IsValid()) return;
	C->State.bWindow = true;
	Previous = Transform();
	Seen.Reset();
	Count = 0;
	bChain = false;
	// 技能窗口以原动画秒数配置，和可见挥击、服务器事件采用同一时间倍率。
	const auto Playback = Data()->GetActionPlayback();
	const float Rate = Playback.StateId == C->State.Id ? FMath::Max(0.01f, Playback.EffectiveRate) : 1.00f;
	EndTime = Node && Node->WeaponWindowSeconds > 0.00f ? GetWorld()->GetTimeSeconds() + Node->WeaponWindowSeconds / Rate : -1.00;
	if (auto* Weapon = Request.WeaponCollision.Get())
	{
		if (Request.SourceSkillUnitGroup) Weapon->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::Overlap);
		if (Weapon == C->WeaponBox) Weapon->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	if (Cast<ALxBaseCharacter>(Owner())) ULxGameplayAudioComponent::Emit(Owner(), Request.WeaponCollision ? ELxGameplaySound::Swing : ELxGameplaySound::Punch);
	C->Publish();
	Sweep();
}

void ULxManagedMeleeModule::Close(bool bCompleted)
{
	auto* C = Combat();
	if (bCompleted && C->State.bWindow && !bSweeping) Sweep();
	C->State.bWindow = false;
	if (auto* Weapon = Request.WeaponCollision.Get())
	{
		Weapon->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::Overlap);
		if (Weapon == C->WeaponBox) Weapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	auto* Unit = ContactUnit.Get();
	ContactUnit.Reset();
	Pending.Reset();
	Node = nullptr;
	Seen.Reset();
	EndTime = -1.00;
	if (Unit && Unit->IsSkillUnitActive())
	{
		if (bCompleted) Unit->StopSkillUnit();
		else Unit->CancelSkillUnit();
	}
}

void ULxManagedMeleeModule::Overlap(UPrimitiveComponent* Weapon, AActor* Other, UPrimitiveComponent* Part, int32 BodyIndex, bool bSweep, const FHitResult& HitResult)
{
	if (!Combat()->State.bWindow || Weapon != Request.WeaponCollision || !IsValid(Other) || Other == Owner() || !Part) return;
	auto* T = Other->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const auto Dir = (Other->GetActorLocation() - Owner()->GetActorLocation()).GetSafeNormal();
	FHitResult Contact = HitResult;
	Contact.Component = Part;
	if (!bSweep) Contact.ImpactPoint = Part->GetComponentLocation();
	Hit(Other, Contact, Dir, T && T->CanBlockContact(Part, Dir));
}

void ULxManagedMeleeModule::Sweep()
{
	auto* C = Combat();
	if (!C->State.bWindow || bSweeping || !GetWorld()) return;
	if (C->State.Action == ELxCombatAction::Weapon && !IsValid(Request.WeaponCollision))
	{
		C->FinishBody(true);
		return;
	}
	TGuardValue<bool> GuardSweep(bSweeping, true);
	const auto Id = C->State.Id;
	const auto Current = Transform();
	auto* Box = Cast<UBoxComponent>(Request.WeaponCollision);
	const FVector Extent = Box ? Box->GetScaledBoxExtent() : (Request.WeaponCollision ? Request.WeaponCollision->Bounds.BoxExtent : FVector(9.00));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ManagedWeaponSweep), false, Owner());
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	TMap<AActor*, FHitResult> Hits;
	TSet<AActor*> Blocked;
	const FVector Direction = (Current.GetLocation() - Previous.GetLocation()).GetSafeNormal(UE_SMALL_NUMBER, Owner()->GetActorForwardVector());
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(FMath::RadiansToDegrees(Previous.GetRotation().AngularDistance(Current.GetRotation())) / 5.00), 1, 36);
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const double A = double(Step) / Steps, B = double(Step + 1) / Steps;
		TArray<FHitResult> Batch;
		GetWorld()->SweepMultiByObjectType(Batch, FMath::Lerp(Previous.GetLocation(), Current.GetLocation(), A),
			FMath::Lerp(Previous.GetLocation(), Current.GetLocation(), B), FQuat::Slerp(Previous.GetRotation(), Current.GetRotation(), B),
			Objects, FCollisionShape::MakeBox(Extent), Params);
		for (const auto& Contact : Batch)
		{
			auto* Target = Contact.GetActor();
			if (!IsValid(Target) || Target == Owner()) continue;
			auto* T = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>();
			if (!T && !Target->FindComponentByClass<ULxBreakableComponent>()) continue;
			const FVector Incoming = Target->GetActorLocation() - Owner()->GetActorLocation();
			if (T && T->CanBlockContact(Contact.GetComponent(), Incoming)) Blocked.Add(Target);
			if (!Hits.Contains(Target) || !Contact.BoneName.IsNone()) Hits.Add(Target, Contact);
		}
	}
	Previous = Current;
	for (const auto& Pair : Hits)
	{
		if (Id != C->State.Id || !C->State.bWindow) break;
		if (IsValid(Pair.Key)) Hit(Pair.Key, Pair.Value, Direction, Blocked.Contains(Pair.Key));
	}
}

void ULxManagedMeleeModule::Hit(AActor* Target, const FHitResult& Impact, FVector Direction, bool bBlocked)
{
	auto* C = Combat();
	if ((!Request.bAllowRepeatedHitSameTarget && Seen.Contains(Target)) || (Request.MaxHitCount > 0 && Count >= Request.MaxHitCount)) return;
	auto* T = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (T && !T->IsCharacterAlive()) return;
	FVector Point = Impact.bStartPenetrating ? Transform().GetLocation() : FVector(Impact.ImpactPoint);
	if (Impact.bStartPenetrating && Impact.GetComponent())
	{
		FVector Closest;
		if (Impact.GetComponent()->GetClosestPointOnCollision(Point, Closest, Impact.BoneName) >= 0.00f) Point = Closest;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ManagedMeleeSight), false, Owner());
	Query.AddIgnoredActor(Target);
	if (GetWorld()->LineTraceTestByChannel(Owner()->GetActorLocation(), Point, ECC_Visibility, Query)) return;
	const auto Id = C->State.Id;
	const float Damage = Request.WeaponCollision ? (C->MainDef ? C->MainDef->Damage : 30.00f) : 8.00f;
	Seen.Add(Target);
	++Count;
	if (!T)
	{
		const auto* Breakable = Target->FindComponentByClass<ULxBreakableComponent>();
		if (Breakable && Breakable->CanBreak() && Target->CanBeDamaged())
			UGameplayStatics::ApplyDamage(Target, Damage, Owner()->GetInstigatorController(), Owner(), nullptr);
		return;
	}
	FLxMeleeAttackHitResult Report;
	Report.SkillIDTag = C->State.Skill;
	Report.SourceSkillUnitGroup = Request.SourceSkillUnitGroup;
	Report.HitTarget = Target;
	Report.HitComponent = Impact.GetComponent();
	Report.HitLocation = Point;
	if (bBlocked)
	{
		FLxBlockHitResult Block;
		Block.AttackerActor = Owner();
		Block.WeaponCollision = Request.WeaponCollision;
		Block.AttackSkillIDTag = C->State.Skill;
		Block.HitLocation = Point;
		bBlocked = T->ConfirmBlock(Block);
		if (C->State.Id != Id) return;
	}
	if (Request.SourceSkillUnitGroup)
	{
		if (bBlocked) { C->FinishBody(true); return; }
		FLxMeleeHitContext Context;
		Context.HitTarget = Target;
		Context.HitLocation = Point;
		if (!Request.SourceSkillUnitGroup->ReceiveMeleeWeaponHit(Context))
		{
			if (C->State.Id == Id) { Seen.Remove(Target); --Count; }
			return;
		}
	}
	else
	{
		FLxSkillUnitResult Result;
		Result.bSuccess = true;
		Result.ResultType = ELxSkillUnitResultType::Hit;
		Result.HitTargets.Add(Target);
		Result.HitTargetLocations.Add(Target->GetActorLocation());
		Result.HitLocations.Add(Point);
		Result.SourceToTargetDirections.Add(Direction);
		Result.HitNormals.Add(Impact.ImpactNormal);
		Result.WeaponHitBone = Impact.BoneName;
		Result.bWeaponHitBlocked = bBlocked;
		Result.SourceUnit = Request.SourceEquipment;
		if (!Node || Node->EntryPackageIndex == INDEX_NONE) WeaponDamage(Target, Result, Damage);
		if (C->State.Id == Id && Node)
		{
			if (ContactUnit.IsValid()) ContactUnit->Report(Result);
			else Pending.Add(Result);
		}
	}
	if (auto* Transaction = Data()) Transaction->OnMeleeAttackHit.Broadcast(Report);
}

void ULxManagedMeleeModule::WeaponDamage(AActor* Target, const FLxSkillUnitResult& Result, float WeaponDamage)
{
	auto* CombatTransaction = Data();
	auto* Caster = Owner();
	if (!CombatTransaction || !Caster) return;
	auto* SourceWeapon = Cast<ULxEquipment>(Request.SourceEquipment.Get());
	if (SourceWeapon && SourceWeapon->ItemIDTag().GetTagName() == TEXT("物品.装备.武器.枪.长枪"))
	{
		const FVector Toward = (Caster->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
		const auto* Movement = Target->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		const double Threshold = Movement && !Movement->IsSprintRequested() ? FMath::Max(200.00, 0.90 * Movement->GetHighSpeedThreshold() * 100.00) : 200.00;
		if (Target->GetVelocity().Size2D() >= Threshold && FVector::DotProduct(Toward, Target->GetVelocity().GetSafeNormal2D()) > 0.50)
			WeaponDamage *= 1.20f;
	}
	FLxEffectPackage Source, Out;
	Source.SourceContext.SourceType = SourceWeapon ? ELxEffectPackageSource::Equipment : ELxEffectPackageSource::CharacterDefault;
	Source.SourceContext.SourceActor = Caster;
	Source.SourceContext.SourceObject = SourceWeapon;
	Source.SourceContext.SourceIDTag = Combat()->State.Skill;
	if (ContactUnit.IsValid()) Source.FeedbackFlow = ContactUnit->SkillUnitSpec.FeedbackFlow;
	Source.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	auto& Damage = Source.DamageEffects.AddDefaulted_GetRef();
	Damage.DamageValue = WeaponDamage * (Node ? Node->WeaponDamageScale : 1.00f);
	auto* Weapon = Cast<ULxEquipment>(Result.SourceUnit);
	const FName Item = Weapon ? Weapon->ItemIDTag().GetTagName() : NAME_None;
	if (Item == TEXT("物品.装备.钉头锤")) Damage.ArmorPenetration = 0.15f;
	float BackstabMultiplier = 1.00f;
	if (Item == TEXT("物品.装备.骨柄匕首"))
	{
		// 背刺由目标朝向与攻击者位置决定，和瞄准角度无关。
		const FVector ToCaster = (Caster->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(Target->GetActorForwardVector().GetSafeNormal2D(), ToCaster) < -0.50)
			BackstabMultiplier = 1.25f;
	}
	if (Item == TEXT("物品.装备.武器.剑.单手剑.星耀长剑"))
	{
		const auto* Character = Cast<ALxBaseCharacter>(Target);
		const FGameplayTag Abyss = FGameplayTag::RequestGameplayTag(TEXT("目标种类.深渊"), false);
		if (Character && Abyss.IsValid() && Character->TargetKinds.HasTag(Abyss)) Damage.DamageValue *= 1.15f;
		auto& Steel = Damage.DamageValues.AddDefaulted_GetRef();
		Steel.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
		Steel.DamageValue = Damage.DamageValue;
		auto& Starlight = Damage.DamageValues.AddDefaulted_GetRef();
		Starlight.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.星辰伤害"));
		Starlight.DamageValue = Damage.DamageValue * 0.12f;
		Damage.DamageValue += Starlight.DamageValue;
	}
	else
	{
		// 与带元素分量的武器一样，物理伤害需要独立明细才能在无甲目标上结算。
		auto& Physical = Damage.DamageValues.AddDefaulted_GetRef();
		Physical.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
		Physical.DamageValue = Damage.DamageValue;
	}
	Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
	if (CombatTransaction->BuildOutgoingEffectPackage(Source, Target, Out))
	{
		// 背刺放大整次武器命中的输出，护甲仍由承伤流程结算。
		Out.ScaleOutgoingDamage((ContactUnit.IsValid() ? ContactUnit->SkillUnitSpec.ReleasePower : 1.00f) * BackstabMultiplier);
		Out.Impact.Direction = Result.SourceToTargetDirections[0];
		Out.Impact.Point = Result.HitLocations[0];
		Out.Impact.Bone = Result.WeaponHitBone;
		Out.Impact.bHasPoint = true;
		for (auto& Effect : Out.DamageEffects) Effect.bBlocked = Result.bWeaponHitBlocked;
		const bool bHit = CombatTransaction->SendEffectPackageToTarget(Out, Target);
		if (bHit && !Result.bWeaponHitBlocked && !bChain
			&& Item == TEXT("物品.装备.武器.战锤.雷鸣战锤")
			&& Source.SourceContext.SourceIDTag.GetTagName() == TEXT("物品.技能.碎岩重击"))
		{
			bChain = true;
			if (auto* Hero = Cast<ALxBaseCharacter>(Caster)) ManagedHammerChain(*Hero, Result);
		}
	}
}
