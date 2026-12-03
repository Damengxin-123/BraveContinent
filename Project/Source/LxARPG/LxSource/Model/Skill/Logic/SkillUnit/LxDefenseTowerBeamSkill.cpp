#include "LxDefenseTowerBeamSkill.h"

#include "Engine/World.h"
#include "LxElementAbnormalAttachSkillUnitActor.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "NiagaraSystem.h"

ALxDefenseTowerBeamSkill::ALxDefenseTowerBeamSkill()
{
	SkillUnitDisplayName = NSLOCTEXT("技能单元", "晶石光束", "晶石光束");
	BurnVisual = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(
		TEXT("/Game/项目内容/美术资产/特效资产/技能特效/灼烧余焰.灼烧余焰")));
}

bool ALxDefenseTowerBeamSkill::StartTracking(ALxBaseCharacter& Target)
{
	const ALxBaseCharacter* Caster = Cast<ALxBaseCharacter>(GetOwner());
	if (!HasAuthority() || !IsValid(Caster) || !IsValid(&Target) || IsSkillUnitActive()) return false;

	FLxEnergyBeamSpec BeamSpec;
	BeamSpec.bTrackTarget = true;
	BeamSpec.bHitEnabled = true;
	BeamSpec.TravelSeconds = 0.00f;
	BeamSpec.HitIntervalSeconds = 0.00f;
	BeamSpec.RadiusMeters = BeamRadiusMeters;
	BeamSpec.Color = BeamColor;
	if (!BeamSpec.IsValid()) return false;

	FLxSkillUnitSpec UnitSpec;
	UnitSpec.SkillUnitType = ELxSkillUnitType::EnergyBeam;
	UnitSpec.TargetFilterSpec.MaxTargetCount = 1;
	UnitSpec.HitLimitSpec.MaxHitCountPerTarget = 1;
	InitializeSkillUnit(UnitSpec);
	Configure(BeamSpec, &Target, Caster->GetSkillReleaseAnchorTransform().GetLocation());
	OnSkillUnitHit.AddUObject(this, &ALxDefenseTowerBeamSkill::ApplyBurn);
	OnSkillUnitFinished.AddUObject(this, &ALxDefenseTowerBeamSkill::HandleBeamFinished);
	ActivateSkillUnit();
	return IsSkillUnitActive() && Burn.IsValid();
}

void ALxDefenseTowerBeamSkill::ApplyBurn(ALxSkillUnitActor* Unit, const FLxSkillUnitResult& Hit)
{
	if (Burn.IsValid() || Hit.HitTargets.IsEmpty() || !IsValid(Hit.HitTargets[0])) return;
	AActor* Target = Hit.HitTargets[0];
	FLxSkillElementAbnormalSpec BurnSpec;
	BurnSpec.StateTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.燃烧")));
	BurnSpec.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.火焰伤害"));
	BurnSpec.DamagePerTick = BurnDamage;
	BurnSpec.DamageInterval = BurnIntervalSeconds;
	BurnSpec.VisualEffect = BurnVisual;

	const FTransform TargetTransform = Target->GetActorTransform();
	auto* Effect = GetWorld()->SpawnActorDeferred<ALxElementAbnormalAttachSkillUnitActor>(
		ALxElementAbnormalAttachSkillUnitActor::StaticClass(), TargetTransform, GetOwner(), GetInstigator(),
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Effect) return;

	Effect->SetAutoActivateSkillUnit(false);
	Effect->FinishSpawning(TargetTransform);
	FLxSkillUnitSpec UnitSpec;
	UnitSpec.SkillUnitType = ELxSkillUnitType::ContinuousAttachEffect;
	UnitSpec.HitLimitSpec.MaxHitCountPerTarget = 1;
	Effect->InitializeSkillUnit(UnitSpec);
	if (!Effect->InitializeFromPreviousSkillUnitResult(Hit, 0, FLxSkillAttachEffectSpec{}))
	{
		Effect->Destroy();
		return;
	}
	Effect->InitializeElementAbnormalParameters(BurnSpec);
	Burn = Effect;
	Effect->ActivateSkillUnit();
}

void ALxDefenseTowerBeamSkill::HandleBeamFinished(ALxSkillUnitActor* Unit, const FLxSkillUnitResult& Result)
{
	ClearBurn();
}

void ALxDefenseTowerBeamSkill::ClearBurn()
{
	ALxElementAbnormalAttachSkillUnitActor* Effect = Burn.Get();
	Burn.Reset();
	if (IsValid(Effect)) Effect->Destroy();
}

void ALxDefenseTowerBeamSkill::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearBurn();
	Super::EndPlay(Reason);
}
