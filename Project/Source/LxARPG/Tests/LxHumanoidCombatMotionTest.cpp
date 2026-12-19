#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedArrow.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxSource/UI/ShortcutBar/LxShortcutBarWidget.h"
#include "LxSource/UI/ItemGrid/LxItemGridWidget.h"
#include "AIController.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "LxSource/UI/Manager/LxUIManager.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "GameFramework/RootMotionSource.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxSource/Player/Characters/LxTrainingDummyCharacter.h"
#include "LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"

/** 在独立游戏世界用正式角色出拳击中木桩，并验证后撤距离、互斥和墙体阻挡。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxHumanoidCombatMotionTest, "BraveContinent.Animation.HumanoidCombatMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxHumanoidCombatMotionTest::RunTest(const FString& Parameters)
{
    const auto* DataTables = LxCharacterRace::GetConfiguredManager();
    if (!TestNotNull(TEXT("加载正式战斗数据配置"), DataTables)) return false;
    const_cast<ULxGameDataTablesManager*>(DataTables)->LoadDataTables();

    const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
        .CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->InitializeActorsForPlay(FURL());
    /** 以米配置简易地面或挡墙。 */
    auto Box = [World](FVector CenterMeters, FVector SizeMeters)
    {
        auto* Block = World->SpawnActor<AStaticMeshActor>(CenterMeters * 100.0, FRotator::ZeroRotator);
        auto* Mesh = Block->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Block->SetActorScale3D(SizeMeters);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    };
    Box(FVector(0, 0, -0.50), FVector(20, 12, 1));
    auto* Class = LoadClass<ALxBaseCharacter>(nullptr, TEXT("/Game/项目内容/测试资产/架构测试/角色/测试角色.测试角色_C"));
    if (!TestNotNull(TEXT("人类男性派生测试角色"), Class)) return false;
    auto* Hero = World->SpawnActor<ALxBaseCharacter>(Class, FVector(0, 0, 105), FRotator::ZeroRotator);
    auto* Dummy = World->SpawnActor<ALxTrainingDummyCharacter>(FVector(100, 0, 105), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("冒险者"), Hero) || !TestNotNull(TEXT("木桩"), Dummy)) return false;
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    Hero->InitialCharacterInformation();
    Dummy->InitialCharacterInformation();
    auto* Move = Hero->GetCharacterMovement();
    World->SpawnActor<AAIController>()->Possess(Hero);
    Move->SetMovementMode(MOVE_Walking);
    auto* Actions = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!TestNotNull(TEXT("动作组件"), Actions)) return false;
    /** 固定帧长推进移动、骨骼、动画通知和真实伤害结算。 */
    auto* Behavior = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    auto Step = [World, Hero, Move, Actions, Behavior](int32 Frames, bool bTickControl = false)
    {
        for (int32 Index = 0; Index < Frames; ++Index)
        {
            // 同一编辑器帧内的第二次世界 Tick 会跳过已调度的组件，按游戏内顺序显式推进。
            Move->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Move->PrimaryComponentTick);
            if (bTickControl)
            {
                auto* Control = Hero->FindComponentByClass<ULxCharacterMovementControlComponent>();
                Control->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Control->PrimaryComponentTick);
            }
            // 动作与事件按帧推进，不依赖这一步是否模拟控制输入。
            auto* Motion = Hero->FindComponentByClass<ULxCharacterMovementManagementComponent>();
            Motion->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Motion->PrimaryComponentTick);
            Hero->GetMesh()->TickAnimation(1.0f / 60.0f, false);
            Hero->GetMesh()->RefreshBoneTransforms();
            static_cast<UActorComponent*>(Hero->FindComponentByClass<ULxCharacterCombatManagementComponent>())->TickComponent(1.0f / 60.0f, LEVELTICK_All, &Hero->FindComponentByClass<ULxCharacterCombatManagementComponent>()->PrimaryComponentTick);
            World->Tick(LEVELTICK_All, 1.0f / 60.0f);
        }
    };
    Step(35);
    AddInfo(FString::Printf(TEXT("角色高度 %.2f 米，移动模式 %s"), Hero->GetActorLocation().Z * 0.01f, *Move->GetMovementName()));
    if (!TestTrue(TEXT("角色已站在测试地面"), Move->IsMovingOnGround())) return false;
    auto* Animation = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    TestFalse(TEXT("空闲时初始为收起状态"), Behavior->IsCombatStanceActive());
    /** 在网格空间比较手腕高度，排除移动和角色位置影响。 */
    auto HandHeight = [Hero](FName Bone) { return Hero->GetMesh()->GetSocketTransform(Bone, RTS_Component).GetLocation().Z * 0.01; };
    const double RelaxedLeft = HandHeight(TEXT("hand_l"));
    const double RelaxedRight = HandHeight(TEXT("hand_r"));
    for (int32 Index = 0; Index < 2; ++Index)
    {
        TestTrue(TEXT("空手普攻入口"), Actions->Attack());
        const auto Expected = Index == 0 ? ELxCharacterMotionType::LeftPunch : ELxCharacterMotionType::RightPunch;
        TestEqual(TEXT("左右拳交替"), Animation->GetCurrentActionAnimationSignal().AnimationType, Expected);
        Actions->Dodge();
        TestEqual(TEXT("出拳期间不会抢占为闪避"), Animation->GetCurrentActionAnimationSignal().AnimationType, Expected);
        Step(85);
        TestEqual(TEXT("每拳只命中木桩一次"), Dummy->GetRecentDamageHistory().Num(), Index + 1);
        TestFalse(TEXT("拳击结束解锁"), Actions->IsBodyActionBusy());
    }
    // 快捷栏尚未构建时，由输入源驱动战斗，重复绑定不能重复执行。
    auto* SourceInput = Hero->FindComponentByClass<ULxPlayerControlComponent>();
    if (!TestNotNull(TEXT("角色输入源"), SourceInput)) return false;
    Actions->BindPlayerInput(SourceInput);
    Actions->BindPlayerInput(SourceInput);
    SourceInput->OnInput.Broadcast(ELxInputActionID::ShortcutUse, FLxInputValue(true));
    TestTrue(TEXT("无界面点按徒手普攻"), Actions->GetCombatAction().Id.IsValid());
    const FGuid TapId = Animation->GetCurrentActionAnimationSignal().CastId;
    TestEqual(TEXT("每次按下从左拳开始"), Animation->GetCurrentActionAnimationSignal().AnimationType, ELxCharacterMotionType::LeftPunch);
    SourceInput->OnInput.Broadcast(ELxInputActionID::ShortcutUse, FLxInputValue(false));
    TestEqual(TEXT("点按松开不打断当前拳"), Animation->GetCurrentActionAnimationSignal().CastId, TapId);
    Step(85);
    TestEqual(TEXT("点按只命中一次"), Dummy->GetRecentDamageHistory().Num(), 3);
    TestFalse(TEXT("点按不续招"), Actions->IsBodyActionBusy());
    TestTrue(TEXT("出拳结束后保留徒手架势"), Behavior->IsCombatStanceActive());
    TestTrue(TEXT("战斗待机双拳抬高"), HandHeight(TEXT("hand_l")) > RelaxedLeft + 0.13
        && HandHeight(TEXT("hand_r")) > RelaxedRight + 0.13);
    Step(285, true);
    TestFalse(TEXT("脱战后恢复收起状态"), Behavior->IsCombatStanceActive());
    TestTrue(TEXT("脱战后双手自然垂下"), FMath::Abs(HandHeight(TEXT("hand_l")) - RelaxedLeft) < 0.10
        && FMath::Abs(HandHeight(TEXT("hand_r")) - RelaxedRight) < 0.10);

    TestTrue(TEXT("长按徒手普攻"), Actions->BeginBasicAttack());
    FGuid PreviousPunch;
    for (const auto Expected : { ELxCharacterMotionType::LeftPunch, ELxCharacterMotionType::RightPunch, ELxCharacterMotionType::LeftPunch })
    {
        for (int32 Frame = 0; Frame < 85; ++Frame)
        {
            const auto& Signal = Animation->GetCurrentActionAnimationSignal();
            if (Signal.CastId.IsValid() && Signal.CastId != PreviousPunch) break;
            Step(1);
        }
        const auto& Signal = Animation->GetCurrentActionAnimationSignal();
        TestTrue(TEXT("续招拥有独立的动作编号"), Signal.CastId.IsValid() && Signal.CastId != PreviousPunch);
        TestEqual(TEXT("长按自动交替左右拳"), Signal.AnimationType, Expected);
        PreviousPunch = Signal.CastId;
    }
    Actions->EndBasicAttack();
    TestEqual(TEXT("长按松开保留当前拳"), Animation->GetCurrentActionAnimationSignal().CastId, PreviousPunch);
    Step(85);
    TestEqual(TEXT("长按三拳各命中一次"), Dummy->GetRecentDamageHistory().Num(), 6);
    TestFalse(TEXT("松开后打完当前拳即停止"), Actions->IsBodyActionBusy());

    const FVector BeforeMovingAttack = Hero->GetActorLocation();
    const FRotator AttackFacing = Hero->GetActorRotation();
    const float NormalSpeed = Move->MaxWalkSpeed;
    /** 用同一拳在同一帧的网格空间姿势比较走停，排除角色世界位移。 */
    auto BonePose = [Hero](FName Bone) { return Hero->GetMesh()->GetSocketTransform(Bone, RTS_Component); };
    TestTrue(TEXT("记录站立左拳的上半身姿势"), Actions->BeginBasicAttack());
    Actions->EndBasicAttack();
    Step(26);
    const FQuat StandingFist = BonePose(TEXT("lowerarm_l")).GetRotation();
    const FVector StandingFoot = BonePose(TEXT("foot_l")).GetLocation();
    Step(85);

    TestTrue(TEXT("移动测试从同一个左拳开始"), Actions->BeginBasicAttack());
    Actions->EndBasicAttack();
    const FGuid MovingAttackId = Animation->GetCurrentActionAnimationSignal().CastId;
    TestTrue(TEXT("出拳时速度上限降至正常步态的百分之六十"),
        FMath::IsNearlyEqual(Move->MaxWalkSpeed, NormalSpeed * 0.60f, 1.0f));
    Step(12);
    for (int32 Frame = 0; Frame < 14; ++Frame)
    {
        Behavior->HandleMoveInput(FVector2D(1.0, 0.0));
        Step(1, true);
    }
    TestTrue(TEXT("攻击期间移动输入实际推动角色"),
        FVector::DistSquared2D(BeforeMovingAttack, Hero->GetActorLocation()) > FMath::Square(10.0)
        && Move->Velocity.Size2D() <= Move->MaxWalkSpeed + 1.0);
    TestTrue(TEXT("攻击期间移动输入保留出招朝向"), Hero->GetActorRotation().Equals(AttackFacing, 1.0));
    TestEqual(TEXT("移动期间仍是同一次攻击"), Animation->GetCurrentActionAnimationSignal().CastId, MovingAttackId);
    TestTrue(TEXT("移动时下半身切换到步态"),
        FVector::DistSquared(StandingFoot, BonePose(TEXT("foot_l")).GetLocation()) > FMath::Square(2.0));
    TestTrue(TEXT("走停切换不混入旧的出拳上半身姿势"),
        FMath::RadiansToDegrees(StandingFist.AngularDistance(BonePose(TEXT("lowerarm_l")).GetRotation())) < 6.00);
    Move->StopMovementImmediately();
    Behavior->RefreshBaseBehaviorState();
    Step(2, true);
    TestEqual(TEXT("松开移动输入仍保留当前攻击"), Animation->GetCurrentActionAnimationSignal().CastId, MovingAttackId);
    Step(85);
    TestTrue(TEXT("攻击结束恢复正常速度"), FMath::IsNearlyEqual(Move->MaxWalkSpeed, NormalSpeed, 1.0f));
    Hero->SetActorLocationAndRotation(BeforeMovingAttack, AttackFacing, false, nullptr, ETeleportType::TeleportPhysics);

    /** 通过角色输入真实起跳，推进到下降段，方便检查攻击跨越落地。 */
    auto JumpUntilDescending = [&]()
    {
        Behavior->HandleJumpInput(true);
        for (int32 Frame = 0; Frame < 6 && !Move->IsFalling(); ++Frame) Step(1, true);
        Behavior->HandleJumpInput(false);
        for (int32 Frame = 0; Frame < 60 && Move->IsFalling() && Move->Velocity.Z >= 0.00; ++Frame) Step(1, true);
        return Move->IsFalling() && Move->Velocity.Z < 0.00;
    };
    if (!TestTrue(TEXT("通过正常输入起跳并进入下降段"), JumpUntilDescending())) return false;
    Actions->Dodge();
    TestFalse(TEXT("空中不会触发地面后撤"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());
    TestTrue(TEXT("跳跃中点按徒手普攻"), Actions->BeginBasicAttack());
    Actions->EndBasicAttack();
    const FGuid AirPunchId = Animation->GetCurrentActionAnimationSignal().CastId;
    TestTrue(TEXT("空中立即使出左拳"), AirPunchId.IsValid()
        && Animation->GetCurrentActionAnimationSignal().AnimationType == ELxCharacterMotionType::LeftPunch);
    TestEqual(TEXT("空中出拳保持滞空基础动作"), Animation->GetCurrentBaseAnimationSignal().AnimationType, ELxCharacterMotionType::Airborne);
    for (int32 Frame = 0; Frame < 85 && Move->IsFalling(); ++Frame) Step(1, true);
    TestTrue(TEXT("出拳期间能正常落地"), Move->IsMovingOnGround());
    TestEqual(TEXT("落地时保持同一拳"), Animation->GetCurrentActionAnimationSignal().CastId, AirPunchId);
    Step(85);
    TestFalse(TEXT("空中点按的出拳正常收尾"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());

    const FVector Start = Hero->GetActorLocation();
    Actions->Dodge();
    TestEqual(TEXT("闪避动作信号"), Animation->GetCurrentActionAnimationSignal().AnimationType, ELxCharacterMotionType::Backstep);
    Step(10);
    if (auto Force = Move->GetRootMotionSource(TEXT("后撤闪避")))
        AddInfo(FString::Printf(TEXT("后撤检查：朝向 %s，速度 %s，位移 %s，位移源时间 %.2f 秒，根运动模式 %d"),
            *Hero->GetActorForwardVector().ToString(), *Move->Velocity.ToString(), *(Hero->GetActorLocation()-Start).ToString(),
            Force->GetTime(), int32(Hero->GetMesh()->GetAnimInstance()->RootMotionMode.GetValue())));
    Step(80);
    const float DistanceMeters = (Start.X - Hero->GetActorLocation().X) * 0.01f;
    AddInfo(FString::Printf(TEXT("空地下后撤 %.2f 米"), DistanceMeters));
    TestTrue(TEXT("空地向后移动并结束"), DistanceMeters > 1.65f && DistanceMeters < 2.15f && !Actions->IsBodyActionBusy());
    const FVector BeforeWall = Hero->GetActorLocation();
    Box(FVector(BeforeWall.X * 0.01f - 1.0f, 0, 1), FVector(0.15, 4, 2));
    Actions->Dodge();
    Step(90);
    const float BlockedMeters = (BeforeWall.X - Hero->GetActorLocation().X) * 0.01f;
    AddInfo(FString::Printf(TEXT("遇墙后撤 %.2f 米"), BlockedMeters));
    TestTrue(TEXT("墙体阻挡胶囊"), BlockedMeters >= 0.0f && BlockedMeters < 0.95f);
    // 通过原技能动作入口检查新挥击与举盾的通知编号和实际播放顺序。
    FGuid ExpectedId;
    TArray<FName> Marks;
    const FDelegateHandle Handle = Animation->OnMotionNotify.AddLambda([&](const FLxCharacterAnimationEvent& Event)
    {
        if (Event.CastId == ExpectedId) Marks.Add(Event.NotifyName);
    });
    for (const TCHAR* Skill : { TEXT("物品.技能.碎岩重击"), TEXT("物品.技能.旋风斩") })
    {
        ExpectedId = FGuid::NewGuid();
        Marks.Reset();
        Actions->BeginCastMotion(ExpectedId, FGameplayTag::RequestGameplayTag(FName(Skill)), ELxCharacterMotionType::Attack);
        Step(84);
        TestTrue(TEXT("武器技能按序收到同次挥击的开始和结束通知"),
            Marks.Contains(TEXT("近战开始")) && Marks.IndexOfByKey(FName(TEXT("近战结束"))) > Marks.IndexOfByKey(FName(TEXT("近战开始"))));
        Actions->EndCastMotion(ExpectedId);
    }
    ExpectedId = FGuid::NewGuid();
    Marks.Reset();
    Actions->BeginCastMotion(ExpectedId, FGameplayTag(), ELxCharacterMotionType::Defend);
    Step(34);
    TestTrue(TEXT("举盾播放到格挡保持标记"), Marks.Contains(TEXT("格挡保持")));
    Actions->EndCastMotion(ExpectedId);
    Animation->OnMotionNotify.Remove(Handle);
    FLxEffectPackage Hit;
    Hit.SourceContext.SourceActor = Dummy;
    Hit.DamageEffects.AddDefaulted_GetRef().DamageValue = 8.0f;
    FLxDamageReceiveResult Result;
    Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>()->ReceiveIncomingEffectPackage(Hit, Result, true);
    TestEqual(TEXT("普通承伤进入受击动作"), Animation->GetCurrentActionAnimationSignal().AnimationType, ELxCharacterMotionType::Hurt);
    Step(35);
    const FVector StationaryHurtFoot = BonePose(TEXT("foot_l")).GetLocation();
    Step(70);

    const FTransform BeforeHurtMove = Hero->GetActorTransform();
    Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>()->ReceiveIncomingEffectPackage(Hit, Result, true);
    const FGuid HurtId = Animation->GetCurrentActionAnimationSignal().CastId;
    Step(8);
    /** 每帧输入侧移，复现受击已经开始后再按住移动。 */
    auto StepWhileMoving = [&](int32 Frames)
    {
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            Behavior->HandleMoveInput(FVector2D(1.0, 0.0));
            Step(1, true);
        }
    };
    StepWhileMoving(27);
    TestEqual(TEXT("移动时同一次受击仍在继续"), Animation->GetCurrentActionAnimationSignal().CastId, HurtId);
    TestTrue(TEXT("受击未结束时腿部已经切回步态"),
        FVector::Dist2D(BeforeHurtMove.GetLocation(), Hero->GetActorLocation()) * 0.01 > 0.10
        && FVector::Dist(StationaryHurtFoot, BonePose(TEXT("foot_l")).GetLocation()) * 0.01 > 0.03);
    for (int32 Frame = 0; Frame < 85 && Animation->GetCurrentActionAnimationSignal().CastId == HurtId; ++Frame)
        StepWhileMoving(1);
    TestFalse(TEXT("受击动画正常结束"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());
    const FVector FootAtHurtEnd = BonePose(TEXT("foot_l")).GetLocation();
    StepWhileMoving(4);
    TestTrue(TEXT("退出受击后脚步继续推进"), FVector::Dist(FootAtHurtEnd, BonePose(TEXT("foot_l")).GetLocation()) * 0.01 > 0.01);
    Move->StopMovementImmediately();
    Hero->SetActorTransform(BeforeHurtMove, false, nullptr, ETeleportType::TeleportPhysics);
    Behavior->RefreshBaseBehaviorState();

    auto* Equipment = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    const FGameplayTag BowTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.猎弓"));
    const FLxItemQuote ArrowQuote(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢")), 1);
    auto* Bow = Cast<ULxEquipment>(ULxItemBase::CreateItemObject(Hero, FLxItemQuote(BowTag, 1)));
    if (!TestNotNull(TEXT("加载猎弓"), Bow) || Equipment->GetEquipmentSlots().IsEmpty()) return false;
    ULxItemSlotData* WeaponSlot = Equipment->GetEquipmentSlots()[0];
    if (!TestTrue(TEXT("装备猎弓"), Equipment->SetEquipmentItem(WeaponSlot, Bow))) return false;
    auto* Bag = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!TestTrue(TEXT("箭矢放入背包"), Bag->AddItemList({FLxItemQuote(ArrowQuote.ItemIDTag, 2)}))) return false;
    auto* Bar = NewObject<ULxShortcutBarWidget>(World);
    auto* Grid = NewObject<ULxItemGridWidget>(Bar);
    Bar->UpdateUIComponents(Bag);
    Grid->UpdateUIComponents(Bag);
    if (!Bar->BindShortcutItemGridInput(Grid, ELxInputActionID::Shortcut1)) return false;
    auto* Save = Hero->FindComponentByClass<ULxCharacterSaveComponent>();
    if (!TestNotNull(TEXT("玩家快捷槽持有者"), Save)) return false;
    auto* Slot = Save->GetShortcutSlot(1);
    TArray<ULxItemSlotData*> BackpackSlots;
    Bag->GetAllBackpackItems(BackpackSlots);
    auto* Source = BackpackSlots.FindByPredicate([&](ULxItemSlotData* Entry)
    {
        return Entry && Entry->IsValid() && Entry->GetItem()->ItemIDTag() == ArrowQuote.ItemIDTag;
    });
    if (!Source || Slot->ItemEnterToThis(*Source) != ELxItemSlotDropResult::EnterSuccess) return false;
    if (!TestTrue(TEXT("快捷格已绑定背包箭矢"), Grid->GetCurrentItem() == (*Source)->GetItem())) return false;
    Bar->HandleInputValue(ELxInputActionID::Shortcut1, FLxInputValue(true));
    Bar->HandleInputValue(ELxInputActionID::ShortcutUse, FLxInputValue(true));
    Step(80);
    TestEqual(TEXT("长按达到满弦"), Actions->GetBowDraw(), 1.00f);
    FVector Nock;
    if (!TestTrue(TEXT("弓梢插槽有效并可计算搭箭点"), Actions->GetBowNock(Nock))) return false;
    const auto* ArrowTemplate = CastChecked<UStaticMeshComponent>(GetDefault<ALxManagedArrow>()->GetRootComponent());
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Hero);
    UStaticMeshComponent* HeldArrow = nullptr;
    for (auto* Mesh : Meshes)
        if (Mesh->GetStaticMesh() == ArrowTemplate->GetStaticMesh() && Mesh->IsVisible()) HeldArrow = Mesh;
    if (!TestNotNull(TEXT("满弦显示羽箭"), HeldArrow)) return false;
    const FVector Tail(HeldArrow->GetStaticMesh()->GetBoundingBox().Min.X, 0.00, 0.00);
    TestTrue(TEXT("箭尾贴合弦上搭箭点"), HeldArrow->GetComponentTransform().TransformPosition(Tail).Equals(Nock, 0.10));
    const auto* BowDefinition = Bow->EquipmentInformation().VisualDefinition.LoadSynchronous();
    const FVector Rest = Actions->GetSlotMesh(0)->GetComponentTransform().TransformPosition(BowDefinition->BowRestMeters * 100.00);
    const FVector Tip = HeldArrow->GetComponentTransform().TransformPosition(FVector(HeldArrow->GetStaticMesh()->GetBoundingBox().Max.X, 0.00, 0.00));
    TestTrue(TEXT("满弦时箭杆经过弓身承箭点"), FMath::PointDistToSegment(Rest, Nock, Tip) < 0.10);
    Bar->CancelShortcutUse();
    TestFalse(TEXT("取消拉弦未发射"), bool(TActorIterator<ALxManagedArrow>(World)));
    Bar->HandleInputValue(ELxInputActionID::ShortcutUse, FLxInputValue(true));
    Step(10);
    TestTrue(TEXT("短按得到部分拉弦"), Actions->GetBowDraw() > 0.00f && Actions->GetBowDraw() < 1.00f);
    Bar->HandleInputValue(ELxInputActionID::ShortcutUse, FLxInputValue(false));
    TestTrue(TEXT("松开发射实体箭"), bool(TActorIterator<ALxManagedArrow>(World)));
    TestTrue(TEXT("射出后快捷格和背包同步剩余一支箭"), Grid->GetCurrentItem() && Grid->GetCurrentItem() == (*Source)->GetItem() && Grid->GetCurrentItem()->ItemCount() == 1);
    TestTrue(TEXT("扣除最后一支箭"), Bag->RemoveItemList({ArrowQuote}));
    TestTrue(TEXT("用尽后快捷格清空"), !Slot->GetItem() && !Grid->ItemIsVaild());
    TestFalse(TEXT("用尽后不能再次扣除"), Bag->RemoveItemList({ArrowQuote}));
    Step(100, true);
    Actions->SetMagicArrowHeld(true);
    Step(20);
    TestTrue(TEXT("魔力箭搭弦时使用专用材质"), HeldArrow->IsVisible() && HeldArrow->GetMaterial(0) != ArrowTemplate->GetMaterial(0));
    Actions->SetMagicArrowHeld(false);
    TestTrue(TEXT("无实体弹药可释放魔力箭"), bool(TActorIterator<ALxManagedArrow>(World)));
    Step(120, true);
    TestFalse(TEXT("射击收势后动作通道已释放"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());
    const FGameplayTag HammerTag = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.战锤.雷鸣战锤"));
    auto* Hammer = Cast<ULxEquipment>(ULxItemBase::CreateItemObject(Hero, FLxItemQuote(HammerTag, 1)));
    if (!TestNotNull(TEXT("加载雷鸣战锤"), Hammer) || !TestNotNull(TEXT("角色装备模块"), Equipment)) return false;
    const auto& Slots = Equipment->GetEquipmentSlots();
    if (!TestTrue(TEXT("装上雷鸣战锤"), !Slots.IsEmpty() && Equipment->SetEquipmentItem(Slots[0], Hammer))) return false;
    Step(260, true);
    auto* HammerVisual = Actions->GetSlotMesh(0);
    if (!TestNotNull(TEXT("战锤外观"), HammerVisual)) return false;
    const FName StowedSocket = HammerVisual->GetAttachSocketName();
    TestEqual(TEXT("脱战时战锤挂在背部"), StowedSocket, FName(TEXT("spine_03")));
    const auto WeaponAttacks = Hammer->GetBasicAttackSkills();
    if (!TestTrue(TEXT("雷鸣战锤有两段普攻"), WeaponAttacks.Num() == 2)) return false;
    if (!TestTrue(TEXT("持械状态可以起跳"), JumpUntilDescending())) return false;
    TestTrue(TEXT("空中长按武器普攻"), Actions->BeginBasicAttack());
    TestTrue(TEXT("武器起招时进入战斗架势"), Behavior->IsCombatStanceActive());
    TestTrue(TEXT("战锤出鞘时沿用原模型并切换挂点"),
        Actions->GetSlotMesh(0) == HammerVisual && HammerVisual->GetAttachSocketName() != StowedSocket);
    const auto FirstSwing = Animation->GetCurrentActionAnimationSignal();
    TestTrue(TEXT("空中武器首招开始播放"), FirstSwing.CastId.IsValid());
    TestEqual(TEXT("武器先播放第一招"), FirstSwing.SkillId, WeaponAttacks[0]);
    for (int32 Frame = 0; Frame < 85 && Move->IsFalling(); ++Frame) Step(1, true);
    TestTrue(TEXT("持械攻击期间正常落地"), Move->IsMovingOnGround());
    TestEqual(TEXT("落地不会重新播放首招"), Animation->GetCurrentActionAnimationSignal().CastId, FirstSwing.CastId);
    for (int32 Frame = 0; Frame < 120; ++Frame)
    {
        const auto& Signal = Animation->GetCurrentActionAnimationSignal();
        if (Signal.CastId.IsValid() && Signal.CastId != FirstSwing.CastId) break;
        Step(1);
    }
    const auto SecondSwing = Animation->GetCurrentActionAnimationSignal();
    TestTrue(TEXT("武器普攻能自动续招"), SecondSwing.CastId.IsValid() && SecondSwing.CastId != FirstSwing.CastId);
    TestEqual(TEXT("武器接着播放第二招"), SecondSwing.SkillId, WeaponAttacks[1]);
    Actions->EndBasicAttack();
    TestEqual(TEXT("松开武器普攻保留当前招"), Animation->GetCurrentActionAnimationSignal().CastId, SecondSwing.CastId);
    Step(120);
    TestFalse(TEXT("松开武器普攻后停止"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());
    Step(285, true);
    TestEqual(TEXT("退出战斗后战锤重新背挂"), HammerVisual->GetAttachSocketName(), StowedSocket);

    /** 利用正式物品配置替换主手和副手，核对各攻击方式共用的挂点切换。 */
    auto Equip = [Hero, Equipment, &Slots](int32 Index, const TCHAR* Tag)
    {
        auto* Item = ULxItemBase::CreateItemObject(Hero, FLxItemQuote(FGameplayTag::RequestGameplayTag(FName(Tag)), 1));
        return Item && Slots.IsValidIndex(Index) && Equipment->SetEquipmentItem(Slots[Index], Item);
    };
    if (!TestTrue(TEXT("装备蓝晶法杖"), Equip(0, TEXT("物品.装备.武器.法杖.单手法杖.蓝晶法杖")))) return false;
    auto* Staff = Actions->GetSlotMesh(0);
    auto* PlayerHero = Cast<ALxPlayerCharacter>(Hero);
    auto* Aim = PlayerHero ? FLxCharacterTestAccess::Aim(PlayerHero) : nullptr;
    if (!TestNotNull(TEXT("法杖实体模型"), Staff) || !TestNotNull(TEXT("玩家瞄准模块"), Aim)) return false;
    TestEqual(TEXT("脱战时法杖背挂"), Staff->GetAttachSocketName(), StowedSocket);
    Aim->SetAiming(true);
    TestFalse(TEXT("非本地玩家无法开启瞄准镜头"), Aim->IsAiming());
    const auto FireId = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.投射物.火球术"));
            Actions->AddSkillItemsByTagID({FireId});
            auto* Fireball = Actions->FindSkillItemByTagID(FireId);
    if (!TestNotNull(TEXT("火球术技能物品"), Fireball)) return false;
    auto* Casting = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    const float NormalArm = PlayerHero->GetCameraBoom()->TargetArmLength;
    if (!TestTrue(TEXT("按住远程火球术"), Casting->StartHeldSkillItem(Fireball, Aim->MakeAimSkillCastContext(Fireball)))) return false;
    Aim->TickModule(0.03f);
    TestTrue(TEXT("远程技能进入战斗架势并使用法杖释放点"),
        Behavior->IsCombatStanceActive() && Staff->GetAttachSocketName() != StowedSocket
        && Actions->GetWeaponReleasePoint() && Hero->GetSkillReleaseAnchorPoint() == Actions->GetWeaponReleasePoint());
    Casting->StopHeldSkillCast(true);
    Step(285, true);
    TestEqual(TEXT("脱战时法杖重新背挂"), Staff->GetAttachSocketName(), StowedSocket);

    if (!TestTrue(TEXT("装备单手剑"), Equip(0, TEXT("物品.装备.武器.剑.单手剑.村里最好的剑")))) return false;
    auto* Sword = Actions->GetSlotMesh(0);
    if (!TestNotNull(TEXT("单手剑模型"), Sword)) return false;

    auto* ViewController = World->SpawnActor<APlayerController>();
    if (!TestNotNull(TEXT("玩家视角控制器"), ViewController)) return false;
    // 独立测试世界没有本地玩家初始化流程，显式标记测试控制器。
    ViewController->SetAsLocalPlayerController();
    ViewController->Possess(Hero);
    const auto* HudClass = LoadClass<ULxUIManager>(nullptr,
        TEXT("/Game/项目内容/UI/角色UI界面/分层布局/UI总布局.UI总布局_C"));
    if (!TestNotNull(TEXT("正式 HUD 总布局"), HudClass)) return false;
    auto* Hud = NewObject<ULxUIManager>(World, HudClass);
    Hud->Initialize();
    const auto HudSlate = Hud->TakeWidget();
    Hud->UpdateUIComponents(Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>());
    auto* HudLayer = Cast<UUserWidget>(Hud->GetWidgetFromName(TEXT("HUD布局")));
    auto* Reticle = HudLayer ? HudLayer->GetWidgetFromName(TEXT("瞄准界面")) : nullptr;
    if (!TestNotNull(TEXT("正式 HUD 的瞄准界面"), Reticle)) return false;
    TestEqual(TEXT("正常视角隐藏准星"), Reticle->GetVisibility(), ESlateVisibility::Collapsed);

    ViewController->SetControlRotation(FRotator(0.00, 50.00, 0.00));
    Step(1, true);
    TestFalse(TEXT("空闲转动相机时角色不跟随"), FMath::Abs(FMath::FindDeltaAngleDegrees(Hero->GetActorRotation().Yaw, 50.00)) < 1.00);
    TestTrue(TEXT("持剑按下普攻"), Actions->BeginBasicAttack());
    Actions->EndBasicAttack();
    TestTrue(TEXT("近战起招即面向准星"), FMath::Abs(FMath::FindDeltaAngleDegrees(Hero->GetActorRotation().Yaw, 50.00)) < 1.00);
    ViewController->SetControlRotation(FRotator(0.00, 110.00, 0.00));
    Step(1, true);
    Aim->TickModule(0.02f);
    TestTrue(TEXT("近战中持续跟随准星且不显示瞄准界面"), FMath::Abs(FMath::FindDeltaAngleDegrees(Hero->GetActorRotation().Yaw, 110.00)) < 1.00
        && !Aim->IsAiming() && Reticle->GetVisibility() == ESlateVisibility::Collapsed);
    Step(100, true);
    ViewController->SetControlRotation(FRotator(0.00, 160.00, 0.00));
    Step(2, true);
    TestTrue(TEXT("攻击结束后保留最后出招朝向"), FMath::Abs(FMath::FindDeltaAngleDegrees(Hero->GetActorRotation().Yaw, 110.00)) < 1.00);

    const auto* AimInput = LxInputActionConfig::GetInputActionInfo(ELxInputActionID::Aim);
    const auto* AttackInput = LxInputActionConfig::GetInputActionInfo(ELxInputActionID::ShortcutUse);
    TestTrue(TEXT("瞄准和快捷栏使用分别默认绑定鼠标右键与左键"),
        AimInput && AimInput->DefaultKey == EKeys::RightMouseButton && AimInput->InteractionType == ELxInputInteractionType::PressAndRelease
        && AttackInput && AttackInput->DefaultKey == EKeys::LeftMouseButton && AttackInput->InteractionType == ELxInputInteractionType::PressAndRelease);

    const auto NormalCast = Aim->MakeAimSkillCastContext(Fireball);
    TestTrue(TEXT("普通视角取镜头落点并从释放点朝落点发射"),
        NormalCast.bHasAimLocation && NormalCast.bHasAimDirection
        && NormalCast.AimDirection.Equals((NormalCast.AimLocation - Aim->GetSkillReleasePoint()).GetSafeNormal(), 0.0001));
    if (!TestTrue(TEXT("普通视角能施放远程技能"), Casting->StartHeldSkillItem(Fireball, NormalCast))) return false;
    Aim->TickModule(0.03f);
    TestFalse(TEXT("远程施法不会自动开启瞄准"), Aim->IsAiming());
    TestEqual(TEXT("普通视角施放时隐藏准星"), Reticle->GetVisibility(), ESlateVisibility::Collapsed);
    Casting->StopHeldSkillCast(true);

    const auto BeforeAimCast = Aim->MakeAimSkillCastContext(Fireball);
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(true));
    TestTrue(TEXT("右键按下即可瞄准"), Aim->IsAiming());
    TestEqual(TEXT("右键按下显示正式 HUD 准星"), Reticle->GetVisibility(), ESlateVisibility::HitTestInvisible);
    const auto AimedCast = Aim->MakeAimSkillCastContext(Fireball);
    TestTrue(TEXT("相机位置一致时两种状态得到相同的落点和方向"),
        AimedCast.bHasAimLocation && AimedCast.bHasAimDirection
        && AimedCast.AimLocation.Equals(BeforeAimCast.AimLocation, 0.1)
        && AimedCast.AimDirection.Equals(BeforeAimCast.AimDirection, 0.0001));
    Aim->TickModule(0.03f);
    TestTrue(TEXT("右键按住时拉近镜头"), PlayerHero->GetCameraBoom()->TargetArmLength < NormalArm);
    if (!TestTrue(TEXT("瞄准视角能施放远程技能"), Casting->StartHeldSkillItem(Fireball, AimedCast))) return false;
    Casting->StopHeldSkillCast(true);
    TestTrue(TEXT("施法结束后右键仍按住时继续瞄准"), Aim->IsAiming());
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(false));
    Aim->TickModule(0.10f);
    TestTrue(TEXT("右键松开恢复普通镜头"), !Aim->IsAiming()
        && FMath::IsNearlyEqual(PlayerHero->GetCameraBoom()->TargetArmLength, NormalArm, 1.0f));
    TestEqual(TEXT("右键松开隐藏准星"), Reticle->GetVisibility(), ESlateVisibility::Collapsed);

    Step(285, true);
    if (!TestTrue(TEXT("装备铁圆盾"), Equip(1, TEXT("物品.装备.副手.盾牌.铁圆盾")))) return false;
    auto* Shield = Actions->GetSlotMesh(1);
    if (!TestNotNull(TEXT("盾牌模型"), Shield)) return false;
    TestTrue(TEXT("脱战时剑盾均收起"), Sword->GetAttachSocketName() == StowedSocket && Shield->GetAttachSocketName() == StowedSocket);
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(true));
    TestTrue(TEXT("持盾按右键优先格挡并切换手部挂点"), !Aim->IsAiming()
        && Animation->GetCurrentActionAnimationSignal().AnimationType == ELxCharacterMotionType::Defend
        && Sword->GetAttachSocketName() != StowedSocket && Shield->GetAttachSocketName() != StowedSocket);
    TestEqual(TEXT("格挡时准星保持隐藏"), Reticle->GetVisibility(), ESlateVisibility::Collapsed);
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(false));
    Step(50);
    TestFalse(TEXT("持盾松开右键结束格挡"), Animation->GetCurrentActionAnimationSignal().CastId.IsValid());
    if (!Equip(0, TEXT("物品.装备.猎弓"))) return false;
    const float BowWalkSpeed = Move->MaxWalkSpeed;
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(true));
    TestTrue(TEXT("持弓右键仅瞄准并半速移动"), Aim->IsAiming() && !Actions->IsDrawingBow()
        && FMath::IsNearlyEqual(Move->MaxWalkSpeed, BowWalkSpeed * 0.50f));
    Actions->BeginBasicAttack();
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(false));
    ViewController->SetControlRotation(FRotator(0.00, 75.00, 0.00));
    Step(2, true);
    TestTrue(TEXT("松开瞄准后仍蓄力、半速且面向视角"), !Aim->IsAiming() && Actions->IsDrawingBow()
        && FMath::IsNearlyEqual(Move->MaxWalkSpeed, BowWalkSpeed * 0.50f)
        && FMath::Abs(FMath::FindDeltaAngleDegrees(Hero->GetActorRotation().Yaw, 75.00)) < 1.00);
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(true));
    Actions->EndBasicAttack();
    TestTrue(TEXT("松开弓弦后独立保持瞄准和半速"), !Actions->IsDrawingBow() && Aim->IsAiming()
        && FMath::IsNearlyEqual(Move->MaxWalkSpeed, BowWalkSpeed * 0.50f));
    Aim->HandleInputValue(ELxInputActionID::Aim, FLxInputValue(false));
    TestTrue(TEXT("双键松开恢复移速"), FMath::IsNearlyEqual(Move->MaxWalkSpeed, BowWalkSpeed));
    return true;
}
#endif
