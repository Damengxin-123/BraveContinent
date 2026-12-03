#include "CharacterSystem/BCMonsterCharacter.h"
#include "LxARPG/LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "Character/BCCharacterDefinition.h"
#include "Character/BCLocomotionComponent.h"
#include "AIController.h"
#include "EngineUtils.h"

ABCMonsterCharacter::ABCMonsterCharacter()
{
	TeamId = 1;
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = AAIController::StaticClass();
	DefinitionAsset = TSoftObjectPtr<UBCCharacterDefinition>(FSoftObjectPath(TEXT("/Game/开发测试/早期原型/角色系统/配置/练习怪.练习怪")));
}

void ABCMonsterCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bEnablePracticeAI || !GetContent()->IsAlive()) { GetLocomotion()->ReleaseInput(); return; }
	DecisionElapsed += DeltaSeconds;
	if (DecisionElapsed < 0.20f) return;
	DecisionElapsed = 0.00f;
	ABCCharacter* Target = nullptr;
	double BestDistance = FMath::Square(DetectionMeters * 100.00f);
	for (TActorIterator<ABCCharacter> It(GetWorld()); It; ++It)
	{
		ABCCharacter* Candidate = *It;
		if (!Candidate->IsPlayerControlled() || !IsHostileTo(Candidate) || !Candidate->GetContent()->IsAlive()) continue;
		const double Distance = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
		if (Distance < BestDistance) { BestDistance = Distance; Target = Candidate; }
	}
	if (Target && !bHadPracticeTarget) ULxGameplayAudioComponent::Emit(this, ELxGameplaySound::MonsterAlert);
	bHadPracticeTarget = Target != nullptr;
	if (!Target) { GetLocomotion()->ReleaseInput(); GetAttack()->CancelCast(); return; }
	const TArray<UBCSkillDefinition*> Skills = GetContent()->GetSkills();
	if (Skills.IsEmpty()) return;
	const double StopDistance = FMath::Max(0.80f, Skills[0]->RangeMeters - 0.40f) * 100.00f;
	if (BestDistance > FMath::Square(StopDistance)) GetLocomotion()->SetWorldMoveInput((Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D());
	else
	{
		GetLocomotion()->ReleaseInput();
		GetAttack()->TryStartSkill(Skills[0], Target);
	}
}
