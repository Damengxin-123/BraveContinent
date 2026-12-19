#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 按资产注册表扫描项目内当前角色类，不写入任何蓝图或动画资源。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxMotionContentTest, "BraveContinent.MotionContent.Blueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxMotionContentTest::RunTest(const FString& Parameters)
{
	auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.WaitForCompletion();
	TSet<FTopLevelAssetPath> Derived;
	Registry.GetDerivedClassNames({ALxBaseCharacter::StaticClass()->GetClassPathName()}, {}, Derived);
	int32 Checked = 0;
	int32 Shared = 0;
	int32 Graphs = 0;
	int32 Legacy = 0;
	TSet<const ULxMotionSet*> Sets;
	TSet<const USkeleton*> Skeletons;
	UClass* MonsterClass = nullptr;
	for (const auto& Name : Derived)
	{
		const auto Path = Name.ToString();
		if (!Path.StartsWith(TEXT("/Game/"))) continue;
		auto* Class = LoadClass<ALxBaseCharacter>(nullptr, *Path);
		if (!Class) { AddError(FString::Printf(TEXT("无法载入角色 %s"), *Path)); continue; }
		auto* CDO = Class->GetDefaultObject<ALxBaseCharacter>();
		TArray<UObject*> Objects;
		CDO->GetDefaultSubobjects(Objects);
		/** 每个功能只应有一个默认实例。 */
		auto Unique = [&Objects](UClass* Type)
		{
			int32 Count = 0;
			for (auto* Object : Objects) if (Object->IsA(Type)) ++Count;
			return Count == 1;
		};
		if (!Unique(ULxCharacterDataTransactionComponent::StaticClass()) || !Unique(ULxCharacterMovementManagementComponent::StaticClass()) ||
			!Unique(ULxCharacterMovementControlComponent::StaticClass())) AddError(TEXT("默认组件数量异常 ") + Path);
		++Checked;
		auto* Mesh = CDO->GetMesh();
		auto* Skin = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Skin) continue;
		Skeletons.Add(Skin->GetSkeleton());
		if (auto* Set = CDO->MotionSet.Get())
		{
			++Shared;
			Sets.Add(Set);
			if (Set->Skeleton != Skin->GetSkeleton()) AddError(TEXT("角色动作集骨架不一致 ") + Path);
		}
		auto* Graph = Mesh->GetAnimClass();
		if (Graph && Graph->IsChildOf(ULxAnimInstanceBase::StaticClass()))
		{
			++Graphs;
			if (!CDO->MotionSet && Path.Contains(TEXT("怪物角色资产")) && Class->IsChildOf(ALxAICharacter::StaticClass()))
			{
				++Legacy;
				if (!MonsterClass || Path.Contains(TEXT("仙人掌怪角色"))) MonsterClass = Class;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("检查 %d 个角色蓝图，%d 种默认骨架，%d 个角色引用 %d 份动作集，%d 个使用项目动作图，其中 %d 个怪物沿用图内资源"),
		Checked, Skeletons.Num(), Shared, Sets.Num(), Graphs, Legacy));
	if (!TestTrue(TEXT("存在正式角色及共享动作集"), Checked > 0 && Shared > 0)) return false;
	if (!TestNotNull(TEXT("存在无需动作集的非人形怪物"), MonsterClass)) return false;
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!World) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Actor = World->SpawnActor<ALxAICharacter>(MonsterClass);
	if (!Actor) return false;
	Actor->InitialCharacterInformation();
	const auto* Mesh = Actor->GetMesh();
	auto* T = Actor->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!T || !Mesh) return false;
	Actor->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Actor->GetCharacterMovement()->Velocity = FVector(200.00, 0.00, 0.00);
	T->RefreshBaseBehaviorState();
	const auto Plan = T->GetBasePlayback();
	AddInfo(FString::Printf(TEXT("怪物 %s 使用 %s，实际倍率 %.2f"), *MonsterClass->GetName(), *GetNameSafe(Plan.Asset), Plan.Signal.PlayRate));
	TestTrue(TEXT("不用改怪物动画图即可取得实际步态"), !T->GetActiveMotionSet() && Plan.bFromGraph && Plan.Asset &&
		Plan.Asset->GetSkeleton() == Mesh->GetSkeletalMeshAsset()->GetSkeleton() && Plan.Signal.PlayRate > 0.00f);
	for (const auto* Set : Sets)
		if (Set->Skeleton != Mesh->GetSkeletalMeshAsset()->GetSkeleton())
			TestFalse(TEXT("非人形拒绝不匹配的动作资源"), T->IsMotionSetCompatible(Set));
	return true;
}
#endif
