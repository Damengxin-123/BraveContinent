#include "LxCharacterContentComponent.h"

#include "LxCharacterContentModuleBase.h"
#include "LxARPG/LxSource/Model/Buff/Logic/LxCharacterBuffComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Profession/Logic/LxCharacterProfessionComponent.h"
#include "LxARPG/LxSource/Model/Quest/Logic/LxCharacterQuestModule.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"

ULxCharacterContentComponent::ULxCharacterContentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;

	BackpackModule = CreateDefaultSubobject<ULxCharacterBackpackModule>(TEXT("背包模块"));
	EquipmentModule = CreateDefaultSubobject<ULxCharacterEquipmentModule>(TEXT("装备模块"));
	SkillBackpackModule = CreateDefaultSubobject<ULxSkillBackpackModule>(TEXT("技能背包模块"));
	BuffModule = CreateDefaultSubobject<ULxCharacterBuffModule>(TEXT("Buff模块"));
	ProfessionModule = CreateDefaultSubobject<ULxCharacterProfessionModule>(TEXT("职业模块"));
	QuestModule = CreateDefaultSubobject<ULxCharacterQuestModule>(TEXT("任务模块"));
}

void ULxCharacterContentComponent::BaseComponentInitialize()
{
	if (bContentInitialized)
	{
		return;
	}

	bContentInitialized = true;
	if (BackpackModule) BackpackModule->InitializeModule(this);
	if (EquipmentModule) EquipmentModule->InitializeModule(this);
	if (SkillBackpackModule) SkillBackpackModule->InitializeModule(this);
	if (BuffModule) BuffModule->InitializeModule(this);
	if (ProfessionModule) ProfessionModule->InitializeModule(this);
	if (QuestModule) QuestModule->InitializeModule(this);
	RegisterReplicatedModules();
}

void ULxCharacterContentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (QuestModule) QuestModule->ShutdownModule();
	if (ProfessionModule) ProfessionModule->ShutdownModule();
	if (BuffModule) BuffModule->ShutdownModule();
	if (SkillBackpackModule) SkillBackpackModule->ShutdownModule();
	if (EquipmentModule) EquipmentModule->ShutdownModule();
	if (BackpackModule) BackpackModule->ShutdownModule();
	Super::EndPlay(EndPlayReason);
}

void ULxCharacterContentComponent::ServerAddBackpackItems_Implementation(const TArray<FLxItemQuote>& InItems)
{
	// 专用服的物品来源由服务端交互、奖励和结算决定。
	if (!GetOwner() || GetOwner()->GetNetMode() == NM_DedicatedServer) return;
	if (BackpackModule != nullptr)
	{
		BackpackModule->AddItemList(InItems);
	}
}

void ULxCharacterContentComponent::RegisterReplicatedModules()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}

	const ELifetimeCondition PersonalData = GetOwner()->GetNetMode() == NM_DedicatedServer ? COND_OwnerOnly : COND_None;
	AddReplicatedSubObject(BackpackModule, PersonalData);
	AddReplicatedSubObject(EquipmentModule);
	AddReplicatedSubObject(SkillBackpackModule, PersonalData);
	AddReplicatedSubObject(BuffModule);
	AddReplicatedSubObject(ProfessionModule, PersonalData);
	AddReplicatedSubObject(QuestModule, PersonalData);
}

bool ULxCharacterContentComponent::RequestLearnProfession(FGameplayTag ProfessionID)
{
	return GetOwner() && GetOwner()->HasAuthority() && ProfessionModule
		&& ProfessionModule->LearnProfession(ProfessionID, 1, true, true);
}

void ULxCharacterContentComponent::ServerCommitRuneSkill_Implementation(const FLxRuneSkillRecipe& Recipe, FGuid RequestId)
{
	if (!RequestId.IsValid() || !SkillBackpackModule || !GetOwner() || !GetOwner()->HasAuthority()) return;
	const FText Error = SkillBackpackModule->CommitRuneSkill(Recipe);
	ClientRuneSkillCommitted(RequestId, Error);
}

void ULxCharacterContentComponent::ClientRuneSkillCommitted_Implementation(FGuid RequestId, const FText& Error)
{
	if (SkillBackpackModule) SkillBackpackModule->OnRuneSkillSubmitted.Broadcast(RequestId, Error);
}
