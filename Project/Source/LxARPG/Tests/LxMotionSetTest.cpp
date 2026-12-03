#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "LxSource/Model/Tags/LxGameplayTags.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"

/** 用正式橙色角色与未配置动画蓝图的同骨架角色验证共享动作集。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionSetTest, "BraveContinent.Animation.HumanoidMotionSet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionSetTest::RunTest(const FString& Parameters)
{
	auto* Class = LoadClass<ALxBaseCharacter>(nullptr, TEXT("/Game/项目内容/功能资产/角色资产/玩家角色资产/通用人形/人形冒险者.人形冒险者_C"));
	if (!TestNotNull(TEXT("正式人形角色"), Class)) return false;
	const auto* Defaults = Class->GetDefaultObject<ALxBaseCharacter>();
	const auto* Set = Defaults->MotionSet.Get();
	if (!TestNotNull(TEXT("橙色角色已指定动作集"), Set)) return false;

	const auto PhysicsWorld = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
		.CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
	auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &PhysicsWorld);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	World->InitializeActorsForPlay(FURL());
	auto* Hero = World->SpawnActor<ALxBaseCharacter>(Class, FVector(0, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("实例化橙色人形"), Hero)) return false;
	Hero->InitialCharacterInformation();
	auto* Reuse = World->SpawnActor<ALxBaseCharacter>(FVector(500, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("实例化第二个角色"), Reuse)) return false;
	Reuse->GetMesh()->SetSkeletalMesh(Defaults->GetMesh()->GetSkeletalMeshAsset());
	Reuse->GetMesh()->SetAnimInstanceClass(nullptr);
	Reuse->MotionSet = Defaults->MotionSet;
	Reuse->InitialCharacterInformation();
	TestTrue(TEXT("第二个角色由动作集安装共享动画实例"), Reuse->GetMesh()->GetAnimInstance() && Reuse->GetMesh()->GetAnimInstance()->IsA(Set->SharedGraph));
	auto* Mesh = Hero->GetMesh();
	auto* Instance = Cast<ULxAnimInstanceBase>(Mesh->GetAnimInstance());
	if (!TestNotNull(TEXT("人形动画实例"), Instance)) return false;
	auto* Move = Hero->GetCharacterMovement();
	auto* Behavior = Hero->GetCharacterBehaviorControlComponent();
	Move->SetMovementMode(MOVE_Walking);
	Move->Velocity = FVector(198, 0, 0);
	Behavior->RefreshBaseBehaviorState();
	TestEqual(TEXT("步行速率按原速换算"), Instance->CurrentBaseAnimationPlayRate, 1.20f, 0.01f);
	Move->Velocity = FVector(700, 0, 0);
	Behavior->RefreshBaseBehaviorState();
	TestTrue(TEXT("实际高速选择冲刺"), Instance->BaseMotionType == ELxCharacterMotionType::Run);
	TestEqual(TEXT("冲刺原速"), Instance->CurrentBaseAnimationPlayRate, 1.00f, 0.01f);
	Move->Velocity = FVector::ZeroVector;
	Behavior->RefreshBaseBehaviorState();
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	/** 驱动引擎的真实动画更新与骨骼求值。 */
	auto Pose = [Mesh](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Mesh->TickAnimation(1.0f / 60.0f, false);
			Mesh->RefreshBoneTransforms();
		}
	};
	Pose(8);
	const auto Calf = Mesh->GetSocketTransform(TEXT("calf_l"), RTS_ParentBoneSpace).GetRotation();
	Hero->SetActorRotation(FRotator(0, 90, 0));
	Pose(11);
	TestTrue(TEXT("转身动作改变腿部局部姿势"), Calf.AngularDistance(Mesh->GetSocketTransform(TEXT("calf_l"), RTS_ParentBoneSpace).GetRotation()) > FMath::DegreesToRadians(3.0));
	Pose(60);
	auto* Controller = World->SpawnActor<AAIController>();
	Controller->Possess(Hero);
	Controller->SetControlRotation(FRotator(45, 90, 0));
	const auto Chest = Mesh->GetSocketTransform(TEXT("spine_03"), RTS_ParentBoneSpace).GetRotation();
	Behavior->AddBehaviorState(LxTag_CharacterState_Combat_Aiming);
	Pose(45);
	TestTrue(TEXT("瞄准高处改变胸椎局部姿势"), Chest.AngularDistance(Mesh->GetSocketTransform(TEXT("spine_03"), RTS_ParentBoneSpace).GetRotation()) > FMath::DegreesToRadians(4.0));

	auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
	Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetActorScale3D(FVector(15, 15, 1));
	Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	const auto OriginalTransform = Mesh->GetRelativeTransform();
	const auto OriginalCollision = Hero->GetCapsuleComponent()->GetCollisionEnabled();
	FLxEffectPackage Hit;
	Hit.SourceContext.SourceActor = Reuse;
	Hit.TargetActor = Hero;
	auto& Damage = Hit.DamageEffects.AddDefaulted_GetRef();
	Damage.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
	Damage.DamageValue = 100000.0f;
	Hit.Impact.Bone = Set->PelvisBone;
	Hit.Impact.Direction = FVector::RightVector;
	Move->Velocity = FVector(80, 0, 0);
	FLxDamageReceiveResult Result;
	Hero->GetCharacterEffectProcessComponent()->ReceiveIncomingEffectPackage(Hit, Result, true);
	TestFalse(TEXT("致命效果进入死亡流程"), Hero->GetCharacterAttributeComponent()->IsCharacterAlive());
	TestTrue(TEXT("骨盆交给物理"), Mesh->IsSimulatingPhysics(Set->PelvisBone));
	const float StartHeight = Mesh->GetSocketLocation(Set->PelvisBone).Z;
	/** 独立世界没有编辑器帧循环，逐步推进并等待自己的 Chaos 场景。 */
	auto PhysicsStep = [World]()
	{
		World->SetupPhysicsTickFunctions(1.0f / 60.0f);
		World->StartPhysicsSim();
		World->GetPhysicsScene()->WaitPhysScenes();
		World->FinishPhysicsSim();
	};
	PhysicsStep();
	const FVector Velocity = Mesh->GetPhysicsLinearVelocity(Set->PelvisBone);
	TestTrue(TEXT("保留前进惯性且受到侧向冲量"), Velocity.X > 40 && Velocity.Y > 20);
	for (int32 Frame = 0; Frame < 60; ++Frame) PhysicsStep();
	const float FloorHeight = Mesh->GetCenterOfMass(Set->PelvisBone).Z;
	AddInfo(FString::Printf(TEXT("骨盆从 %.2f 米落到 %.2f 米"), StartHeight * 0.01f, FloorHeight * 0.01f));
	TestTrue(TEXT("布娃娃倒在地面上"), FloorHeight < StartHeight - 10.0f && FloorHeight > -5.0f);
	Hero->GetCharacterAttributeComponent()->SetCharacterAlive();
	TestFalse(TEXT("复活交还动画控制"), Mesh->IsSimulatingPhysics(Set->PelvisBone));
	TestTrue(TEXT("复活恢复网格和胶囊"), Mesh->GetRelativeTransform().Equals(OriginalTransform) &&
		Hero->GetCapsuleComponent()->GetCollisionEnabled() == OriginalCollision);
	return true;
}
#endif
