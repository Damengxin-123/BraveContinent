#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 不挂项目旧运动、行为和动画组件，直接在原生角色上验证运动和信号。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentMovementTest, "BraveContinent.Character.IndependentMovement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentMovementTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("临时运动世界"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Actor = World->SpawnActor<ACharacter>();
	if (!TestNotNull(TEXT("原生角色"), Actor)) return false;
	auto* Move = Actor->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Walking);
	const float OriginalSpeed = Move->MaxWalkSpeed;
	auto* T = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
	auto* Manager = NewObject<ULxCharacterMovementManagementComponent>(Actor);
	auto* Control = NewObject<ULxCharacterMovementControlComponent>(Actor);
	T->RegisterComponent();
	Manager->RegisterComponent();
	Manager->BaseComponentInitialize();
	TestFalse(TEXT("仅动画宿主不隐式挂载移动控制"), T->HasFeature(ELxCharacterFeature::MovementControl));
	TestFalse(TEXT("仅表现组件不能控制飞行"), T->TryStartFlight({}, Actor));
	Control->RegisterComponent();
	Control->BaseComponentInitialize();
	TestTrue(TEXT("移动控制独立注册"), T->HasFeature(ELxCharacterFeature::MovementControl));
	TestTrue(TEXT("无属性数据时也能使用默认移动速度"), Move->MaxWalkSpeed > 0.00f);
	Data->RegisterComponent();
	Data->BaseComponentInitialize();
	TestTrue(TEXT("注册独立运动功能"), T->HasFeature(ELxCharacterFeature::MovementManagement));
	TestEqual(TEXT("导航半径按米读取"), T->GetRuntimeNavigationAgentRadius(),
		FMath::RoundToFloat(Actor->GetCapsuleComponent()->GetScaledCapsuleRadius()) * 0.01f);
	FLxAIMovementConfig Speeds;
	Speeds.LowSpeedMultiplier = 0.50f;
	Speeds.MediumSpeedMultiplier = 1.00f;
	Speeds.HighSpeedMultiplier = 1.50f;
	TestTrue(TEXT("配置三档移动速度"), T->SetMovementConfig(Speeds));
	const float Walk = Move->MaxWalkSpeed;
	TestTrue(TEXT("应用基础移动速度"), Walk > 0.00f);
	T->SetSprintRequested(true);
	TestTrue(TEXT("冲刺使用中速档"), T->IsSprintRequested() && FMath::IsNearlyEqual(Move->MaxWalkSpeed, Walk * 2.00f));
	T->SetSprintRequested(false);
	T->SetBehaviorMotion(ELxCharacterMotionType::Run);
	TestEqual(TEXT("行为树高速运动覆盖"), Move->MaxWalkSpeed, Walk * 3.00f);
	T->SetBehaviorMotion(ELxCharacterMotionType::None);
	Move->Velocity = FVector(150.00, 0.00, 0.00);
	T->RefreshBaseBehaviorState();
	TestTrue(TEXT("运动状态可由角色状态接口读取"), T->HasStateTag(LxTag_CharacterState_Movement_Moving));
	TestEqual(TEXT("基础运动速度使用米每秒"), T->GetCurrentBaseMotionSignal().MotionSpeed, 1.50f);
	TestTrue(TEXT("基础动画跟随运动"), T->GetCurrentBaseAnimationSignal().AnimationType == ELxCharacterMotionType::Move);
	const auto Aim = LxTag_CharacterState_Combat_Aiming.GetTag();
	T->AddBehaviorState(Aim);
	T->AddBehaviorState(Aim);
	T->RemoveBehaviorState(Aim);
	TestTrue(TEXT("保留其他来源的瞄准状态"), T->HasBehaviorState(Aim) && T->GetCurrentBehaviorStateTags().HasTagExact(Aim));
	T->RemoveBehaviorState(Aim);
	TestFalse(TEXT("移除最后一次瞄准请求"), T->HasBehaviorState(Aim));
	T->AddMoveRotationLock();
	TestFalse(TEXT("转向锁生效"), T->CanRotateByMoveInput());
	T->RemoveMoveRotationLock();
	T->AddFacingControlRequest();
	T->SetDesiredFacingDirection(FVector::RightVector);
	Control->TickComponent(0.10f, LEVELTICK_All, &Control->PrimaryComponentTick);
	TestTrue(TEXT("角色朝期望方向转动"), Actor->GetActorForwardVector().Y > 0.00);
	T->RemoveFacingControlRequest(0.00f);
	TestTrue(TEXT("释放朝向控制"), T->CanRotateByMoveInput());
	FLxCharacterMotionSignal Action;
	Action.MotionType = ELxCharacterMotionType::Attack;
	Action.CastId = FGuid::NewGuid();
	Action.MotionSpeed = 1.20f;
	T->SendActionAnimationMotionSignal(Action);
	T->SetSkillActionPoseHeld(true);
	const auto Anim = T->GetCurrentActionAnimationSignal();
	TestTrue(TEXT("攻击姿势保持且动作身份一致"), Anim.CastId == Action.CastId && Anim.bHoldPose && Anim.PlayRate == 1.20f);
	TestTrue(TEXT("攻击限速与架势"), T->IsCombatStanceActive() && Move->MaxWalkSpeed < Walk);
	T->SendActionAnimationMotionSignal(FLxCharacterMotionSignal());
	TestEqual(TEXT("动作结束恢复原速度"), Move->MaxWalkSpeed, Walk);
	const auto PreviousFly = Move->MaxFlySpeed;
	const auto PreviousAcceleration = Move->MaxAcceleration;
	FLxCharacterFlightConfig Flight;
	Flight.Speed = 7.25f;
	TestTrue(TEXT("飞行激活"), T->TryStartFlight(Flight, Data) && T->IsFlying() && T->IsFlightOwnedBy(Data));
	TestEqual(TEXT("飞行速度换算为引擎单位"), Move->MaxFlySpeed, 725.00f);
	TestTrue(TEXT("飞行复用滞空动画"), T->GetCurrentBaseAnimationSignal().AnimationType == ELxCharacterMotionType::Airborne);
	T->StopFlight(Actor);
	TestTrue(TEXT("拒绝其他来源结束飞行"), T->IsFlying());
	T->StopFlight(Data);
	TestTrue(TEXT("恢复飞行前参数"), !T->IsFlying() && Move->MaxFlySpeed == PreviousFly && Move->MaxAcceleration == PreviousAcceleration);
	T->TryStartFlight(Flight, Data);
	T->SetCharacterDead();
	TestTrue(TEXT("死亡退出飞行并停止移动"), !T->IsFlying() && Move->MovementMode == MOVE_None);
	T->SetCharacterAlive();
	TestTrue(TEXT("复活解除移动限制"), Move->MovementMode != MOVE_None);
	Manager->UnregisterComponent();
	TestFalse(TEXT("注销运动功能"), T->HasFeature(ELxCharacterFeature::MovementManagement));
	TestFalse(TEXT("注销清理运动状态来源"), T->HasStateTag(LxTag_CharacterState_Movement));
	TestTrue(TEXT("卸载表现不影响物理控制"), T->HasFeature(ELxCharacterFeature::MovementControl));
	TestTrue(TEXT("没有动画组件时仍能飞行"), T->TryStartFlight(Flight, Actor));
	Control->UnregisterComponent();
	TestFalse(TEXT("注销移动控制功能"), T->HasFeature(ELxCharacterFeature::MovementControl));
	TestFalse(TEXT("卸载移动控制退出飞行"), Move->IsFlying());
	TestEqual(TEXT("注销恢复原始速度"), Move->MaxWalkSpeed, OriginalSpeed);
	Control->RegisterComponent();
	Control->BaseComponentInitialize();
	Manager->RegisterComponent();
	Manager->BaseComponentInitialize();
	TestTrue(TEXT("重新挂载运动功能恢复采样"), T->HasFeature(ELxCharacterFeature::MovementManagement)
		&& T->HasStateTag(LxTag_CharacterState_Movement));
	return true;
}
#endif
