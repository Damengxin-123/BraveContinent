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
#include "Components/BoxComponent.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

bool ULxManagedGuardModule::Start(const FLxBlockRequest& Input)
{
	auto* C = Combat();
	auto* Shield = Input.ShieldCollision.Get();
	if (!C || !C->CanAct() || !IsValid(Shield) || Shield->GetOwner() != Owner()) return false;
	Request = Input;
	SavedCollision = Shield->GetCollisionEnabled();
	if (!C->StartBody(ELxCombatAction::Raise, ELxCharacterMotionType::Defend, {}, Input.BlockMontage))
	{
		Request = {};
		return false;
	}
	Data()->SetCastFacing(true, Owner()->GetActorForwardVector());
	return true;
}

void ULxManagedGuardModule::Raise()
{
	auto* C = Combat();
	if (C->State.Action != ELxCombatAction::Raise || !IsValid(Request.ShieldCollision)) return;
	C->State.Action = ELxCombatAction::Guard;
	Request.ShieldCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	auto* T = Data();
	T->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Blocking, TEXT("持盾格挡"));
	C->RequestSetSkillActionPoseHeld(true);
	C->Publish();
}

bool ULxManagedGuardModule::CanBlock(const UPrimitiveComponent* Hit, FVector Direction) const
{
	return Owner() && Combat()->State.Action == ELxCombatAction::Guard && IsValid(Hit)
		&& Hit == Request.ShieldCollision && Hit->GetCollisionEnabled() != ECollisionEnabled::NoCollision
		&& !Direction.ContainsNaN() && FVector::DotProduct(Owner()->GetActorForwardVector(), Direction.GetSafeNormal2D()) < 0.00;
}

bool ULxManagedGuardModule::Confirm(const FLxBlockHitResult& Contact)
{
	auto* T = Data();
	if (!T || !Owner()->HasAuthority() || !T->IsCharacterAlive() || Combat()->State.Action != ELxCombatAction::Guard) return false;
	FLxBlockHitResult Result = Contact;
	Result.bBlockSucceeded = T->EvaluateBlockHit(Contact);
	if (Result.bBlockSucceeded && Cast<ALxBaseCharacter>(Owner())) ULxGameplayAudioComponent::EmitAt(Owner(), ELxGameplaySound::Block, Result.HitLocation);
	const FGuid Id = Combat()->State.Id;
	T->OnBlockHit.Broadcast(Result);
	if (!Result.bBlockSucceeded && Combat()->State.Id == Id) Stop(true);
	return Result.bBlockSucceeded;
}

void ULxManagedGuardModule::Reset()
{
	if (IsValid(Request.ShieldCollision)) Request.ShieldCollision->SetCollisionEnabled(SavedCollision);
	Request = {};
	Combat()->RequestSetSkillActionPoseHeld(false);
	if (auto* T = Data())
	{
		T->RemoveStateTagsFromSource(TEXT("持盾格挡"));
		T->SetCastFacing(false, {});
	}
}

bool ULxManagedGuardModule::Stop(bool bCancel)
{
	auto* C = Combat();
	if (!Owner() || !Owner()->HasAuthority() || C->CloseState() != ELxCloseCombatState::Blocking) return false;
	const bool bRaised = C->State.Action == ELxCombatAction::Guard;
	C->FinishBody(bCancel);
	if (bRaised && !bCancel)
		C->StartBody(ELxCombatAction::Lower, ELxCharacterMotionType::Defend, FGameplayTag::RequestGameplayTag(TEXT("物品.技能.收盾"), false));
	return true;
}
