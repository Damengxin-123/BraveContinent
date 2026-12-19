#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxNativeMotionInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 用同一真实骨架对照纯走路和边走边攻击，验证默认执行图及切换堆栈。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionPlaybackTest, "BraveContinent.Motion.Playback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionPlaybackTest::RunTest(const FString& Parameters)
{
	using M = ELxCharacterMotionType;
	auto* Class = LoadClass<ALxBaseCharacter>(nullptr, TEXT("/Game/项目内容/测试资产/架构测试/角色/测试角色.测试角色_C"));
	if (!Class) return false;
	const auto* Default = Class->GetDefaultObject<ALxBaseCharacter>();
	auto* Original = Default->MotionSet.Get();
	if (!TestTrue(TEXT("复用项目中的动作集和两个步态"), Original && Original->Walk && Original->Jog && Original->SharedGraph)) return false;
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!World) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Hero = World->SpawnActor<ALxBaseCharacter>();
	if (!Hero) return false;
	Hero->GetMesh()->SetSkeletalMesh(Default->GetMesh()->GetSkeletalMeshAsset());
	Hero->InitialCharacterInformation();
	auto* T = Hero->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!T || !TestTrue(TEXT("可直接使用已有共享动作集"), T->SetMotionSet(Original))) return false;
	auto* Other = World->SpawnActor<ALxBaseCharacter>(FVector(500.00, 0.00, 0.00), FRotator::ZeroRotator);
	if (!Other) return false;
	Other->GetMesh()->SetSkeletalMesh(Default->GetMesh()->GetSkeletalMeshAsset());
	Other->InitialCharacterInformation();
	auto* Set = NewObject<ULxMotionSet>(Hero);
	Set->Skeleton = Original->Skeleton;
	Set->Animations.Add(M::Idle, Original->Walk.Get());
	Set->Animations.Add(M::Move, Original->Walk.Get());
	auto* Punch = Original->BodyActions.FindRef(M::LeftPunch).Get();
	Set->Animations.Add(M::Attack, Punch ? Punch : Original->Jog.Get());
	Set->Animations.Add(M::LeftPunch, Punch ? Punch : Original->Jog.Get());
	Set->Animations.Add(M::RightPunch, Original->Jog.Get());
	Set->Animations.Add(M::Skill, Original->Jog.Get());
	Set->Animations.Add(M::Aim, Original->Jog.Get());
	Set->Rules = NewObject<ULxMotionRuleSet>(Set);
	Set->Rules->MaxDepth = 2;
	Set->Rules->Styles.Add(M::Skill).RateMode = ELxMotionRateMode::Progress;
	for (auto* Character : { Hero, Other })
	{
		auto* Api = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (!TestTrue(TEXT("双角色复用无蓝图配置"), Api && Api->SetMotionSet(Set))) return false;
		auto* Mesh = Character->GetMesh();
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Mesh->bEnableUpdateRateOptimizations = false;
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Character->GetCharacterMovement()->Velocity = FVector(150.00, 0.00, 0.00);
		Api->RefreshBaseBehaviorState();
	}
	auto* Graph = Cast<ULxNativeMotionInstance>(Hero->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("原生执行实例"), Graph)) return false;
	/** 读取当前图的历史姿势数量，仅用于检验堆栈上限和回收。 */
	const auto BlendDepth = [Graph]() { return Graph->Stack.Stack.Num(); };
	/** 相同的姿势求值次数与时间，便于直接比较骨骼。 */
	auto Step = [Hero, Other](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
			for (auto* Character : { Hero, Other })
			{
				auto* Mesh = Character->GetMesh();
				Mesh->TickAnimation(0.02f, false);
				Mesh->RefreshBoneTransforms();
			}
	};
	/** 只比较父骨骼空间的旋转，排除世界位移。 */
	auto Bone = [](ALxBaseCharacter* Character, FName Name) { return Character->GetMesh()->GetSocketTransform(Name, RTS_ParentBoneSpace).GetRotation(); };
	Step(12);
	TestTrue(TEXT("步态资源来自枚举配置"), Graph->BasePlayback.Asset == Original->Walk);
	TestTrue(TEXT("徒手动作从新配置表读取"), T->SupportsPunch());
	const FQuat Before = Bone(Hero, TEXT("calf_l"));
	FLxMotionStateRequest Request;
	Request.Motion = M::Attack;
	Request.Source = TEXT("测试攻击");
	auto Current = T->RequestMotionState(Request);
	Step(1);
	TestTrue(TEXT("独立动作建立过渡层"), BlendDepth() > 0);
	Step(10);
	TestTrue(TEXT("上身姿势与纯步行不同"), Bone(Hero, TEXT("upperarm_l")).AngularDistance(Bone(Other, TEXT("upperarm_l"))) > 0.01);
	TestTrue(TEXT("攻击期间小腿继续移动且跟纯步行一致"), Before.AngularDistance(Bone(Hero, TEXT("calf_l"))) > 0.01 &&
		Bone(Hero, TEXT("calf_l")).AngularDistance(Bone(Other, TEXT("calf_l"))) < 0.001);
	TestTrue(TEXT("实际播放器持有攻击编号"), Graph->PlayingActionId == Current && Current.IsValid());
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Current = T->RequestMotionState(Request);
		Step(1);
		TestTrue(TEXT("连续攻击的堆栈深度上限"), BlendDepth() > 0 && BlendDepth() <= 2);
	}
	T->EndMotionState(Current);
	Step(10);
	TestEqual(TEXT("过渡后回收全部历史"), BlendDepth(), 0);
	Request.Motion = M::Skill;
	const auto Skill = T->RequestMotionState(Request);
	T->SetMotionProgress(Skill, 0.42f);
	Step(3);
	TestEqual(TEXT("归一化进度实际传入序列"), Graph->Action.PosePhase(), 0.42f, 0.01f);
	T->EndMotionState(Skill);
	T->AddBehaviorState(LxTag_CharacterState_Combat_Aiming);
	Step(10);
	TestTrue(TEXT("瞄准姿态独立于步态与动作通道"), T->GetPosturePlayback().Asset == Original->Jog &&
		Graph->BasePlayback.Asset == Original->Walk && !Graph->ActionPlayback.Asset &&
		Bone(Hero, TEXT("calf_l")).AngularDistance(Bone(Other, TEXT("calf_l"))) < 0.001 &&
		Bone(Hero, TEXT("upperarm_l")).AngularDistance(Bone(Other, TEXT("upperarm_l"))) > 0.01);
	T->RemoveBehaviorState(LxTag_CharacterState_Combat_Aiming);
	Step(10);
	TestTrue(TEXT("退出瞄准时回到相同步态"), !T->GetPosturePlayback().Asset &&
		Bone(Hero, TEXT("upperarm_l")).AngularDistance(Bone(Other, TEXT("upperarm_l"))) < 0.001);
	Hero->GetCharacterMovement()->Velocity = FVector(700.00, 0.00, 0.00);
	T->RefreshBaseBehaviorState();
	Step(2);
	TestTrue(TEXT("只配置步行也能覆盖高速移动并限制倍率"), T->GetBasePlayback().Asset == Original->Walk &&
		T->GetBasePlayback().Signal.PlayRate == 3.00f);
	TestTrue(TEXT("切回原有共享蓝图"), T->SetMotionSet(Original) && Hero->GetMesh()->GetAnimInstance()->IsA(Original->SharedGraph));
	return true;
}
#endif
