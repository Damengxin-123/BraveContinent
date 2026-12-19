#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 验证多来源实例、独占压制、过期清理及动作身份。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionStatesTest, "BraveContinent.Motion.States",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionStatesTest::RunTest(const FString& Parameters)
{
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!World) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Actor = World->SpawnActor<ACharacter>();
	if (!Actor) return false;
	auto* T = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* M = NewObject<ULxCharacterMovementManagementComponent>(Actor);
	T->RegisterComponent();
	M->RegisterComponent();
	M->BaseComponentInitialize();
	auto* Move = Actor->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Walking);
	Move->Velocity = FVector(150.00, 0.00, 0.00);
	T->RefreshBaseBehaviorState();
	FLxMotionState Base;
	TestTrue(TEXT("无移动控制也可采样已有速度"), T->GetBaseMotionState(Base) && Base.Signal.MotionType == ELxCharacterMotionType::Move);
	const FGuid StepId = Base.Id;
	T->AddBehaviorState(LxTag_CharacterState_Combat_Aiming);
	FLxMotionStateRequest Attack;
	Attack.Motion = ELxCharacterMotionType::Attack;
	Attack.Source = TEXT("练习");
	FGuid First = T->RequestMotionState(Attack);
	TestTrue(TEXT("步态、瞄准和攻击并存"), First.IsValid() && T->HasMotionState(Base.Tag)
		&& T->HasMotionState(T->GetMotionTag(ELxCharacterMotionType::Aim))
		&& T->HasMotionState(T->GetMotionTag(Attack.Motion)));
	Move->Velocity = FVector(260.00, 0.00, 0.00);
	T->RefreshBaseBehaviorState();
	TestTrue(TEXT("只修改速度保持步态实例"), T->GetBaseMotionState(Base) && Base.Id == StepId);
	TestTrue(TEXT("保持姿势保留攻击身份"), T->SetMotionPhase(First, ELxMotionPhase::Held)
		&& T->GetCurrentActionAnimationSignal().bHoldPose && T->GetCurrentActionMotionSignal().CastId == First);
	const FGuid Second = T->RequestMotionState(Attack);
	TestTrue(TEXT("同一动作第二次释放拒绝旧结束"), Second.IsValid() && First != Second && !T->EndMotionState(First)
		&& T->GetCurrentActionMotionSignal().CastId == Second);
	FLxMotionStateRequest Dodge;
	Dodge.Motion = ELxCharacterMotionType::Backstep;
	Dodge.Source = TEXT("闪避展示");
	Dodge.Duration = 0.25f;
	Dodge.bInterruptible = false;
	const auto Id = T->RequestMotionState(Dodge);
	TestTrue(TEXT("独占时只显示一个状态但继续保存步态"), Id.IsValid() && T->GetMotionStates().Num() == 1
		&& T->GetBaseMotionState(Base) && Base.bSuppressed && !T->HasMotionState(Base.Tag));
	TestFalse(TEXT("拒绝打断受保护的展示"), T->InterruptMotionState(Id));
	TestFalse(TEXT("低优先级攻击不能覆盖闪避"), T->RequestMotionState(Attack).IsValid());
	World->TimeSeconds += 0.26;
	M->TickComponent(0.26f, LEVELTICK_All, &M->PrimaryComponentTick);
	TestTrue(TEXT("到期自动退出，不重播已打断的攻击"), T->HasMotionState(Base.Tag) && !T->GetCurrentActionMotionSignal().CastId.IsValid());
	FLxMotionStateRequest Pose;
	Pose.Motion = ELxCharacterMotionType::CombatReady;
	Pose.Source = Attack.Source;
	T->RequestMotionState(Pose);
	T->RequestMotionState(Attack);
	TestEqual(TEXT("按来源撤销不影响采样"), T->RemoveMotionStatesFromSource(Attack.Source), 2);
	TestTrue(TEXT("保留独立姿态来源"), T->HasMotionState(T->GetMotionTag(ELxCharacterMotionType::Aim)));
	auto* Data = NewObject<ULxCharacterDataManagementComponent>(Actor);
	Data->RegisterComponent();
	Data->BaseComponentInitialize();
	const auto Last = T->RequestMotionState(Attack);
	T->SetCharacterDead();
	TestTrue(TEXT("死亡清理显式动作"), Last.IsValid() && !T->EndMotionState(Last)
		&& T->HasMotionState(T->GetMotionTag(ELxCharacterMotionType::Dead)));
	T->SetCharacterAlive();
	TestFalse(TEXT("复活清除倒地表现"), T->HasMotionState(T->GetMotionTag(ELxCharacterMotionType::Dead)));
	return true;
}
#endif
