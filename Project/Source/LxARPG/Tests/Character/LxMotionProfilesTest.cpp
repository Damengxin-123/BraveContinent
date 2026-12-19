#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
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

/** 使用正式人形动画资源核查骨骼、默认规则、按来源覆盖与回退。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionProfilesTest, "BraveContinent.Motion.Profiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionProfilesTest::RunTest(const FString& Parameters)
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
	TestTrue(TEXT("旧步态无需重配"), T->FindMotionAnimation(M::Move, {}) == Original->Walk);
	auto* Invalid = NewObject<ULxMotionSet>(Hero);
	Invalid->Skeleton = NewObject<USkeleton>();
	TestFalse(TEXT("不兼容骨架不能替换当前配置"), T->SetMotionSet(Invalid));
	Invalid->Skeleton = Original->Skeleton;
	Invalid->Animations.Add(M::Attack, NewObject<UAnimSequence>());
	TestFalse(TEXT("不接受无匹配骨架的序列"), T->IsMotionSetCompatible(Invalid));
	TestTrue(TEXT("错误配置保持原来的动作集"), T->GetActiveMotionSet() == Original);
	auto* Presets = NewObject<ULxMotionRuleSet>(Hero);
	Presets->Styles.Add(M::Attack).BlendIn = 0.23f;
	auto* Base = NewObject<ULxMotionSet>(Hero);
	Base->Skeleton = Original->Skeleton;
	Base->SharedGraph = Original->SharedGraph;
	Base->Rules = Presets;
	Base->Animations.Add(M::Attack, Original->Walk.Get());
	TestTrue(TEXT("只填动作与动画即可使用"), T->SetMotionSet(Base) && T->HasMotionAnimation(M::Attack, {}));
	const auto Style = T->GetMotionStyle(M::Attack, {});
	TestTrue(TEXT("默认上身与公共排斥规则跨角色共享"), Style.Layer == ELxMotionLayer::UpperBody &&
		Style.Excludes.HasTagExact(T->GetMotionTag(M::Dead)) && Style.Excludes.HasTagExact(T->GetMotionTag(M::Rest)));
	TestEqual(TEXT("共享混入时长"), Style.BlendIn, 0.23f);
	auto* Weapon = NewObject<ULxMotionSet>(Hero);
	Weapon->Skeleton = Original->Skeleton;
	Weapon->Animations.Add(M::Attack, Original->Jog.Get());
	auto* Item = NewObject<ULxMotionSet>(Hero);
	Item->Skeleton = Original->Skeleton;
	Item->Animations.Add(M::Attack, Original->Walk.Get());
	const auto Equipment = T->AddMotionOverride(ELxMotionSource::Equipment, TEXT("主手"), Weapon, 7);
	const auto Skill = T->AddMotionOverride(ELxMotionSource::Skill, TEXT("招式"), Item);
	TestTrue(TEXT("技能优先于装备"), Skill.IsValid() && T->FindMotionAnimation(M::Attack, {}) == Original->Walk);
	TestTrue(TEXT("卸下技能回到装备"), T->RemoveMotionOverride(Skill) && T->FindMotionAnimation(M::Attack, {}) == Original->Jog);
	const auto Next = T->AddMotionOverride(ELxMotionSource::Equipment, TEXT("主手"), Weapon);
	TestTrue(TEXT("旧编号不可撤销后续覆盖"), !T->RemoveMotionOverride(Equipment) && T->RemoveMotionOverride(Next));
	TestTrue(TEXT("完整回退基础配置"), T->FindMotionAnimation(M::Attack, {}) == Original->Walk);
	auto& Variant = Base->Variants.AddDefaulted_GetRef();
	Variant.Animation = Original->Jog;
	Variant.RequiredStates.AddTag(T->GetMotionTag(M::Aim));
	TestTrue(TEXT("无瞄准不匹配"), T->FindMotionAnimation(M::Attack, {}) == Original->Walk);
	T->AddBehaviorState(LxTag_CharacterState_Combat_Aiming);
	TestTrue(TEXT("瞄准后匹配"), T->FindMotionAnimation(M::Attack, {}) == Original->Jog);
	Variant.ExcludedStates.AddTag(T->GetMotionTag(M::Aim));
	TestTrue(TEXT("排斥优先"), T->FindMotionAnimation(M::Attack, {}) == Original->Walk);
	FLxMotionStateRequest Request;
	Request.Motion = M::Attack;
	Request.Source = TEXT("条件测试");
	const auto Before = T->RequestMotionState(Request);
	Presets->Styles.FindChecked(M::Attack).Excludes.AddTag(T->GetMotionTag(M::Aim));
	TestTrue(TEXT("排斥请求保留原动作编号"), Before.IsValid() && !T->RequestMotionState(Request).IsValid()
		&& T->GetActionPlayback().StateId == Before);
	T->EndMotionState(Before);
	T->RemoveBehaviorState(LxTag_CharacterState_Combat_Aiming);
	TestTrue(TEXT("清空运行配置恢复原有动画类"), T->SetMotionSet(nullptr) && T->GetActiveMotionSet() == nullptr);
	return true;
}
#endif
