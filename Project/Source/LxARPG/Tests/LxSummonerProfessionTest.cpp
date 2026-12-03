#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Profession/Logic/LxCharacterProfessionComponent.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkill.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "UObject/UnrealType.h"

/** 从正式职业配置学习技能，在临时世界验证野兽和怪物尸体的原实例转化。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxSummonerProfessionTest, "BraveContinent.Companion.Professions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 数据表缓存由整个进程共用，运行中的游戏会话不得因测试而重载。 */
bool FLxSummonerProfessionTest::RunTest(const FString& Parameters)
{
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
        {
            AddError(TEXT("请在没有运行游戏会话时验证职业数据。"));
            return false;
        }
    auto* Tables = LoadClass<ULxGameDataTablesManager>(nullptr, TEXT("/Game/项目内容/功能资产/玩法配置/游戏数据配置.游戏数据配置_C"));
    auto* WolfClass = LoadClass<ALxAICharacter>(nullptr, TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/灰狼/灰狼角色.灰狼角色_C"));
    if (!TestNotNull(TEXT("游戏数据配置"), Tables) || !TestNotNull(TEXT("灰狼角色"), WolfClass)) return false;
    Tables->GetDefaultObject<ULxGameDataTablesManager>()->LoadDataTables();

    const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
        .CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
    auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->InitializeActorsForPlay(FURL());
    constexpr double Meter = 100.00;
    auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.00, 0.00, -0.50) * Meter, FRotator::ZeroRotator);
    auto* Mesh = Floor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetActorScale3D(FVector(16.00, 16.00, 1.00));
    auto* Hero = World->SpawnActor<ALxPlayerCharacter>(FVector(0.00, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Beast = World->SpawnActor<ALxAICharacter>(WolfClass, FVector(3.00, 1.50, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Corpse = World->SpawnActor<ALxAICharacter>(WolfClass, FVector(3.00, -1.50, 1.05) * Meter, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("野兽"), Beast) || !TestNotNull(TEXT("怪物"), Corpse)) return false;
    auto* PC = World->SpawnActor<APlayerController>();
    PC->SetAsLocalPlayerController();
    PC->Possess(Hero);
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    auto* Party = Hero->GetCompanionComponent();
    TestFalse(TEXT("未学职业不能驯服"), Party->TameBeast(Beast, 6.00f));
    /** 从该角色的背包取职业真正授予的技能。 */
    const auto FindSkill = [Hero](const TCHAR* Name)
    {
        return Hero->GetSkillBackpackComponent()->FindSkillItemByTagID(
            FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("物品.技能.召唤师.")) + Name)), false));
    };
    for (const TCHAR* Name : {TEXT("驯兽师"), TEXT("亡灵法师"), TEXT("唤灵者"), TEXT("契约师")})
    {
        const auto Tag = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("职业.战斗.召唤师.")) + Name)), false);
        if (!TestTrue(Name, Hero->GetCharacterProfessionComponent()->LearnProfession(Tag))) return false;
        if (FCString::Strcmp(Name, TEXT("驯兽师")) == 0)
        {
            TestNotNull(TEXT("驯兽师获得驯服技能"), FindSkill(TEXT("驯服野兽")));
            TestNull(TEXT("未学亡灵法师时没有复活技能"), FindSkill(TEXT("复活怪物")));
        }
    }
    for (const TCHAR* Name : {TEXT("跟随"), TEXT("守护"), TEXT("待命"), TEXT("前往"), TEXT("攻击"), TEXT("死战"), TEXT("自爆")})
        TestNotNull(Name, FindSkill(Name));
    // 不生成掉落，只改测试实例，保留正式死亡和尸体物理。
    const auto* Loot = ALxAICharacter::StaticClass()->FindPropertyByName(TEXT("DeathLoot"));
    if (!TestNotNull(TEXT("怪物掉落配置"), Loot)) return false;
    Loot->ClearValue_InContainer(Corpse);
    // 用生命耗尽的尸体验证真正的资源恢复，而不只切换死亡标记。
    auto* Health = Corpse->GetCharacterAttributeComponent()->GetRuntimeAttributeSet()->FindMutableResourceAttribute(LxTag_Attribute_Resource_Health);
    if (!TestNotNull(TEXT("灰狼生命资源"), Health)) return false;
    Health->Value = 0.00f;
    Corpse->GetCharacterAttributeComponent()->SetCharacterDead();
    TestTrue(TEXT("灰狼可以驯服，死亡怪物可以复活"), Beast->IsTameableBeast() && Corpse->CanRaiseAsSummon());

    /** 以固定准星射线测试补充检测，再执行职业技能的直接释放分支。 */
    const auto CastOn = [&](const TCHAR* Name, ALxAICharacter* Target)
    {
        auto* Item = FindSkill(Name);
        auto* Skill = Item ? Item->GetOrCreateSkillObject() : nullptr;
        if (!TestTrue(Name, Skill && Skill->FlowAsset)) return false;
        FLxPlayerAimResult Aim;
        Aim.ReleaseLocation = Aim.CameraRayStart = Hero->GetActorLocation();
        Aim.CameraRayDirection = (Target->GetCompanionTargetLocation() - Aim.CameraRayStart).GetSafeNormal();
        Aim.AimLocation = Aim.CameraRayStart + Aim.CameraRayDirection * (8.00 * Meter);
        Hero->GetPlayerAimComponent()->ResolveMonsterSkillAim(Aim, Skill->FlowAsset->Nodes);
        if (!TestTrue(FString(Name) + TEXT("准星锁定原对象"), Aim.TargetActor == Target)) return false;
        FLxSkillCastContext Context;
        Context.SourceObject = Item;
        Context.CasterActor = Hero;
        Context.TargetActor = Aim.TargetActor;
        Skill->PrepareSkillForCast(Context);
        auto* Execution = World->SpawnActor<ALxSkillFlowExecution>();
        if (!Execution->Initialize(Skill)) return false;
        Execution->CaptureReleaseTarget(Context);
        Execution->SendEvent(ELxSkillFlowEvent::Direct);
        Execution->Tick(0.02f);
        const auto* Member = Party->FindMember(Target);
        return Member && Member->Kind == ELxCompanionKind::Summon && Target->GetPartyLeader() == Hero
            && Target->GetCharacterAttributeComponent()->IsCharacterAlive() && Target->GetCurrentHealthRatio() > 0.00f;
    };
    TestTrue(TEXT("驯服保留原实例"), CastOn(TEXT("驯服野兽"), Beast));
    TestTrue(TEXT("复活保留原实例并取消尸体销毁时限"), CastOn(TEXT("复活怪物"), Corpse) && Corpse->GetLifeSpan() == 0.00f);
    TestTrue(TEXT("复活恢复满生命且不再产生怪物掉落"), Corpse->GetCurrentHealthRatio() >= 0.99f && !Corpse->UsesMonsterDeath());
    return true;
}
#endif
