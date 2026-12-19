#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Animation/AnimMontage.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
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

/** 仅在临时蒙太奇中布置标记，模拟停止骨骼求值、过期通知、重复通知和保持。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionEventsTest, "BraveContinent.Motion.Events",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionEventsTest::RunTest(const FString& Parameters)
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
	auto* Motion = Hero->FindComponentByClass<ULxCharacterMovementManagementComponent>();
	if (!Motion) return false;
	/** 只推进运动组件，不推进网格或实际动画图。 */
	auto Advance = [Motion](float Seconds)
	{
		static_cast<UActorComponent*>(Motion)->TickComponent(Seconds, LEVELTICK_All, &Motion->PrimaryComponentTick);
	};
	// 动态蒙太奇引用原步态片段，无需复制压缩数据或导入元数据。
	auto* Clip = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Original->Walk, TEXT("DefaultSlot"), 0.00f, 0.00f);
	if (!TestNotNull(TEXT("临时通知时间轴"), Clip)) return false;
	/** 在测试资源上设置独立时间点，确保没有修改共享序列。 */
	auto Mark = [Clip](FName Name, float Ratio)
	{
		auto& Notify = Clip->Notifies.AddDefaulted_GetRef();
		Notify.NotifyName = Name;
		Notify.Link(Clip, Clip->GetPlayLength() * Ratio);
	};
	Mark(FLxCharacterAnimationEvent::ReleaseName(), 0.20f);
	Mark(TEXT("近战开始"), 0.40f);
	Mark(TEXT("近战结束"), 0.60f);
	Mark(FLxCharacterAnimationEvent::FinishName(), 0.90f);
	auto* Set = NewObject<ULxMotionSet>(Hero);
	Set->Skeleton = Original->Skeleton;
	Set->Animations.Add(M::Defend, Clip);
	Set->Rules = NewObject<ULxMotionRuleSet>(Set);
	auto& Style = Set->Rules->Styles.Add(M::Defend);
	Style.bOverrideLoop = true;
	Style.bLoop = false;
	Style.Rate = 1.50f;
	if (!T->SetMotionSet(Set)) return false;
	TArray<FName> Received;
	const auto Handle = T->OnMotionNotify.AddLambda([&Received](const FLxCharacterAnimationEvent& Event)
	{
		Received.Add(Event.NotifyName);
	});
	ON_SCOPE_EXIT { T->OnMotionNotify.Remove(Handle); };
	const auto First = FGuid::NewGuid();
	if (!TestTrue(TEXT("开始无骨骼求值动作"), T->BeginDefendMotion(First))) return false;
	const float Duration = T->GetActionPlayback().Duration;
	FLxCharacterAnimationEvent Event;
	Event.NotifyName = FLxCharacterAnimationEvent::ReleaseName();
	T->NotifyAnimationEvent(Event);
	Event.bActionChannel = true;
	Event.CastId = FGuid::NewGuid();
	T->NotifyAnimationEvent(Event);
	Event.CastId = First;
	Event.MotionId = FGuid::NewGuid();
	T->NotifyAnimationEvent(Event);
	TestTrue(TEXT("忽略错误通道、身份和状态来源"), Received.IsEmpty());
	Event.MotionId = First;
	Advance(Duration * 0.35f);
	T->NotifyAnimationEvent(Event);
	T->NotifyAnimationEvent(Event);
	TestTrue(TEXT("时间轴和真实通知只执行一次"), Received.Num() == 1 && Received[0] == Event.NotifyName);
	T->SetSkillActionPoseHeld(true);
	const auto Frozen = T->GetActionProgress();
	Advance(2.00f);
	TestTrue(TEXT("姿态保持时不跨越事件"), Frozen > 0.20f && T->GetActionProgress() == Frozen && Received.Num() == 1);
	T->SetSkillActionPoseHeld(false);
	Advance(Duration * 0.80f);
	TestTrue(TEXT("单帧跨过多个标记仍依序处理"), Received.Num() == 4 && Received[1] == TEXT("近战开始") &&
		Received[2] == TEXT("近战结束") && Received[3] == FLxCharacterAnimationEvent::FinishName());
	TestTrue(TEXT("自动结束回收动作通道"), !T->GetCurrentActionAnimationSignal().CastId.IsValid());
	Received.Reset();
	const auto Recovered = FGuid::NewGuid();
	if (!TestTrue(TEXT("实际通知与无求值时间轴切换"), T->BeginDefendMotion(Recovered))) return false;
	Event.MotionId = Event.CastId = Recovered;
	for (FName Name : { FLxCharacterAnimationEvent::ReleaseName(), FName(TEXT("近战开始")), FName(TEXT("近战结束")) })
	{
		Event.NotifyName = Name;
		T->NotifyAnimationEvent(Event);
	}
	Advance(Duration + 0.50f);
	TestTrue(TEXT("切换后不重开已关闭的窗口"), Received.Num() == 4 && Received.Last() == FLxCharacterAnimationEvent::FinishName());
	Received.Reset();
	Clip->Notifies.Reset();
	const auto Second = FGuid::NewGuid();
	if (!TestTrue(TEXT("同一动画重新开始"), T->BeginDefendMotion(Second))) return false;
	T->NotifyAnimationEvent(Event);
	T->EndDefendMotion(First);
	T->SendActionAnimationMotionSignal({});
	TestTrue(TEXT("旧停止和旧事件都不能干扰新动作"), Received.IsEmpty() && T->GetCurrentActionAnimationSignal().CastId == Second);
	Advance(Duration + 0.50f);
	TestTrue(TEXT("缺释放标记只结束，不伪造技能"), Received.Num() == 1 && Received[0] == FLxCharacterAnimationEvent::FinishName());
	Event = {};
	Event.NotifyName = TEXT("脚步");
	T->NotifyAnimationEvent(Event);
	T->NotifyAnimationEvent(Event);
	TestEqual(TEXT("基础通道连续脚步不过滤"), Received.Num(), 3);
	TestTrue(TEXT("新动作可在死亡时清理"), T->BeginDefendMotion(FGuid::NewGuid()));
	T->SetCharacterDead();
	T->SetCharacterAlive();
	TestTrue(TEXT("复活后没有旧施法占用"), T->BeginDefendMotion(FGuid::NewGuid()));
	T->EndDefendMotion(T->GetCurrentActionAnimationSignal().CastId);
	return true;
}
#endif
