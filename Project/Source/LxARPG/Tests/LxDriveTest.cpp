#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Misc/ScopeExit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/Model/AI/DataType/LxInstantCombatTree.h"
#include "LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxSource/Model/Companion/Logic/LxDriverSeatComponent.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"

/** 用实际交互探测、角色运动和 NPC 行为树验证骑乘与驾驶。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxDriveTest, "BraveContinent.Companion.Drive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 在独立世界中验证进出驾驶位、输入转发和目标销毁后的恢复。 */
bool FLxDriveTest::RunTest(const FString& Parameters)
{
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
    const double Meter = 100.00;
    auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.00, 0.00, -0.50) * Meter, FRotator::ZeroRotator);
    auto* Mesh = Floor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Floor->SetActorScale3D(FVector(20.00, 20.00, 1.00));

    auto* Rider = World->SpawnActor<ALxPlayerCharacter>(FVector(-5.00, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    auto* Mount = World->SpawnActor<ALxAICharacter>(FVector(0.00, 0.00, 1.05) * Meter, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("玩家"), Rider) || !TestNotNull(TEXT("坐骑"), Mount)) return false;
    auto* Controller = World->SpawnActor<APlayerController>();
    Controller->SetAsLocalPlayerController();
    Controller->Possess(Rider);
    auto* Seat = NewObject<ULxDriverSeatComponent>(Mount);
    Mount->AddInstanceComponent(Seat);
    Seat->SetupAttachment(Mount->GetRootComponent());
    Seat->SetRelativeLocation(FVector::UpVector * (1.00 * Meter));
    Seat->RegisterComponent();
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    auto* AI = Cast<ALxAIController>(Mount->GetController());
    if (!TestNotNull(TEXT("坐骑控制器"), AI)
        || !TestTrue(TEXT("设置 NPC 行为树"), Mount->SetCharacterBehaviorTree(NewObject<ULxNpcBehaviorTree>(Mount)))) return false;

    // 一个编辑器帧内手动按输入、驾驶和运动的顺序推进组件。
    const auto Step = [](UActorComponent* Component)
    {
        Component->TickComponent(0.02f, LEVELTICK_All, &Component->PrimaryComponentTick);
    };
    auto* Move = Rider->GetCharacterMovement();
    auto* Companion = Rider->GetCompanionComponent();
    auto* Interaction = FLxCharacterTestAccess::Interaction(Rider);
    auto* Behavior = Rider->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    for (int32 Frame = 0; Frame < 20; ++Frame)
    {
        Step(Move);
        Step(Mount->GetCharacterMovement());
    }
    TestFalse(TEXT("超出范围不能上车"), Companion->RequestDrive(Seat));
    Rider->SetActorLocation(Mount->GetActorLocation() - FVector::ForwardVector * (1.50 * Meter));
    Step(Rider->InteractionProbe);
    Interaction->SelectEntranceOptionByIndex(0);
    if (!TestTrue(TEXT("从附近交互入口骑乘"), Companion->IsDriving())) return false;
    TestTrue(TEXT("坐骑暂停行为树"), AI->IsBehaviorPaused());
    Behavior->HandleJumpInput(true);
    TestTrue(TEXT("骑手不能自行移动和跳跃"), Move->MovementMode == MOVE_None && !Rider->CanJump());
    const FVector Start = Mount->GetActorLocation();
    for (int32 Frame = 0; Frame < 15; ++Frame)
    {
        Behavior->HandleMoveInput(FVector2D(0.00, 1.00));
        Step(Companion);
        Step(Mount->GetCharacterMovement());
    }
    TestTrue(TEXT("前进输入驱动坐骑"), Mount->GetActorLocation().X - Start.X > 0.10 * Meter);
    TestTrue(TEXT("移动后骑手仍与座位对齐"), Rider->GetActorLocation().Equals(Seat->GetComponentLocation(), 0.01 * Meter)
        && Rider->GetActorRotation().Equals(Seat->GetComponentRotation(), 0.01));
    Step(Rider->InteractionProbe);
    Interaction->SelectEntranceOptionByIndex(0);
    if (!TestFalse(TEXT("使用交互入口结束骑乘"), Companion->IsDriving())) return false;
    TestFalse(TEXT("坐骑恢复行为树"), AI->IsBehaviorPaused());
    for (int32 Frame = 0; Frame < 15; ++Frame) Step(Move);
    TestTrue(TEXT("玩家恢复移动和跳跃"), Move->IsMovingOnGround() && Rider->CanJump());

    // 普通可移动物体不需要 AI 控制器或角色运动组件。
    const FVector Parked(5.00 * Meter, 0.00, 0.60 * Meter);
    auto* Vehicle = World->SpawnActor<AStaticMeshActor>(Parked, FRotator::ZeroRotator);
    Vehicle->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Vehicle->GetStaticMeshComponent()->SetStaticMesh(Mesh->GetStaticMesh());
    auto* Cab = NewObject<ULxDriverSeatComponent>(Vehicle);
    Vehicle->AddInstanceComponent(Cab);
    Cab->SetupAttachment(Vehicle->GetRootComponent());
    Cab->SetRelativeLocation(FVector::UpVector * Meter);
    Cab->bAnimal = false;
    Cab->RegisterComponent();
    Rider->SetActorLocation(FVector(Parked.X, 1.50 * Meter, Rider->GetActorLocation().Z));
    if (!TestTrue(TEXT("可从坐骑换到普通载具"), Companion->RequestDrive(Cab))) return false;
    Behavior->HandleMoveInput(FVector2D(1.00, 0.00));
    Behavior->HandleMoveInput(FVector2D(0.00, 1.00));
    Step(Companion);
    TestTrue(TEXT("载具同时转向和前进"), Vehicle->GetActorRotation().Yaw > 0.00 && Vehicle->GetActorLocation().X > Parked.X);
    const FVector Stopped = Vehicle->GetActorLocation();
    Step(Companion);
    TestTrue(TEXT("松开方向键停止移动"), Vehicle->GetActorLocation().Equals(Stopped));
    Vehicle->Destroy();
    TestTrue(TEXT("目标销毁后玩家脱离座位并恢复碰撞"), !Companion->IsDriving()
        && !Rider->GetAttachParentActor() && Rider->GetActorEnableCollision());
    return true;
}
#endif
