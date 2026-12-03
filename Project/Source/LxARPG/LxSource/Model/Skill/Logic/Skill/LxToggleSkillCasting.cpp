#include "LxSkillCastComponent.h"
#include "LxSkill.h"
#include "LxSkillFlowExecution.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatComponent.h"

bool ULxSkillCastModule::ToggleSkill(ULxSkill* Skill, const FLxSkillCastContext& Context)
{
	if (!Skill || !GetOwner() || !GetOwner()->HasAuthority() || !GetWorld()
		|| Skill->GetSkillReleaseType() != ELxSkillReleaseType::Toggle) return false;
	if (auto* Existing = ToggleFlows.Find(Skill))
	{
		if (IsValid(*Existing) && (*Existing)->IsToggleActive())
		{
			(*Existing)->StopToggle();
			return true;
		}
		ToggleFlows.Remove(Skill);
	}
	FText Error;
	if (!OwnerComponent || !OwnerComponent->CanStartSkillCast() || !Skill->FlowAsset->Validate(Error)) return false;
	// 单独准备本次上下文，不能改写正在释放的其他技能和动画会话。
	Skill->PrepareSkillForCast(NormalizeCastContext(Context));
	Skill->OnSkillHitEntriesReady.RemoveAll(this);
	Skill->OnSkillHitEntriesReady.AddUObject(this, &ULxSkillCastModule::HandleSkillHitEntriesReady);
	Skill->OnPersistentSkillHitEntriesReady.RemoveAll(this);
	Skill->OnPersistentSkillHitEntriesReady.AddUObject(this, &ULxSkillCastModule::HandlePersistentSkillHitEntriesReady);
	Skill->OnSkillEffectsRemoved.RemoveAll(this);
	Skill->OnSkillEffectsRemoved.AddUObject(this, &ULxSkillCastModule::HandleSkillEffectsRemoved);
	auto* Flow = GetWorld()->SpawnActor<ALxSkillFlowExecution>();
	if (!Flow) return false;
	if (!Flow->Initialize(Skill) || !Flow->StartToggle()) { Flow->Destroy(); return false; }
	Flow->OnToggleStopped.AddUObject(this, &ULxSkillCastModule::HandleToggleFlowStopped);
	ToggleFlows.Add(Skill, Flow);
	const FGameplayTag Id = Skill->GetSkillIDTag();
	if (Id.IsValid()) ActiveToggleSkillIds.AddTag(Id);
	GetOwner()->ForceNetUpdate();
	return true;
}

void ULxSkillCastModule::HandleToggleFlowStopped(ALxSkillFlowExecution* Flow)
{
	for (auto It = ToggleFlows.CreateIterator(); It; ++It)
	{
		if (It.Value() != Flow) continue;
		if (It.Key()) ActiveToggleSkillIds.RemoveTag(It.Key()->GetSkillIDTag());
		It.RemoveCurrent();
	}
	if (GetOwner()) GetOwner()->ForceNetUpdate();
}

void ULxSkillCastModule::StopAllToggleSkills()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	TArray<TObjectPtr<ALxSkillFlowExecution>> Flows;
	ToggleFlows.GenerateValueArray(Flows);
	for (ALxSkillFlowExecution* Flow : Flows) if (IsValid(Flow)) Flow->StopToggle();
	ToggleFlows.Reset();
	ActiveToggleSkillIds.Reset();
}
