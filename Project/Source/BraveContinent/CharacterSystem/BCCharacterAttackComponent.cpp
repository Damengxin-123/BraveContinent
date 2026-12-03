#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "LxARPG/LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "CharacterSystem/BCMonsterCharacter.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterEffectComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "Character/BCCharacter.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	/** 生成施法失败结果。 */
	FBCOperationResult CastFailure(const TCHAR* Message)
	{
		FBCOperationResult Result;
		Result.Message = FText::FromString(Message);
		return Result;
	}
}

UBCCharacterAttackComponent::UBCCharacterAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

bool UBCCharacterAttackComponent::ValidateTarget(const UBCSkillDefinition* Skill, const ABCCharacter* Target) const
{
	if (!Character || !Skill || !IsValid(Target) || !Target->GetContent()->IsAlive()) return false;
	if (Skill->bSelfTarget) return Target == Character;
	if (!Character->IsHostileTo(Target) || FVector::DistSquared(Character->GetActorLocation(), Target->GetActorLocation()) > FMath::Square(Skill->RangeMeters * 100.00f)) return false;
	if (Target->GetContent()->HasState(TEXT("State.Invulnerable"))) return false;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BCSkillVisibility), false, Character);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Character->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params);
	return !bHit || Hit.GetActor() == Target;
}

ABCCharacter* UBCCharacterAttackComponent::FindTarget(UBCSkillDefinition* Skill) const
{
	if (!Character || !Skill) return nullptr;
	if (Skill->bSelfTarget) return Character;
	ABCCharacter* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	const FVector Forward = Character->IsPlayerControlled() ? Character->GetControlRotation().Vector() : Character->GetActorForwardVector();
	for (TActorIterator<ABCCharacter> It(GetWorld()); It; ++It)
	{
		ABCCharacter* Candidate = *It;
		const FVector Offset = Candidate->GetActorLocation() - Character->GetActorLocation();
		if (FVector::DotProduct(Forward.GetSafeNormal2D(), Offset.GetSafeNormal2D()) < 0.20f || !ValidateTarget(Skill, Candidate)) continue;
		if (Offset.SizeSquared() < BestDistance) { BestDistance = Offset.SizeSquared(); Best = Candidate; }
	}
	return Best;
}

float UBCCharacterAttackComponent::GetCooldownRemaining(UBCSkillDefinition* Skill) const
{
	return Skill ? static_cast<float>(FMath::Max(0.00, Cooldowns.FindRef(Skill->Id) - ClockSeconds)) : 0.00f;
}

FBCOperationResult UBCCharacterAttackComponent::TryStartSkill(UBCSkillDefinition* Skill, ABCCharacter* Target)
{
	if (!Character || !Character->HasAuthority() || !Character->GetContent()->IsAlive() || !IsValid(Skill) || !Character->GetContent()->HasSkill(Skill)) return CastFailure(TEXT("当前单位不能释放此技能。"));
	if (CurrentCastId.IsValid() || GetCooldownRemaining(Skill) > 0.00f) return CastFailure(TEXT("正在施法或技能尚未冷却。"));
	if (Character->GetContent()->HasState(TEXT("State.Stunned")) || Character->GetContent()->HasState(TEXT("State.Silenced"))) return CastFailure(TEXT("角色状态禁止施法。"));
	for (float Value : {Skill->CastSeconds, Skill->CooldownSeconds, Skill->RangeMeters, Skill->ManaCost, Skill->StaminaCost, Skill->BaseDamage, Skill->AttackMultiplier, Skill->NotifyTimeoutSeconds})
		if (!FMath::IsFinite(Value) || Value < 0.00f || Value > 1000000.00f) return CastFailure(TEXT("技能配置存在非法数值。"));
	if (Skill->bSelfTarget) Target = Character;
	if (!ValidateTarget(Skill, Target)) return CastFailure(TEXT("目标无效、距离不足或被遮挡。"));
	FBCEffectSource Source = UBCCharacterEffectComponent::MakeSource(EBCSourceKind::Skill, Skill->Id, Character);
	if (!Skill->HitEntries.IsEmpty())
	{
		FBCEffectPackage HitPreview;
		HitPreview.Policy = EBCApplyPolicy::Instant;
		HitPreview.Entries = Skill->HitEntries;
		const FBCOperationResult Preview = Target->GetEffects()->PreviewPackage(HitPreview, Source);
		if (!Preview.bSuccess) return Preview;
	}
	FBCEffectPackage Cost;
	Cost.Policy = EBCApplyPolicy::Instant;
	FBCGameplayEntry Mana;
	Mana.Type = EBCEntryType::Resource;
	Mana.Resource = EBCResource::Mana;
	Mana.Magnitude = -Skill->ManaCost;
	Cost.Entries.Add(Mana);
	FBCGameplayEntry Stamina = Mana;
	Stamina.Resource = EBCResource::Stamina;
	Stamina.Magnitude = -Skill->StaminaCost;
	Cost.Entries.Add(Stamina);
	FBCOperationResult Result = Character->GetEffects()->ApplyPackage(Cost, Source);
	if (!Result.bSuccess) return Result;
	CurrentSkill = Skill;
	CurrentTarget = Target;
	CurrentCastId = Source.SourceId;
	CastStartedAt = ClockSeconds;
	Cooldowns.Add(Skill->Id, ClockSeconds + Skill->CooldownSeconds);
	Result.Handle = CurrentCastId;
	OnCastStarted.Broadcast(Skill, CurrentCastId);
	return Result;
}

void UBCCharacterAttackComponent::ValidateCurrentCast()
{
	if (CurrentCastId.IsValid() && (!Character || !Character->GetContent()->IsAlive() || !Character->GetContent()->HasSkill(CurrentSkill)
		|| Character->GetContent()->HasState(TEXT("State.Stunned")) || Character->GetContent()->HasState(TEXT("State.Silenced")) || !CurrentTarget.IsValid())) CancelCast();
}

FBCOperationResult UBCCharacterAttackComponent::NotifySkillRelease(FGuid CastId)
{
	ValidateCurrentCast();
	if (!CastId.IsValid() || CurrentCastId != CastId || !CurrentSkill || ClockSeconds + 0.0001 < CastStartedAt + CurrentSkill->CastSeconds)
		return CastFailure(TEXT("施法通知重复、过期、已取消或尚未到达生效时间。"));
	UBCSkillDefinition* Skill = CurrentSkill;
	ABCCharacter* Target = CurrentTarget.Get();
	if (!ValidateTarget(Skill, Target)) { CancelCast(); return CastFailure(TEXT("目标在生效前已经失效或离开范围。")); }
	FBCDamageResult Damage;
	Damage.CastId = CastId;
	Damage.Target = Target;
	UBCCharacterContentComponent* SourceContent = Character->GetContent();
	UBCCharacterContentComponent* TargetContent = Target->GetContent();
	double Raw = Skill->bSelfTarget ? 0.00 : Skill->BaseDamage + static_cast<double>(SourceContent->GetAttribute(EBCAttribute::AttackPower)) * Skill->AttackMultiplier;
	Damage.bCritical = Raw > 0.00 && FMath::FRand() < SourceContent->GetAttribute(EBCAttribute::CriticalChance);
	if (Damage.bCritical) Raw *= SourceContent->GetAttribute(EBCAttribute::CriticalMultiplier);
	Raw = FMath::Clamp(Raw, 0.00, 1000000.00);
	Damage.RawDamage = static_cast<float>(Raw);
	const double Armor = TargetContent->GetAttribute(EBCAttribute::Armor);
	Damage.MitigatedDamage = static_cast<float>(Raw <= 0.00 ? 0.00 : Skill->bIgnoreArmor ? Raw : Raw * Raw / (Raw + Armor));
	Damage.ShieldLoss = FMath::Min(TargetContent->GetResource(EBCResource::Shield), Damage.MitigatedDamage);
	Damage.HealthLoss = FMath::Min(TargetContent->GetResource(EBCResource::Health), Damage.MitigatedDamage - Damage.ShieldLoss);
	FBCEffectPackage Hit;
	Hit.Policy = EBCApplyPolicy::Instant;
	FBCGameplayEntry Shield;
	Shield.Type = EBCEntryType::Resource;
	Shield.Resource = EBCResource::Shield;
	Shield.Magnitude = -Damage.ShieldLoss;
	Hit.Entries.Add(Shield);
	FBCGameplayEntry Health = Shield;
	Health.Resource = EBCResource::Health;
	Health.Magnitude = -Damage.HealthLoss;
	Hit.Entries.Add(Health);
	Hit.Entries.Append(Skill->HitEntries);
	FBCEffectSource Source = UBCCharacterEffectComponent::MakeSource(EBCSourceKind::Skill, Skill->Id, Character);
	Source.SourceId = CastId;
	// 生效前先使身份失效，事件回调不能重复提交同一次攻击。
	CancelCast();
	FBCOperationResult Result = Target->GetEffects()->ApplyPackage(Hit, Source);
	if (Result.bSuccess)
	{
		Damage.bKilled = !TargetContent->IsAlive();
		const ELxGameplaySound ReleaseSound = Skill->bSelfTarget ? ELxGameplaySound::Cast
			: Skill->RangeMeters <= 3.00f ? ELxGameplaySound::Swing : ELxGameplaySound::Projectile;
		ULxGameplayAudioComponent::Emit(Character, ReleaseSound);
		if (Damage.HealthLoss + Damage.ShieldLoss > 0.00f)
		{
			ULxGameplayAudioComponent::Emit(Target, ELxGameplaySound::Impact);
			if (Target->IsA<ABCMonsterCharacter>())
				ULxGameplayAudioComponent::Emit(Target, Damage.bKilled ? ELxGameplaySound::MonsterDeath : ELxGameplaySound::MonsterHurt);
		}
		LastDamage = Damage;
		Result.Handle = CastId;
		OnDamageApplied.Broadcast(Damage);
	}
	return Result;
}

void UBCCharacterAttackComponent::CancelCast()
{
	CurrentCastId.Invalidate();
	CurrentSkill = nullptr;
	CurrentTarget.Reset();
}

void UBCCharacterAttackComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Character || !Character->HasAuthority() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.00f) return;
	ClockSeconds += DeltaTime;
	ValidateCurrentCast();
	if (!CurrentSkill) return;
	const double Elapsed = ClockSeconds - CastStartedAt;
	if (CurrentSkill->bRequireReleaseNotify)
	{
		if (Elapsed > FMath::Max(CurrentSkill->NotifyTimeoutSeconds, CurrentSkill->CastSeconds)) CancelCast();
	}
	else if (Elapsed >= CurrentSkill->CastSeconds) NotifySkillRelease(CurrentCastId);
}

FText UBCCharacterAttackComponent::Describe() const
{
	FString Text = CurrentSkill ? FString::Printf(TEXT("施放 %s  %.2f秒"), *CurrentSkill->DisplayName.ToString(), ClockSeconds - CastStartedAt)
		: FString::Printf(TEXT("待命  最近伤害 %.2f"), LastDamage.HealthLoss + LastDamage.ShieldLoss);
	if (const ABCCharacter* Target = Cast<ABCCharacter>(LastDamage.Target))
		if (IsValid(Target)) Text += FString::Printf(TEXT("\n目标生命 %.2f / %.2f"), Target->GetContent()->GetResource(EBCResource::Health), Target->GetContent()->GetAttribute(EBCAttribute::MaxHealth));
	return FText::FromString(Text);
}

void UBCCharacterAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelCast();
	Cooldowns.Reset();
	OnCastStarted.Clear();
	OnDamageApplied.Clear();
	Super::EndPlay(EndPlayReason);
}
