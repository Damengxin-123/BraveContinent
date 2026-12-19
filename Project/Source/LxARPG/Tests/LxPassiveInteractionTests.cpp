#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "UObject/Script.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"

/** 验证目标关闭事件后仍可查询，候选登记去重及范围变化后的即时拒绝。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxPassiveInteractionTest,"BraveContinent.Interaction.PassiveRanges",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLxPassiveInteractionTest::RunTest(const FString& Parameters)
{
    // 临时测试世界尚未开始游玩，允许原生 BlueprintNativeEvent 接口派发。
    FEditorScriptExecutionGuard ScriptGuard;
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    AActor* Target=World->SpawnActor<AActor>();
    auto* Near=NewObject<UBoxComponent>(Target); Target->SetRootComponent(Near); Target->AddInstanceComponent(Near);
    Near->SetBoxExtent(FVector(100.00)); Near->RegisterComponent();
    auto* Far=NewObject<UBoxComponent>(Target); Target->AddInstanceComponent(Far); Far->SetBoxExtent(FVector(100.00));
    Far->RegisterComponent(); Far->SetWorldLocation(FVector(1000.00,0.00,0.00));
    auto* Provider=NewObject<ULxInteractableComponent>(Target); Target->AddInstanceComponent(Provider); Provider->RegisterComponent();
    Provider->SetInteractionRangeColliders({Near,Far});
    ALxPlayerCharacter* Player=World->SpawnActor<ALxPlayerCharacter>();
    Player->SetActorLocation(FVector::ZeroVector);
    auto* Module=FLxCharacterTestAccess::Interaction(Player);
    TestNotNull(TEXT("玩家交互模块"),Module);
    TestFalse(TEXT("目标不生成自动重叠事件"),Near->GetGenerateOverlapEvents());
    TestTrue(TEXT("目标只用于查询"),Near->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
    TestFalse(TEXT("目标没有检测Tick"),Provider->PrimaryComponentTick.bCanEverTick);
    TArray<FOverlapResult> Hits;
    const auto* Capsule=Player->GetCapsuleComponent();
    World->OverlapMultiByObjectType(Hits,Capsule->GetComponentLocation(),Capsule->GetComponentQuat(),
        FCollisionObjectQueryParams(ECC_WorldDynamic),Capsule->GetCollisionShape(),FCollisionQueryParams(NAME_None,false,Player));
    TestTrue(TEXT("忽略响应的被动盒体仍可被主动查询命中"),Hits.ContainsByPredicate([Near](const FOverlapResult& Hit){return Hit.GetComponent()==Near;}));
    TestTrue(TEXT("即时胶囊复核命中"),Provider->IsActorInsidePassiveRange(Player));
    Provider->UpdatePassivePlayerOverlap(Player,true);Provider->UpdatePassivePlayerOverlap(Player,true);
    TestEqual(TEXT("重复命中只登记一次"),Module->GetInteractableQueue().Num(),1);
    Provider->SetInteractionRangeColliders({Far});
    TestEqual(TEXT("移除重叠范围后清除候选"),Module->GetInteractableQueue().Num(),0);
    Provider->SetInteractionRangeColliders({Near,Far}); Provider->UpdatePassivePlayerOverlap(Player,true);
    TestEqual(TEXT("重新进入仍可登记"),Module->GetInteractableQueue().Num(),1);
    Near->SetWorldLocation(FVector(500.00,0.00,0.00));
    TestFalse(TEXT("目标移开后即时复核拒绝"),Provider->IsActorInsidePassiveRange(Player));
    Provider->UpdatePassivePlayerOverlap(Player,true);
    TestEqual(TEXT("旧命中通知不会保留错误候选"),Module->GetInteractableQueue().Num(),0);
    Provider->SetInteractionRangeColliders({});
    World->DestroyWorld(false);
    return true;
}
#endif
