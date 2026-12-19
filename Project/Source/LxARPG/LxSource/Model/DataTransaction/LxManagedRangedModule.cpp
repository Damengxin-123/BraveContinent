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
#include "LxManagedArrow.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "LxARPG/LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

namespace
{
	/** 以实际控制器判断长按是否仍属于同一玩家或 AI。 */
	AController* AttackController(AActor* Actor)
	{
		auto* Pawn = Cast<APawn>(Actor);
		return Pawn ? Pawn->GetController() : nullptr;
	}
}

bool ULxManagedRangedModule::HasBow() const
{
	auto* Weapon = Combat()->Main.Get();
	if (!Weapon) return false;
	const auto Id = Weapon->ItemIDTag();
	return Id.GetTagName() == TEXT("物品.装备.猎弓") || Id.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.弓"), false));
}

bool ULxManagedRangedModule::HasCrossbow() const
{
	const auto Main = Combat()->Main;
	return Main.IsValid() && Main->ItemIDTag().GetTagName() == TEXT("物品.装备.武器.弩.矮人连发机关弩");
}

bool ULxManagedRangedModule::Swift() const
{
	return Data() && Data()->HasEquippedItem(TEXT("物品.装备.鹰羽箭袋"));
}

FGameplayTag ULxManagedRangedModule::Ammo() const
{
	const auto Tag = Combat()->State.Ammo;
	return Tag.IsValid() ? Tag : FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢"), false);
}

float ULxManagedRangedModule::DrawRatio() const
{
	const auto& S = Combat()->State;
	if (S.Action != ELxCombatAction::Draw || !GetWorld()) return 0.00f;
	auto* Game = GetWorld()->GetGameState();
	const double Now = Game ? Game->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	return FMath::Clamp(float((Now - S.DrawStart) / FMath::Max(S.DrawTime, 0.01f)), 0.00f, 1.00f);
}

bool ULxManagedRangedModule::Input(bool bDown, bool bMagic, FVector Direction)
{
	auto* C = Combat();
	if (HasCrossbow() && !bMagic)
	{
		if (bDown)
		{
			if (!C->CanAct() || C->State.bReloading || GetWorld()->GetTimerManager().IsTimerActive(BurstTimer)) return false;
			bPending = true;
			Controller = AttackController(Owner());
			return true;
		}
		if (!bPending) return false;
		bPending = false;
		return Controller.Get() == AttackController(Owner()) && Burst(Direction);
	}
	if (!HasBow()) return false;
	if (bDown)
	{
		if (!C->CanAct()) return false;
		Controller = AttackController(Owner());
		auto& S = C->State;
		S.Action = ELxCombatAction::Draw;
		S.Id = FGuid::NewGuid();
		S.bMagic = bMagic;
		S.DrawStart = GetWorld()->GetTimeSeconds();
		const float Base = C->Main->ItemIDTag().GetTagName() == TEXT("物品.装备.猎弓") ? 1.00f : 1.20f;
		S.DrawTime = FMath::RoundToFloat(Base * 100.00f / (Swift() ? 1.12f : 1.00f)) / 100.00f;
		Data()->SetCastFacing(true, Owner()->GetActorForwardVector());
		Data()->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Aiming, TEXT("战斗拉弦"));
		C->Publish();
		return true;
	}
	if (C->State.Action != ELxCombatAction::Draw || C->State.bMagic != bMagic) return false;
	const float Power = DrawRatio();
	C->FinishBody(false);
	if (Controller.Get() != AttackController(Owner()) || !C->CanAct() || !Shoot(Power, bMagic, Direction)) return false;
	C->StartBody(ELxCombatAction::Shot, ELxCharacterMotionType::RangedAttack);
	return true;
}

bool ULxManagedRangedModule::Shoot(float Power, bool bMagic, FVector Direction)
{
	auto* T = Data();
	auto* Weapon = Combat()->Main.Get();
	if (!T || !Weapon || !Owner()->HasAuthority() || !T->IsCharacterAlive()) return false;
	auto* Pawn = Cast<APawn>(Owner());
	FVector Origin = Owner()->GetActorLocation();
	if (auto* Hero = Cast<ALxBaseCharacter>(Owner())) Origin = Hero->GetSkillReleaseAnchorTransform().GetLocation();
	if (auto* Visual = Owner()->FindComponentByClass<ULxCharacterDataTransactionComponent>(); Visual && Visual->GetMainWeapon() == Weapon)
		if (const auto* Point = Visual->GetWeaponReleasePoint()) Origin = Point->GetComponentLocation();
	const auto AimDirection = Direction.GetSafeNormal(UE_SMALL_NUMBER, Pawn ? Pawn->GetBaseAimRotation().Vector() : Owner()->GetActorForwardVector());
	// 先确认支付条件，避免空背包或魔力不足时产生临时箭矢。
	const auto AmmoTag = Ammo();
	FLxResourceAttributeData Mana;
	if (bMagic)
	{
		if (!T->GetResourceAttribute(LxTag_Attribute_Resource_Mana, Mana) || Mana.Value < 8.00f) return false;
	}
	else if (!T->CheckHaveItemList({FLxItemQuote(AmmoTag, 1)})) return false;
	const FTransform Spawn(AimDirection.Rotation(), Origin);
	auto* Arrow = GetWorld()->SpawnActorDeferred<ALxManagedArrow>(ALxManagedArrow::StaticClass(), Spawn,
		Owner(), Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Arrow) return false;
	const auto Launcher = Weapon->ItemIDTag().GetTagName();
	const bool bFree = !bMagic && Swift() && FMath::FRand() < 0.15f && T->CheckHaveItemList({FLxItemQuote(AmmoTag, 1)});
	const bool bPaid = bMagic ? T->TrySpendSkillMana(8.00f) : bFree || T->RemoveItemList({FLxItemQuote(AmmoTag, 1)});
	if (!bPaid) { Arrow->Destroy(); return false; }
	Arrow->Shooter = Owner();
	Arrow->Configure(Power, bMagic, AmmoTag, Launcher);
	Arrow->FinishSpawning(Spawn);
	return true;
}

bool ULxManagedRangedModule::Burst(FVector Direction)
{
	auto* C = Combat();
	if (!HasCrossbow() || C->State.bReloading || !C->CanAct() || GetWorld()->GetTimerManager().IsTimerActive(BurstTimer)) return false;
	Controller = AttackController(Owner());
	Aim = Direction;
	const int32 Before = C->State.Shots;
	GetWorld()->GetTimerManager().SetTimer(BurstTimer, this, &ThisClass::Fire, 0.14f, true);
	Fire();
	return C->State.Shots < Before;
}

void ULxManagedRangedModule::Fire()
{
	auto* C = Combat();
	if (!GetWorld() || !GetWorld()->GetTimerManager().TimerExists(BurstTimer) || C->State.bReloading || C->State.Shots <= 0
		|| !HasCrossbow() || Controller.Get() != AttackController(Owner())
		|| (C->State.Action != ELxCombatAction::Idle && C->State.Action != ELxCombatAction::Shot)
		|| !Shoot(1.00f, false, Aim))
	{
		Stop(false);
		return;
	}
	if (C->State.Action == ELxCombatAction::Idle) C->StartBody(ELxCombatAction::Shot, ELxCharacterMotionType::RangedAttack);
	if (--C->State.Shots == 0)
	{
		Stop(false);
		C->State.bReloading = true;
		const float Seconds = Swift() ? 1.34f : 1.50f;
		GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &ThisClass::Reload, Seconds, false);
	}
	C->Publish();
}

void ULxManagedRangedModule::Reload()
{
	GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	Combat()->State.Shots = 3;
	Combat()->State.bReloading = false;
	Combat()->Publish();
}

void ULxManagedRangedModule::Stop(bool bReset)
{
	Controller.Reset();
	bPending = false;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(BurstTimer);
	if (!bReset) return;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	Combat()->State.Shots = 3;
	Combat()->State.bReloading = false;
}
