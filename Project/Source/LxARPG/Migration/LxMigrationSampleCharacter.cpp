#include "LxMigrationSampleCharacter.h"
#include "LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "Components/SkeletalMeshComponent.h"

void ALxMigrationSampleCharacter::InitializeDefaultGameplayContent()
{
    Super::InitializeDefaultGameplayContent();
    if (bDefaultContentApplied) return;
    bDefaultContentApplied = true;
    if (ULxCharacterDataTransferComponent* Data = GetCharacterDataTransferComponent())
    {
        // 主关卡用名册奖励起步，试验场仍保留整套测试物品和技能。
        if (InitialProfessions.Contains(FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.测试战士"), false))
            && Data->GetQuestState(FGameplayTag::RequestGameplayTag(TEXT("任务.海岸巡行"), false),
                FGameplayTag::RequestGameplayTag(TEXT("任务.海岸巡行.巡行名册"), false)) == ELxQuestRuntimeState::ReadyToSubmit)
        {
            return;
        }
        Data->AddItemListToBackpack(InitialItems);
        Data->AddSkillItemsToSkillBackpack(InitialSkills);
        for (const FGameplayTag& Profession : InitialProfessions) Data->LearnProfession(Profession);
    }
}

void ALxMigrationSampleCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority() || !bEnablePlaceholderCasting || Cast<ULxAnimInstanceBase>(GetMesh()->GetAnimInstance())) return;
    ULxCharacterAnimationProcessComponent* Animation = GetCharacterAnimationProcessComponent();
    if (!Animation) return;
    const FLxCharacterAnimationSignal Signal = Animation->GetCurrentActionAnimationSignal();
    if (PlaceholderCastID != Signal.CastId)
    {
        PlaceholderCastID = Signal.CastId;
        PlaceholderElapsedSeconds = 0.00f;
        bPlaceholderReleased = false;
    }
    if (!PlaceholderCastID.IsValid()) return;
    PlaceholderElapsedSeconds += DeltaSeconds;
    FLxCharacterAnimationEvent Event;
    Event.CastId = PlaceholderCastID; Event.SkillId = Signal.SkillId; Event.bActionChannel = true;
    if (!bPlaceholderReleased && PlaceholderElapsedSeconds >= 0.15f)
    {
        bPlaceholderReleased = true;
        Event.NotifyName = FLxCharacterAnimationEvent::ReleaseName();
        Animation->OnAnimationEvent.Broadcast(Event);
    }
    if (PlaceholderElapsedSeconds >= 0.45f && !Signal.bHoldPose && Animation->GetCurrentActionAnimationSignal().CastId == PlaceholderCastID)
    {
        Event.NotifyName = FLxCharacterAnimationEvent::FinishName();
        Animation->OnAnimationEvent.Broadcast(Event);
    }
}
