#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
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

/** 验证属性倍率、手动速率、动作进度和无数据组件时的回退。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionCalculationTest, "BraveContinent.Motion.Calculation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionCalculationTest::RunTest(const FString& Parameters)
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
	auto* Set = NewObject<ULxMotionSet>(Hero);
	Set->Skeleton = Original->Skeleton;
	Set->SharedGraph = Original->SharedGraph;
	Set->Animations.Add(M::Attack, Original->Walk.Get());
	Set->Animations.Add(M::Skill, Original->Jog.Get());
	Set->Rules = NewObject<ULxMotionRuleSet>(Set);
	if (!TestTrue(TEXT("速率测试配置"), T->SetMotionSet(Set))) return false;
	FLxScalarAttributeModifier Mod;
	Mod.AttributeIDTag = LxTag_Attribute_Combat_AttackSpeed;
	float Previous = 0.00f;
	T->QueryCharacterAttributeValue(Mod.AttributeIDTag, Previous);
	Mod.Value = 1.30f - Previous;
	TestTrue(TEXT("设置小数攻速"), T->ModifyScalarAttribute(Mod));
	FLxMotionStateRequest Request;
	Request.Motion = M::Attack;
	Request.Rate = 1.10f;
	Request.Source = TEXT("倍率验证");
	const FGuid First = T->RequestMotionState(Request);
	TestTrue(TEXT("攻击只乘一次属性和动作倍率"), First.IsValid() && FMath::IsNearlyEqual(T->GetActionPlayback().Signal.PlayRate, 1.43f));
	TestTrue(TEXT("同一实例变速"), T->SetMotionRateScale(First, 2.00f) && FMath::IsNearlyEqual(T->GetActionPlayback().Signal.PlayRate, 2.86f));
	TestTrue(TEXT("上限保护"), T->SetMotionRateScale(First, 5.00f) && T->GetActionPlayback().Signal.PlayRate == 3.00f);
	TestFalse(TEXT("拒绝非法速率"), T->SetMotionRateScale(First, -1.00f));
	TestFalse(TEXT("非进度模式不可跳转"), T->SetMotionProgress(First, 0.50f));
	T->EndMotionState(First);
	Mod.AttributeIDTag = LxTag_Attribute_Combat_CastSpeed;
	Previous = 0.00f;
	T->QueryCharacterAttributeValue(Mod.AttributeIDTag, Previous);
	Mod.Value = 1.35f - Previous;
	TestTrue(TEXT("施法速度单独结算"), T->ModifyScalarAttribute(Mod));
	Request.Motion = M::Skill;
	Request.Rate = 1.00f;
	const FGuid Skill = T->RequestMotionState(Request);
	TestTrue(TEXT("施法不叠加物理攻速"), Skill.IsValid() && FMath::IsNearlyEqual(T->GetActionPlayback().Signal.PlayRate, 1.35f));
	T->EndMotionState(Skill);
	auto& Style = Set->Rules->Styles.Add(M::Skill);
	Style.RateMode = ELxMotionRateMode::Duration;
	Style.Duration = Original->Jog->GetPlayLength() * 0.50f;
	const auto Timed = T->RequestMotionState(Request);
	TestTrue(TEXT("按目标时间计算"), Timed.IsValid() && FMath::IsNearlyEqual(T->GetActionPlayback().Duration, Style.Duration, 0.01f));
	T->EndMotionState(Timed);
	Style.RateMode = ELxMotionRateMode::Progress;
	const auto Progress = T->RequestMotionState(Request);
	auto* Instance = Cast<ULxAnimInstanceBase>(Hero->GetMesh()->GetAnimInstance());
	const int32 Before = Instance ? Instance->ActionAnimationPlayRequestId : -1;
	TestTrue(TEXT("主动更新进度不重启动画"), T->SetMotionProgress(Progress, 0.65f) && T->GetActionPlayback().Position == 0.65f
		&& Instance && Instance->ActionAnimationPlayRequestId == Before);
	TestFalse(TEXT("不能修改过期实例"), T->SetMotionRateScale(First, 2.00f));
	Request.Motion = M::Aim;
	Set->Animations.Add(M::Aim, Original->Walk.Get());
	Set->Rules->Styles.Add(M::Aim).RateMode = ELxMotionRateMode::Progress;
	const auto Pose = T->RequestMotionState(Request);
	TestTrue(TEXT("并存的姿态拥有独立进度"), T->SetMotionProgress(Pose, 0.24f)
		&& T->GetPosturePlayback().Position == 0.24f && T->GetActionPlayback().Position == 0.65f);
	T->EndMotionState(Pose);
	Request.Motion = M::Skill;
	auto* Actor = World->SpawnActor<ACharacter>();
	auto* Bare = NewObject<ULxCharacterDataTransactionComponent>(Actor);
	auto* Motion = NewObject<ULxCharacterMovementManagementComponent>(Actor);
	Bare->RegisterComponent();
	Motion->RegisterComponent();
	Motion->BaseComponentInitialize();
	TestTrue(TEXT("无数据功能以一倍速执行"), !Bare->HasFeature(ELxCharacterFeature::DataManagement) &&
		Bare->RequestMotionState(Request).IsValid() && Bare->GetActionPlayback().Signal.PlayRate == 1.00f);
	return true;
}
#endif
