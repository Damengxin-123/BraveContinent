#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "LxSource/World/InteractionObjects/LxHingedWindow.h"
#include "LxSource/Model/Interaction/Logic/LxMechanismOperationComponent.h"

/** 在临时世界验证场景门窗的距离、缓动、反向和碰撞恢复。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxHingedLeafTest, "BraveContinent.Interaction.HingedLeaf",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxHingedLeafTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("门窗验证世界"), World)) return false;
    // 单独登记临时世界，销毁门窗时可找到正确的引擎上下文。
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    for (const FString Name : {TEXT("格窗"), TEXT("实木窗扇"), TEXT("院门"), TEXT("营门扇"), TEXT("库门扇"),
        TEXT("厅门"), TEXT("货门扇"), TEXT("拱门扇"), TEXT("栅门"), TEXT("仓门")})
    {
        const FString Path = FString::Printf(TEXT("/Game/项目内容/建筑/交互门窗/%s.%s_C"), *Name, *Name);
        auto* Type = LoadClass<ALxHingedWindow>(nullptr, *Path);
        if (!TestNotNull(Name, Type)) continue;
        auto* Actor = World->SpawnActor<ALxHingedWindow>(Type);
        if (!TestNotNull(Name, Actor)) continue;
        auto* Leaf = Cast<UStaticMeshComponent>(Actor->GetDefaultSubobjectByName(TEXT("Leaf")));
        if (!TestNotNull(Name, Leaf) || !TestTrue(Name, Leaf->GetStaticMesh() != nullptr)) continue;
        auto* Hinge = Leaf->GetAttachParent();
        auto* Operation = Actor->FindComponentByClass<ULxMechanismOperationComponent>();
        const FBox Box = Leaf->GetStaticMesh()->GetBoundingBox();
        FVector Edge = Box.GetCenter();
        Edge.Y = Box.Max.Y;
        const FVector Point = Leaf->GetComponentTransform().TransformPosition(Edge);
        const FVector Axis = Leaf->GetRightVector();
        TestTrue(Name + TEXT("近端"), Actor->IsWithinLeafRange(Point + Axis * 99.00));
        TestFalse(Name + TEXT("远端"), Actor->IsWithinLeafRange(Point + Axis * 101.00));
        const auto Original = Leaf->GetCollisionEnabled();
        const FRotator Closed = Hinge->GetRelativeRotation();
        const FRotator Open = Closed + FRotator(0.00, 90.00, 0.00);
        Operation->RotateLeaf(Hinge, Leaf, Open, 0.40f);
        TestTrue(Name + TEXT("暂停碰撞"), Leaf->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        Operation->TickComponent(0.10f, LEVELTICK_All, nullptr);
        TestTrue(Name + TEXT("缓入"), Hinge->GetRelativeRotation().Equals(Closed + FRotator(0, 14.0625, 0), 0.01));
        Operation->RotateLeaf(Hinge, Leaf, Open, 0.40f);
        Operation->TickComponent(0.20f, LEVELTICK_All, nullptr);
        TestTrue(Name + TEXT("缓出"), Hinge->GetRelativeRotation().Equals(Closed + FRotator(0, 75.9375, 0), 0.01));
        Operation->RotateLeaf(Hinge, Leaf, Closed, 0.40f);
        TestTrue(Name + TEXT("反向仍暂停"), Leaf->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
        Operation->TickComponent(0.40f, LEVELTICK_All, nullptr);
        TestTrue(Name + TEXT("复位"), Hinge->GetRelativeRotation().Equals(Closed, 0.01) && Leaf->GetCollisionEnabled() == Original);
        Actor->Destroy();
    }
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    return true;
}
#endif
