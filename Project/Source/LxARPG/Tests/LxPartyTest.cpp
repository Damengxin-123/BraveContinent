#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Model/AI/Logic/LxInstantCombatRuntime.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Companion/Logic/LxDriverSeatComponent.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Characters/LxTrainingDummyCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"

/** 用真实技能流程、角色交互和行为树验证伙伴系统。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxPartyTest, "BraveContinent.Companion.Party",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 引擎定时器在每帧只更新一次，分帧推进伙伴决策。 */
DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FLxPartyStep, TFunction<bool()>, Verify);
bool FLxPartyStep::Update() { return Verify(); }

/** 在独立世界邀请队友，召唤 AI，指挥其与敌对木桩死战和自爆。 */
bool FLxPartyTest::RunTest(const FString& Parameters)
{
    const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
        .CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
    auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    constexpr double Meter = 100.00;
    auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.00, 0.00, -0.50) * Meter, FRotator::ZeroRotator);
    auto* Mesh = Floor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetActorScale3D(FVector(16.00, 16.00, 1.00));
    auto* Hero = World->SpawnActor<ALxPlayerCharacter>(FVector(0.00, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Friend = World->SpawnActor<ALxAICharacter>(FVector(1.50, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    Friend->bRecruitable = true;
    auto* Seat = NewObject<ULxDriverSeatComponent>(Friend);
    Friend->AddInstanceComponent(Seat);
    Seat->SetupAttachment(Friend->GetRootComponent());
    Seat->SetRelativeLocation(FVector::UpVector * Meter);
    Seat->RegisterComponent();
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->SetAsLocalPlayerController();
    Controller->Possess(Hero);
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    auto* OriginalTree = NewObject<ULxNpcBehaviorTree>(Friend);
    TestTrue(TEXT("NPC 使用独立行为树"), Friend->SetCharacterBehaviorTree(OriginalTree));
    auto* Probe = Hero->InteractionProbe.Get();
    Probe->TickComponent(0.10f, LEVELTICK_All, &Probe->PrimaryComponentTick);
    FLxCharacterTestAccess::Interaction(Hero)->SelectEntranceOptionByIndex(0);
    auto* Party = Hero->GetCompanionComponent();
    TestTrue(TEXT("附近交互入队后使用队友树"), Friend->GetPartyLeader() == Hero
        && Cast<ULxTeammateBehaviorTree>(Friend->GetCharacterBehaviorTree()) != nullptr);
    TestEqual(TEXT("队友拒绝召唤指令"), Party->CommandSummons(ELxSummonOrder::Stay, Friend, nullptr, FVector::ZeroVector, false), 0);

    // 直接读取项目内可编辑的技能示例，执行正式释放事件。
    const auto CastSkill = [Hero](const TCHAR* Name, AActor* Target)
    {
        const FString Path = FString::Printf(TEXT("/Game/项目内容/功能资产/技能/伙伴/%s.%s"), Name, Name);
        auto* Flow = LoadObject<ULxSkillFlowAsset>(nullptr, *Path);
        if (!Flow) return false;
        auto* Skill = NewObject<ULxSkill>(Hero);
        Skill->FlowAsset = Flow;
        FLxSkillCastContext Context;
        Context.CasterActor = Hero;
        Context.TargetActor = Target;
        Skill->PrepareSkillForCast(Context);
        return Skill->DispatchFlowEvent(ELxSkillFlowEvent::Direct);
    };
    TestTrue(TEXT("施放召唤技能"), CastSkill(TEXT("召唤史莱姆"), nullptr));
    // 将护盾与生命合计，防止护盾吸收伤害后漏报误伤。
    const auto Vitality = [](ALxBaseCharacter* Actor)
    {
        auto* Set = Actor->FindComponentByClass<ULxCharacterDataTransactionComponent>();
        FLxResourceAttributeData Health, Shield;
        Set->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health);
        Set->GetResourceAttribute(LxTag_Attribute_Resource_Shield, Shield);
        return Health.Value + Shield.Value;
    };
    const float HeroBefore = Vitality(Hero), FriendBefore = Vitality(Friend);
    // 各阶段间隔 0.50 秒，等待技能队列、控制器和实际承伤结算。
    TFunction<bool()> CheckFrame = [=, this, Frame = 0, Enemy = static_cast<ALxTrainingDummyCharacter*>(nullptr)]() mutable
    {
        World->Tick(LEVELTICK_All, 0.10f);
        if (++Frame % 5 != 0) return false;
        auto* Summon = Party->GetSelectedSummon();
        auto* AI = IsValid(Summon) ? Cast<ALxAIController>(Summon->GetController()) : nullptr;
        auto* Runtime = AI ? AI->GetInstantCombatRuntime() : nullptr;
        if (Frame == 5 && TestNotNull(TEXT("召唤技能创建了独立 AI"), Runtime))
        {
            TestTrue(TEXT("召唤物执行跟随"), Runtime->GetCommand() == ELxInstantCommand::FollowLeader);
            Enemy = World->SpawnActor<ALxTrainingDummyCharacter>(Summon->GetActorLocation()
                + Summon->GetActorForwardVector() * (1.00 * Meter), FRotator::ZeroRotator);
            if (TestNotNull(TEXT("敌方木桩"), Enemy))
            {
                TestTrue(TEXT("施放攻击指挥"), CastSkill(TEXT("攻击"), nullptr));
                return false;
            }
        }
        if (Frame >= 10 && Frame < 30) return false;
        if (Frame == 30 && Enemy)
        {
            TestFalse(TEXT("普通攻击指挥让召唤物实际命中敌人"), Enemy->GetRecentDamageHistory().IsEmpty());
            Enemy->SetActorLocation(Hero->GetActorLocation() + FVector(7.00 * Meter, 0.00, 0.00));
            TestTrue(TEXT("切换守护"), CastSkill(TEXT("守护"), nullptr));
            return false;
        }
        if (Frame == 35)
        {
            TestTrue(TEXT("敌人远离队长时回防"), Runtime && Runtime->GetInstructionNode() == FName(TEXT("守护")));
            Enemy->ClearDamageHistory();
            Enemy->SetActorLocation(Summon->GetActorLocation() + Summon->GetActorForwardVector() * Meter);
            return false;
        }
        if (Frame > 35 && Frame < 60) return false;
        if (Frame == 60)
        {
            TestFalse(TEXT("守护中迎击靠近队长的敌人"), Enemy->GetRecentDamageHistory().IsEmpty());
            Enemy->SetActorLocation(Hero->GetActorLocation() + FVector(7.00 * Meter, 0.00, 0.00));
            return false;
        }
        if (Frame == 65)
        {
            TestTrue(TEXT("敌人离开守护半径即脱离追击"), Runtime && Runtime->GetInstructionNode() == FName(TEXT("守护")));
            Enemy->SetActorLocation(Summon->GetActorLocation() + Summon->GetActorForwardVector() * Meter);
            TestTrue(TEXT("施放死战技能"), CastSkill(TEXT("死战"), Enemy));
            return false;
        }
        if (Frame == 70 && TestNotNull(TEXT("召唤物仍受控制"), Runtime))
        {
            const auto* Member = Party->FindMember(Summon);
            TestTrue(TEXT("锁定技能目标并执行死战"), Member && Member->Target == Enemy
                && Runtime->GetInstructionNode() == FName(TEXT("死战")));
            Enemy->ClearDamageHistory();
            TestTrue(TEXT("施放原地自爆技能"), CastSkill(TEXT("自爆"), nullptr));
            return false;
        }
        if (Frame == 75)
        {
            TestTrue(TEXT("自爆消耗召唤物并伤害敌人"), !Summon && !Enemy->GetRecentDamageHistory().IsEmpty());
            TestTrue(TEXT("主人与队友无伤"), Vitality(Hero) >= HeroBefore && Vitality(Friend) >= FriendBefore);
            TestTrue(TEXT("骑乘时暂停队友行为"), Party->RequestDrive(Seat)
                && CastChecked<ALxAIController>(Friend->GetController())->IsBehaviorPaused());
        }
        TestTrue(TEXT("离队后恢复原来的 NPC 树"), Party->RequestPartyAction(Friend, ELxPartyInteraction::Leave)
            && Friend->GetCharacterBehaviorTree() == OriginalTree && !Friend->GetPartyLeader()
            && !Party->IsDriving() && !Party->RequestDrive(Seat));
        World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        return true;
    };
    ADD_LATENT_AUTOMATION_COMMAND(FLxPartyStep(CheckFrame));
    return true;
}
#endif
