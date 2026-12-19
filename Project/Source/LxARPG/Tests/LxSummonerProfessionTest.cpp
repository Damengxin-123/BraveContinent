#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedSkillCastModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Misc/ScopeExit.h"
#include "Components/StaticMeshComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"
#include "Components/WidgetComponent.h"
#include "LxSource/UI/WorldSpace/AICharacterInfo/LxAICharacterInfoWidget.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkill.h"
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
    auto* SlimeClass = LoadClass<ALxAICharacter>(nullptr, TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/史莱姆/史莱姆角色.史莱姆角色_C"));
    if (!TestNotNull(TEXT("史莱姆角色"), SlimeClass) || !TestNotNull(TEXT("游戏数据配置"), Tables) || !TestNotNull(TEXT("灰狼角色"), WolfClass)) return false;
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
    auto* HeroClass = LoadClass<ALxPlayerCharacter>(nullptr, TEXT("/Game/项目内容/测试资产/架构测试/角色/测试角色.测试角色_C"));
    if (!TestNotNull(TEXT("冒险者角色"), HeroClass)) return false;
    auto* Hero = World->SpawnActor<ALxPlayerCharacter>(HeroClass, FVector(0.00, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Beast = World->SpawnActor<ALxAICharacter>(WolfClass, FVector(3.00, 1.50, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Corpse = World->SpawnActor<ALxAICharacter>(SlimeClass, FVector(3.00, -1.50, 1.05) * Meter, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("野兽"), Beast) || !TestNotNull(TEXT("怪物"), Corpse)) return false;
    auto* PC = World->SpawnActor<APlayerController>();
    PC->SetAsLocalPlayerController();
    PC->Possess(Hero);
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    Hero->InitialCharacterInformation();
    auto* Party = Hero->GetCompanionComponent();
    TestFalse(TEXT("未学职业不能驯服"), Party->TameBeast(Beast, 6.00f));
    /** 从该角色的背包取职业真正授予的技能。 */
    const auto FindSkill = [Hero](const TCHAR* Name)
    {
        return Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>()->FindSkillItemByTagID(
            FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("物品.技能.召唤师.")) + Name)), false));
    };
    for (const TCHAR* Name : {TEXT("驯兽师"), TEXT("亡灵法师"), TEXT("唤灵者"), TEXT("契约师")})
    {
        const auto Tag = FGameplayTag::RequestGameplayTag(FName(*(FString(TEXT("职业.战斗.召唤师.")) + Name)), false);
        if (!TestTrue(Name, Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>()->LearnProfession(Tag))) return false;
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
    auto* Life = Corpse->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    FLxResourceAttributeData Health;
    if (!TestTrue(TEXT("史莱姆生命资源"), Life && Life->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health))) return false;
    Life->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, -Health.Value}});
    Corpse->FindComponentByClass<ULxCharacterDataTransactionComponent>()->SetCharacterDead();
    // 等待死亡物理落地，再从玩家视角选择尸体。
    for (int32 Frame = 0; Frame < 60; ++Frame) World->Tick(LEVELTICK_All, 0.02f);
    TestTrue(TEXT("灰狼可以驯服，死亡怪物可以复活"), Beast->IsTameableBeast() && Corpse->CanRaiseAsSummon());

    /** 验证怪物选取；复活额外经过正式玩家的按住施法、动画通知和松键结算。 */
    const auto CastOn = [&](const TCHAR* Name, ALxAICharacter* Target)
    {
        auto* Item = FindSkill(Name);
        auto* Skill = Item ? Item->GetOrCreateSkillObject() : nullptr;
        if (!TestTrue(Name, Skill && Skill->FlowAsset)) return false;
        FLxPlayerAimResult Aim;
        Aim.ReleaseLocation = Hero->GetActorLocation();
        // 镜头从尸体外侧向下看，覆盖准星命中但尸体位于角色侧后方的情况。
        Aim.CameraRayStart = Target == Corpse
            ? Target->GetCompanionTargetLocation() + FVector(1.50, 0.00, 2.00) * Meter
            : Aim.ReleaseLocation;
        Aim.CameraRayDirection = (Target->GetCompanionTargetLocation() - Aim.CameraRayStart).GetSafeNormal();
        Aim.AimLocation = Aim.CameraRayStart + Aim.CameraRayDirection * (8.00 * Meter);
        FLxCharacterTestAccess::Aim(Hero)->ResolveMonsterSkillAim(Aim, Skill->FlowAsset->Nodes);
        if (!TestTrue(FString(Name) + TEXT("准星锁定原对象"), Aim.TargetActor == Target)) return false;
        if (Target == Corpse)
        {
            auto* Equipment = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            auto* Staff = ULxItemBase::CreateItemObject(Hero, FLxItemQuote(
                FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.法杖.单手法杖.蓝晶法杖")), 1));
            if (!TestTrue(TEXT("装备蓝晶法杖"), !Equipment->GetEquipmentSlots().IsEmpty()
                && Equipment->SetEquipmentItem(Equipment->GetEquipmentSlots()[0], Staff))) return false;
            auto* Camera = Hero->GetFollowCamera();
            Camera->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
            Camera->SetWorldLocationAndRotation(Aim.CameraRayStart, Aim.CameraRayDirection.Rotation());
            auto* Module = FLxCharacterTestAccess::Aim(Hero);
            auto* Casting = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            const auto Context = Module->MakeAimSkillCastContext(Item);
            if (!TestTrue(TEXT("镜头实际命中史莱姆尸体"), Context.TargetActor == Target)
                || !TestTrue(TEXT("快捷栏开始复活施法"), Casting->StartHeldSkillItem(Item, Context))) return false;
            for (int32 Frame = 0; Frame < 150 && !Party->FindMember(Target); ++Frame)
            {
                Hero->GetMesh()->TickAnimation(0.02f, false);
                Hero->GetMesh()->RefreshBoneTransforms();
                World->Tick(LEVELTICK_All, 0.02f);
            }
            Casting->StopHeldSkillCast(false);
            World->Tick(LEVELTICK_All, 0.02f);
            // 单个编辑器帧内显式推进松键时创建的技能流程。
            for (TActorIterator<ALxSkillFlowExecution> Flow(World); Flow; ++Flow) Flow->Tick(0.02f);
            const auto* Release = FindObject<ULxManagedSkillCastModule>(Hero->FindComponentByClass<ULxCharacterCombatManagementComponent>(), TEXT("战斗技能释放模块"));
            TestTrue(TEXT("施法动作触发正式释放"), Release && Release->GetHeldReleaseCount() > 0);
            return Party->FindMember(Target) && Target->GetPartyLeader() == Hero;
        }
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
            && Target->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive() && Target->GetCurrentHealthRatio() > 0.00f;
    };
    TestTrue(TEXT("驯服保留原实例"), CastOn(TEXT("驯服野兽"), Beast));
    // 记录同一只史莱姆复活前后的实际血条控件，包括蓝图画刷的染色。
    UProgressBar* HealthBar = nullptr;
    TInlineComponentArray<UWidgetComponent*> Widgets(Corpse);
    for (UWidgetComponent* Component : Widgets)
    {
        auto* Info = Cast<ULxAICharacterInfoWidget>(Component->GetUserWidgetObject());
        if (!Info) continue;
        Info->TakeWidget();
        HealthBar = Cast<UProgressBar>(Info->GetWidgetFromName(TEXT("生命值进度条")));
        if (!HealthBar) HealthBar = Cast<UProgressBar>(Info->WidgetTree->RootWidget);
        if (HealthBar) break;
    }
    if (!TestNotNull(TEXT("史莱姆头顶血条"), HealthBar)) return false;
    /** 获取进度条填充色与画刷颜色相乘后的实际显示颜色。 */
    const auto BarColor = [HealthBar]()
    {
        return HealthBar->GetFillColorAndOpacity() * HealthBar->GetWidgetStyle().FillImage.TintColor.GetSpecifiedColor();
    };
    const FLinearColor EnemyColor = BarColor();
    TestTrue(TEXT("野外史莱姆显示红色血条"), EnemyColor.R > EnemyColor.G);
    TestTrue(TEXT("复活保留原实例并取消尸体销毁时限"), CastOn(TEXT("复活怪物"), Corpse) && Corpse->GetLifeSpan() == 0.00f);
    Corpse->TickActor(0.02f, LEVELTICK_All, Corpse->PrimaryActorTick);
    const FLinearColor AllyColor = BarColor();
    TestTrue(TEXT("复活入队的同一只史莱姆显示绿色血条"), AllyColor.G > AllyColor.R && AllyColor.G > AllyColor.B);
    TestTrue(TEXT("复活恢复满生命且不再产生怪物掉落"), Corpse->GetCurrentHealthRatio() >= 0.99f && !Corpse->UsesMonsterDeath());
    auto* Attack = FindSkill(TEXT("攻击"));
    if (!TestNotNull(TEXT("攻击指挥技能"), Attack)) return false;
    FLxSkillCastContext Context;
    Context.CasterActor = Hero;
    Context.SourceObject = Attack;
    auto* Command = Attack->GetOrCreateSkillObject();
    Command->PrepareSkillForCast(Context);
    Command->DispatchFlowEvent(ELxSkillFlowEvent::Direct);
    for (TActorIterator<ALxSkillFlowExecution> Flow(World); Flow; ++Flow) Flow->Tick(0.02f);
    for (auto* Ally : {Beast, Corpse})
    {
        const auto* Member = Party->FindMember(Ally);
        TestTrue(TEXT("无需指定目标即可让全部召唤物切换攻击状态"), Member && Member->SummonState == ELxSummonState::Attack
            && Member->Order == ELxSummonOrder::Attack && !Member->Target);
    }
    return true;
}
#endif
