#include "LxCompanionCombat.h"

#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxARPG/LxSource/Model/Effect/Logic/LxCharacterEffectTransferComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

namespace LxPartyCombat
{
	/** 超时后不再根据历史命中优先选敌。 */
	constexpr double HitMemorySeconds = 8.00;

	/** 仅使用已开始施放的技能，不把鼠标悬停当作战斗意图。 */
	const ALxBaseCharacter* CastingTarget(const ALxBaseCharacter* Actor)
	{
		const auto* CastModule = Actor->GetSkillCastComponent();
		const auto* Skill = CastModule ? CastModule->GetCurrentCastingSkill() : nullptr;
		return Skill ? Cast<ALxBaseCharacter>(Skill->GetSkillTargetActor()) : nullptr;
	}

	/** 查询附近角色，按角色去重，以双方中心距离复核范围。 */
	TSet<ALxBaseCharacter*> NearbyEnemies(ALxAICharacter* Ally, float RadiusMeters)
	{
		TSet<ALxBaseCharacter*> Targets;
		if (!FMath::IsFinite(RadiusMeters) || RadiusMeters <= 0.00f || !Ally->GetWorld()) return Targets;
		const FVector Origin = Ally->GetActorLocation();
		const float Radius = RadiusMeters * 100.00f;
		TArray<FOverlapResult> Hits;
		Ally->GetWorld()->OverlapMultiByObjectType(Hits, Origin, FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius),
			FCollisionQueryParams(SCENE_QUERY_STAT(LxPartyEnemies), false, Ally));
		for (const FOverlapResult& Hit : Hits)
		{
			auto* Target = Cast<ALxBaseCharacter>(Hit.GetActor());
			if (Target && !Targets.Contains(Target)
				&& FVector::DistSquared(Origin, Target->GetActorLocation()) <= FMath::Square(Radius)
				&& FLxCompanionCombat::CanAttack(Ally, Target))
				Targets.Add(Target);
		}
		return Targets;
	}

	/** 由场景遮挡视线，角色胶囊不遮挡身后的其他目标。 */
	bool HasSight(const ALxAICharacter* Ally, const ALxBaseCharacter* Target)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(LxPartySight), false, Ally);
		Query.AddIgnoredActor(Target);
		FCollisionResponseParams Responses;
		Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		return !Ally->GetWorld()->LineTraceTestByChannel(Ally->GetActorLocation(),
			Target->GetActorLocation(), ECC_Visibility, Query, Responses);
	}
}

const ALxPlayerCharacter* FLxCompanionCombat::GetPartyOwner(const ALxBaseCharacter* Character)
{
	if (!IsValid(Character)) return nullptr;
	if (const auto* AI = Cast<ALxAICharacter>(Character))
		return IsValid(AI->GetPartyLeader()) ? AI->GetPartyLeader() : nullptr;
	return Cast<ALxPlayerCharacter>(Character);
}

ALxBaseCharacter* FLxCompanionCombat::ResolveSource(AActor* Source)
{
	if (!IsValid(Source)) return nullptr;
	if (auto* Character = Cast<ALxBaseCharacter>(Source)) return Character;
	if (auto* Instigator = Cast<ALxBaseCharacter>(Source->GetInstigator())) return Instigator;
	return Cast<ALxBaseCharacter>(Source->GetOwner());
}

bool FLxCompanionCombat::BlocksDamage(AActor* Source, const ALxBaseCharacter* Target)
{
	const auto* Attacker = ResolveSource(Source);
	if (!IsValid(Attacker) || !IsValid(Target)) return false;
	if (const auto* AI = Cast<ALxAICharacter>(Attacker); AI && AI->GetPartyLeader())
		return AI->ResolveBaseTargetRelation(Target) != ELxAITargetRelation::Hostile;
	if (const auto* AI = Cast<ALxAICharacter>(Target); AI && AI->GetPartyLeader())
		return AI->ResolveBaseTargetRelation(Attacker) == ELxAITargetRelation::Assist;
	return false;
}

void FLxCompanionCombat::RecordHit(AActor* Source, ALxBaseCharacter* Target)
{
	auto* Attacker = ResolveSource(Source);
	if (!IsValid(Target) || !Target->HasAuthority() || !Target->GetWorld() || !IsValid(Attacker) || Attacker == Target) return;
	const double Now = Target->GetWorld()->GetTimeSeconds();
	if (auto* Player = Cast<ALxPlayerCharacter>(Attacker))
	{
		auto* Memory = Player->GetCharacterEffectProcessComponent();
		if (Memory && Player->GetCharacterAttributeComponent()->GetCharacterFactionRelation(Target) == ELxCharacterFactionRelation::Hostile)
		{
			Memory->LastPartyTarget = Target;
			Memory->LastPartyHitSeconds = Now;
		}
	}
	if (const auto* Owner = GetPartyOwner(Target))
	{
		auto* Memory = Owner->GetCharacterEffectProcessComponent();
		if (Memory && Owner->GetCharacterAttributeComponent()->GetCharacterFactionRelation(Attacker) == ELxCharacterFactionRelation::Hostile)
		{
			Memory->LastPartyThreat = Attacker;
			Memory->LastPartyThreatSeconds = Now;
		}
	}
}

bool FLxCompanionCombat::CanAttack(const ALxAICharacter* Ally, const ALxBaseCharacter* Target)
{
	if (!IsValid(Ally) || !IsValid(Ally->GetPartyLeader()) || !IsValid(Target)
		|| Target->GetWorld() != Ally->GetWorld() || Target->IsHidden() || Target->IsInvulnerable()) return false;
	// 首领可能仍在播放死亡行为，生命已归零时不能再次成为协战或自爆目标。
	if (const auto* AI = Cast<ALxAICharacter>(Target); AI && AI->GetCurrentHealthRatio() <= 0.00f) return false;
	const auto* Attributes = Target->GetCharacterAttributeComponent();
	return Attributes && Attributes->IsCharacterAlive()
		&& Ally->ResolveBaseTargetRelation(Target) == ELxAITargetRelation::Hostile;
}

ALxBaseCharacter* FLxCompanionCombat::FindEnemy(ALxAICharacter* Ally, float RadiusMeters)
{
	if (!IsValid(Ally) || !Ally->HasAuthority() || !Ally->GetWorld() || !IsValid(Ally->GetPartyLeader())) return nullptr;
	const auto* Leader = Ally->GetPartyLeader();
	const auto* Casting = LxPartyCombat::CastingTarget(Leader);
	const auto* Memory = Leader->GetCharacterEffectProcessComponent();
	const double Cutoff = Ally->GetWorld()->GetTimeSeconds() - LxPartyCombat::HitMemorySeconds;
	const auto* Recent = Memory && Memory->LastPartyHitSeconds >= Cutoff ? Memory->LastPartyTarget.Get() : nullptr;
	const auto* Threat = Memory && Memory->LastPartyThreatSeconds >= Cutoff ? Memory->LastPartyThreat.Get() : nullptr;
	ALxBaseCharacter* Best = nullptr;
	int32 BestPriority = -1;
	double Closest = 0.00;
	for (auto* Enemy : LxPartyCombat::NearbyEnemies(Ally, RadiusMeters))
	{
		const int32 Priority = Enemy == Casting ? 3 : Enemy == Recent ? 2
			: (Enemy == Threat || GetPartyOwner(LxPartyCombat::CastingTarget(Enemy)) == Leader) ? 1 : 0;
		const double Distance = FVector::DistSquared(Ally->GetActorLocation(), Enemy->GetActorLocation());
		if ((Priority > BestPriority || (Priority == BestPriority && Distance < Closest))
			&& LxPartyCombat::HasSight(Ally, Enemy))
		{
			Best = Enemy;
			BestPriority = Priority;
			Closest = Distance;
		}
	}
	return Best;
}

bool FLxCompanionCombat::Strike(ALxAICharacter* Ally, ALxBaseCharacter* Target, float Damage)
{
	if (!IsValid(Ally) || !Ally->HasAuthority() || !Ally->GetWorld() || !FMath::IsFinite(Damage)
		|| Damage <= 0.00f || !CanAttack(Ally, Target) || !LxPartyCombat::HasSight(Ally, Target)) return false;
	auto* Process = Ally->GetCharacterEffectProcessComponent();
	auto* Transfer = Ally->GetCharacterEffectTransferComponent();
	if (!Process || !Transfer) return false;
	FLxEffectPackage Base, Out;
	Base.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
	Base.SourceContext.SourceActor = Ally;
	Base.SourceContext.SourceObject = Ally;
	Base.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
	Base.DamageEffects.AddDefaulted_GetRef().DamageValue = Damage;
	if (!Process->BuildOutgoingEffectPackage(Base, Target, Out)) return false;
	Out.Impact.Point = Target->GetActorLocation();
	Out.Impact.Direction = (Target->GetActorLocation() - Ally->GetActorLocation()).GetSafeNormal();
	Out.Impact.bHasPoint = true;
	return Transfer->SendEffectPackageToTarget(Out, Target);
}

void FLxCompanionCombat::Detonate(ALxAICharacter* Ally, float RadiusMeters, float Damage)
{
	if (!IsValid(Ally) || !Ally->HasAuthority() || !Ally->IsSummonedCompanion() || !IsValid(Ally->GetPartyLeader())
		|| !FMath::IsFinite(Damage) || Damage <= 0.00f) return;
	// 上一个受击回调可能改变下一目标的阵营或生命周期，逐个重新确认。
	for (auto* Target : LxPartyCombat::NearbyEnemies(Ally, RadiusMeters)) Strike(Ally, Target, Damage);
}
