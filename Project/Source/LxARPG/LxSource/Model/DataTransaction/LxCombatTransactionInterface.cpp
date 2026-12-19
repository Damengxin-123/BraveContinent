#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedMovementModules.h"
#include "LxManagedAppearanceModule.h"
#include "LxManagedSkillCastModule.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/World/Travel/LxRegionTravelComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "TimerManager.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Pawn.h"

ULxCharacterCombatManagementComponent* ULxCharacterDataTransactionComponent::ResolveCombat() const
{
	const auto* Entry = Features.Find(ELxCharacterFeature::CombatManagement);
	return Entry ? Cast<ULxCharacterCombatManagementComponent>(Entry->Get()) : nullptr;
}

ULxCharacterMovementManagementComponent* ULxCharacterDataTransactionComponent::ResolveMovement() const
{
	const auto* Entry = Features.Find(ELxCharacterFeature::MovementManagement);
	return Entry ? Cast<ULxCharacterMovementManagementComponent>(Entry->Get()) : nullptr;
}

bool ULxCharacterDataTransactionComponent::SubmitSkillInput(FGameplayTag SkillId, ELxSkillReleaseInputState Input,
	const FLxSkillCastContext& Context, FGuid RuneId)
{
	auto* Combat = ResolveCombat();
	return Combat && Combat->Submit(SkillId, Input, Context, RuneId);
}

bool ULxCharacterDataTransactionComponent::CancelManagedCast()
{
	auto* Combat = ResolveCombat();
	return Combat && GetOwner()->HasAuthority() && Combat->Casting->CancelCurrentSkillRelease();
}

ELxSkillCastState ULxCharacterDataTransactionComponent::GetManagedCastState() const
{
	const auto* Combat = ResolveCombat();
	return Combat ? Combat->Casting->GetSkillCastState() : ELxSkillCastState::Idle;
}

FGuid ULxCharacterDataTransactionComponent::GetManagedCastId() const
{
	const auto* Combat = ResolveCombat();
	return Combat ? Combat->Casting->GetHeldAnimationCastId() : FGuid();
}

float ULxCharacterDataTransactionComponent::GetCastCharge() const
{
	const auto* Combat = ResolveCombat();
	return Combat ? Combat->Casting->GetHeldChargeProgress() : 0.00f;
}

bool ULxCharacterDataTransactionComponent::IsManagedToggleActive(FGameplayTag SkillId) const
{
	const auto* Combat = ResolveCombat();
	return Combat && Combat->Casting->IsToggleSkillActive(SkillId);
}

bool ULxCharacterDataTransactionComponent::CanPlayCastMotion() const
{
	const auto* Movement = ResolveMovement();
	return Movement && Movement->CanPlayManagedMotion();
}

bool ULxCharacterDataTransactionComponent::BeginCastMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion)
{
	auto* Movement = ResolveMovement();
	return Movement && Movement->StartManagedMotion(Id, Skill, Motion);
}

void ULxCharacterDataTransactionComponent::HoldCastMotion(FGuid Id, bool bHeld)
{
	if (auto* Movement = ResolveMovement(); Movement && GetOwner()->HasAuthority()) Movement->HoldManagedMotion(Id, bHeld);
}

void ULxCharacterDataTransactionComponent::EndCastMotion(FGuid Id)
{
	if (auto* Movement = ResolveMovement(); Movement && GetOwner()->HasAuthority()) Movement->StopManagedMotion(Id);
}

void ULxCharacterDataTransactionComponent::SetCastFacing(bool bActive, FVector Direction)
{
	auto* Movement = ResolveMovementControl();
	if (!Movement) return;
	if (bActive)
	{
		UpdateCastFacing(Direction);
		AddFacingControlRequest();
	}
	else
	{
		const auto* Pawn = Cast<APawn>(GetOwner());
		RemoveFacingControlRequest(Pawn && Pawn->IsPlayerControlled() ? 0.00f : -1.00f);
	}
}

void ULxCharacterDataTransactionComponent::UpdateCastFacing(FVector Direction)
{
	if (auto* Movement = ResolveMovementControl(); Movement && !Direction.ContainsNaN() && !Direction.IsNearlyZero())
		SetDesiredFacingDirection(Direction);
}

void ULxCharacterDataTransactionComponent::NotifyCastMotion(const FLxCharacterAnimationEvent& Event)
{
	if (auto* Combat = ResolveCombat())
	{
		Combat->ActionEvent(Event);
		Combat->Casting->HandleAnimationEvent(Event);
	}
}

AActor* ULxCharacterDataTransactionComponent::GetCastingTarget() const
{
	auto* Combat = ResolveCombat();
	const auto* Skill = Combat ? Combat->Casting->GetCurrentCastingSkill() : nullptr;
	return Skill ? Skill->GetSkillTargetActor() : nullptr;
}

FLxSkillCastContext ULxCharacterDataTransactionComponent::MakeSkillCastContext(UObject* Source, AActor* Target, FVector Point, bool bPoint, FVector Direction, bool bDirection) const
{
	auto* Combat = ResolveCombat();
	return Combat ? Combat->Casting->MakeSkillCastContext(Source, Target, Point, bPoint, Direction, bDirection) : FLxSkillCastContext();
}

bool ULxCharacterDataTransactionComponent::ReleaseSkillItemDirectly(ULxSkillItem* Skill, const FLxSkillCastContext& Context)
{
	auto* Object = Skill ? Skill->GetOrCreateSkillObject() : nullptr;
	if (!Object) return false;
	const auto Input = Object->GetSkillReleaseType() == ELxSkillReleaseType::Toggle
		? ELxSkillReleaseInputState::Start : Object->GetDirectReleaseInputState();
	return SubmitSkillInput(Skill->ItemIDTag(), Input, Context, Skill->GetRuneSkillId());
}

ULxCharacterAnchorPointComponent* ULxCharacterDataTransactionComponent::GetWeaponReleasePoint() const
{
	auto* C = ResolveCombat();
	return C ? C->Appearance->GetWeaponReleasePoint() : nullptr;
}

bool ULxCharacterDataTransactionComponent::TryGetStaffTip(FName TipSocket, FVector& OutLocation) const
{
	auto* C = ResolveCombat();
	return C ? C->Appearance->TryGetStaffTip(TipSocket, OutLocation) : false;
}

UStaticMeshComponent* ULxCharacterDataTransactionComponent::GetSlotMesh(int32 Index) const
{
	auto* C = ResolveCombat();
	return C ? C->Appearance->GetSlotMesh(Index) : nullptr;
}

const ULxEquipmentVisualDefinition* ULxCharacterDataTransactionComponent::GetGripDefinition() const
{
	auto* C = ResolveCombat();
	return C ? C->Appearance->GetGripDefinition() : nullptr;
}

ULxEquipment* ULxCharacterDataTransactionComponent::GetMainWeapon() const
{
	auto* C = ResolveCombat();
	return C ? C->Main.Get() : nullptr;
}

void ULxCharacterDataTransactionComponent::RefreshEquipment()
{
	if (auto* C = ResolveCombat()) C->RefreshHands();
}

bool ULxCharacterDataTransactionComponent::CanStartConsumableAction() const
{
	auto* C = ResolveCombat();
	return C && GetOwner()->HasAuthority() && C->CanAct() && IsSkillCastIdle();
}

void ULxCharacterDataTransactionComponent::StartConsumableAction()
{
	if (CanStartConsumableAction()) ResolveCombat()->StartBody(ELxCombatAction::Consume, ELxCharacterMotionType::UseConsumable);
}

bool ULxCharacterDataTransactionComponent::StartTownRecall()
{
	auto* C = ResolveCombat();
	auto* Character = Cast<ALxBaseCharacter>(GetOwner());
	if (!Character || !CanStartConsumableAction() || GetWorld()->GetTimerManager().IsTimerActive(C->TownRecallTimer)) return false;
	for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("主城回城落点"))) continue;
		C->TownRecallDestination = *It;
		StartConsumableAction();
		GetWorld()->GetTimerManager().SetTimer(C->TownRecallTimer, C, &ULxCharacterCombatManagementComponent::FinishTownRecall, 3.00f, false);
		if (auto* Controller = Cast<APlayerController>(Character->GetController()))
			Controller->ClientMessage(TEXT("正在引导回城，持续 3.00 秒。"));
		return true;
	}
	return false;
}

void ULxCharacterCombatManagementComponent::FinishTownRecall()
{
	const auto* Target = TownRecallDestination.Get();
	TownRecallDestination.Reset();
	auto* Character = Cast<ALxBaseCharacter>(GetOwner());
	if (!Target || !Character || !GetTransaction() || !GetTransaction()->IsCharacterAlive()) return;
	if (auto* Controller = Cast<ALxPlayerController>(Character->GetController()))
		Controller->GetRegionTravelComponent()->TravelToRegion(Target->GetActorLocation() / 100.00, Target->GetActorRotation());
}

bool ULxCharacterDataTransactionComponent::SupportsPunch() const
{
	return !GetMainWeapon() && HasMotionAnimation(ELxCharacterMotionType::LeftPunch, {})
		&& HasMotionAnimation(ELxCharacterMotionType::RightPunch, {});
}

FLxSkillCastContext ULxCharacterDataTransactionComponent::GetCurrentCastContext() const
{
	auto* C = ResolveCombat();
	return C ? C->Casting->GetCurrentCastContext() : FLxSkillCastContext();
}

bool ULxCharacterDataTransactionComponent::GetSuccessfulReleaseTime(FGuid Id, double& Time) const
{
	auto* C = ResolveCombat();
	return C && C->Casting->GetSuccessfulReleaseTime(Id, Time);
}

bool ULxCharacterDataTransactionComponent::StartHeldSkillItem(ULxSkillItem* Skill, const FLxSkillCastContext& Context)
{
	return Skill && SubmitSkillInput(Skill->ItemIDTag(), ELxSkillReleaseInputState::HoldStart, Context, Skill->GetRuneSkillId());
}

bool ULxCharacterDataTransactionComponent::SwitchHeldSkillItem(ULxSkillItem* Skill, const FLxSkillCastContext& Context)
{
	return Skill && SubmitSkillInput(Skill->ItemIDTag(), ELxSkillReleaseInputState::HoldSwitch, Context, Skill->GetRuneSkillId());
}

bool ULxCharacterDataTransactionComponent::StopHeldSkillCast(bool bCancel)
{
	return SubmitSkillInput({}, bCancel ? ELxSkillReleaseInputState::HoldCancel : ELxSkillReleaseInputState::HoldEnd, {}, {});
}

FTransform ULxCharacterDataTransactionComponent::HumanGrip(const ULxEquipmentVisualDefinition& Definition) const
{
	auto* C = ResolveCombat();
	return C ? C->Appearance->HumanGrip(Definition) : FTransform::Identity;
}

bool ULxCharacterDataTransactionComponent::HandleSkillReleaseInput(ULxSkill* Skill, ELxSkillReleaseInputState Input, const FLxSkillCastContext& Context)
{
	if (!Skill) return false;
	const auto* Item = Skill->GetTypedOuter<ULxSkillItem>();
	return SubmitSkillInput(Skill->GetSkillIDTag(), Input, Context, Item ? Item->GetRuneSkillId() : FGuid());
}

bool ULxCharacterDataTransactionComponent::IsHoldingSkillCast() const
{
	auto* C = ResolveCombat();
	return C && C->Casting->IsHoldingSkillCast();
}

void ULxCharacterDataTransactionComponent::ConfigureOutfit(const TArray<FLxOutfitPiece>& Pieces,
	const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts, UAnimSequence* Idle, UAnimSequence* Walk)
{
	if (auto* Movement = ResolveMovement())
	{
		Movement->OutfitIdle = Idle;
		Movement->OutfitWalk = Walk;
	}
	if (auto* C = ResolveCombat()) C->Appearance->ConfigureOutfit(Pieces, Parts);
}

FGameplayTag ULxCharacterDataTransactionComponent::GetHeldSkillId() const
{
	auto* C = ResolveCombat();
	return C ? C->Casting->GetHeldSkillId() : FGameplayTag();
}

bool ULxCharacterDataTransactionComponent::StopSustainedRelease(ULxSkill* Skill)
{
	auto* Combat = ResolveCombat();
	return Skill && Combat && Combat->Casting->GetSustainedSkill() == Skill
		&& Combat->Casting->StopSustainedRelease(Skill);
}

bool ULxCharacterDataTransactionComponent::BeginDodgeMotion(ELxCharacterMotionType Type)
{
	auto* Combat = ResolveCombat();
	return Combat && Combat->StartBody(ELxCombatAction::Dodge, Type);
}

void ULxCharacterDataTransactionComponent::AbortDodgeMotion()
{
	if (auto* Combat = ResolveCombat(); Combat && Combat->State.Action == ELxCombatAction::Dodge) Combat->FinishBody(true);
}

bool ULxCharacterDataTransactionComponent::IsAiming() const
{
	const auto* Combat = ResolveCombat();
	return Combat && Combat->AimModule && Combat->AimModule->IsAiming();
}

bool ULxCharacterDataTransactionComponent::CalculateAimResult(FLxPlayerAimResult& Result) const
{
	auto* Combat = ResolveCombat();
	return Combat && Combat->AimModule && Combat->AimModule->CalculateAimResult(Result);
}

FLxPlayerAimResult ULxCharacterDataTransactionComponent::GetCurrentAimResult() const
{
	auto* Combat = ResolveCombat();
	return Combat && Combat->AimModule ? Combat->AimModule->GetCurrentAimResult() : FLxPlayerAimResult();
}

void ULxCharacterDataTransactionComponent::ResolveMonsterSkillAim(FLxPlayerAimResult& Result, const TArray<TObjectPtr<ULxSkillFlowNode>>& Nodes) const
{
	if (auto* Combat = ResolveCombat(); Combat && Combat->AimModule) Combat->AimModule->ResolveMonsterSkillAim(Result, Nodes);
}

FLxSkillCastContext ULxCharacterDataTransactionComponent::MakeAimSkillCastContext(UObject* Source) const
{
	auto* Combat = ResolveCombat();
	return Combat && Combat->AimModule && Combat->AimModule->GetPlayerControlComponent()
		? Combat->AimModule->MakeAimSkillCastContext(Source) : MakeSkillCastContext(Source);
}

FName ULxCharacterDataTransactionComponent::GetMotionReleaseMarker(FGuid CastId) const
{
	const auto* Combat = ResolveCombat();
	const auto* Casting = Combat ? Combat->Casting.Get() : nullptr;
	const auto* Skill = Casting && CastId.IsValid() && Casting->GetHeldAnimationCastId() == CastId
		? Casting->GetCurrentCastingSkill() : nullptr;
	return Skill && Skill->FlowAsset ? Skill->FlowAsset->ReleaseNotify : FLxCharacterAnimationEvent::ReleaseName();
}
