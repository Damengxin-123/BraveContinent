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
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"

bool ULxManagedBasicModule::Start(FGameplayTag Skill, bool bContinuous)
{
	auto* C = Combat();
	auto* T = Data();
	if (!C || !T || !C->CanAct()) return false;
	if (bContinuous && !bHeld)
	{
		bRight = false;
		HeldSkill = Skill;
		const auto* Pawn = Cast<APawn>(Owner());
		Controller = Pawn ? Pawn->GetController() : nullptr;
	}
	if (!C->Main.IsValid())
	{
		if (Skill.IsValid()) return false;
		if (!C->StartBody(bRight ? ELxCombatAction::RightPunch : ELxCombatAction::LeftPunch,
			bRight ? ELxCharacterMotionType::RightPunch : ELxCharacterMotionType::LeftPunch)) return false;
		bRight = !bRight;
		T->SetCastFacing(true, Owner()->GetActorForwardVector());
	}
	else
	{
		if (!C->WeaponBox || !C->IsMeleeWeapon()) return false;
		const auto Attacks = C->Main->GetBasicAttackSkills();
		if (Attacks.IsEmpty()) return false;
		const bool bRotate = !Skill.IsValid();
		if (bRotate) Skill = Attacks[C->State.Combo % Attacks.Num()];
		if (!Attacks.Contains(Skill)) return false;
		auto* Item = T->FindSkillItemByTagID(Skill);
		auto* Runtime = Item ? Item->GetOrCreateSkillObject() : nullptr;
		if (!Runtime || Runtime->GetSkillReleaseType() != ELxSkillReleaseType::DirectRelease) return false;
		FLxSkillCastContext Context;
		Context.AimDirection = T->GetAttackFacingDirection();
		Context.bHasAimDirection = true;
		if (!T->SubmitSkillInput(Skill, ELxSkillReleaseInputState::Start, Context, {})) return false;
		const auto Id = T->GetManagedCastId();
		if (!Id.IsValid()) return false;
		C->State.Id = Id;
		C->State.Skill = Skill;
		C->State.Action = ELxCombatAction::Weapon;
		C->Started = GetWorld()->GetTimeSeconds();
		C->Melee->Request.SourceEquipment = C->Main.Get();
		C->Melee->Request.WeaponCollision = C->WeaponBox;
		C->Melee->Request.SkillIDTag = Skill;
		if (bRotate) C->State.Combo = (C->State.Combo + 1) % Attacks.Num();
	}
	bHeld = bContinuous;
	T->AddStateTagFromSource(LxTag_CharacterState_Combat, LxTag_CharacterState_Combat_Attacking, TEXT("战斗近身攻击"));
	C->Publish();
	return true;
}

void ULxManagedBasicModule::Continue()
{
	if (!bHeld) return;
	const auto* Pawn = Cast<APawn>(Owner());
	if ((Pawn && Pawn->GetController() != Controller.Get()) || !Data() || !Data()->IsCharacterAlive())
	{
		Stop(false);
		Combat()->Publish();
		return;
	}
	if (Combat()->CanAct() && !Start(HeldSkill, true))
	{
		Stop(false);
		Combat()->Publish();
	}
}

void ULxManagedBasicModule::Stop(bool bReset)
{
	bHeld = false;
	Controller.Reset();
	HeldSkill = {};
	if (bReset)
	{
		bRight = false;
		Combat()->State.Combo = 0;
	}
}

void ULxCharacterCombatManagementComponent::OpenStrike(ULxSkill* Skill)
{
	if (!Skill || !Skill->FlowAsset || !WeaponBox || !Main.IsValid() || !MotionId.IsValid()) return;
	for (ULxSkillFlowNode* Node : Skill->FlowAsset->Nodes)
	{
		if (!Node || Node->MarkerClass != ALxManagedWeaponContact::StaticClass()) continue;
		if (State.Action != ELxCombatAction::Idle && State.Id != MotionId) return;
		State.Action = ELxCombatAction::Weapon;
		State.Id = MotionId;
		State.Skill = Skill->GetSkillIDTag();
		Started = GetWorld()->GetTimeSeconds();
		Melee->Request.SourceEquipment = Main.Get();
		Melee->Request.WeaponCollision = WeaponBox;
		Melee->Request.SkillIDTag = State.Skill;
		Melee->Node = Node;
		// 只有施放入口直连的窗口需要同步扫掠，后续节点交由转发单元真正激活时打开。
		const bool bEntryWindow = Skill->FlowAsset->Nodes.ContainsByPredicate([Node](const ULxSkillFlowNode* Entry)
		{
			return Entry && Entry->Kind == ELxSkillFlowNodeKind::Event && Entry->Next.Contains(Node->Id)
				&& (Entry->Event == ELxSkillFlowEvent::Direct || Entry->Event == ELxSkillFlowEvent::ChargeEnd
					|| Entry->Event == ELxSkillFlowEvent::SustainStart);
		});
		if (bEntryWindow) Melee->Open();
		else Publish();
		return;
	}
}

void ALxManagedWeaponContact::ActivateSkillUnit_Implementation()
{
	Super::ActivateSkillUnit_Implementation();
	if (!HasAuthority()) return;
	auto* T = GetOwner() ? GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!T || !T->AttachWeaponContact(this)) CancelSkillUnit();
}

void ALxManagedWeaponContact::Report(const FLxSkillUnitResult& Result)
{
	if (IsSkillUnitActive()) PublishSkillUnitHitResult(Result);
}

bool ULxManagedMeleeModule::Attach(ALxManagedWeaponContact* Unit)
{
	auto* C = Combat();
	if (!Unit || C->State.Action != ELxCombatAction::Weapon || !Node || ContactUnit.IsValid() || Unit->GetSourceSkillId() != C->State.Skill) return false;
	const auto* Flow = Unit->SkillUnitSpec.FeedbackFlow.Get();
	if (!Flow || !Flow->UsesCombatTransaction() || Flow->GetGameTimeSinceCreation() > GetWorld()->GetTimeSeconds() - C->Started + 0.01) return false;
	ContactUnit = Unit;
	if (!C->State.bWindow) Open();
	auto Hits = MoveTemp(Pending);
	for (const auto& HitResult : Hits)
	{
		if (ContactUnit.Get() != Unit) break;
		Unit->Report(HitResult);
	}
	return true;
}
