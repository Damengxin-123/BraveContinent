#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "LxSource/UI/TreasureChest/LxTreasureChestWidget.h"
#include "LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxSource/Model/Item/DataType/Material/LxMaterial.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"

/** 验证取空关闭、剩余物品不关闭，以及旧会话不能误关新会话。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxChestAutoCloseTest, "BraveContinent.UI.ChestAutoClose", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLxChestAutoCloseTest::RunTest(const FString& Parameters)
{
    for (int32 Case = 0; Case < 3; ++Case)
    {
        UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
        auto* Widget = NewObject<ULxTreasureChestWidget>(World);
        auto* Chest = NewObject<ULxTreasureChestInteractionComponent>(World);
        Widget->SetTreasureChestComponent(Chest);
        ULxItemBase* Item = NewObject<ULxMaterial>(World);
        TestTrue(TEXT("设置测试物品数量"), Item->SetItemCountSafely(1, false));
        auto* Slot = NewObject<ULxItemSlotData>(World);
        TestTrue(TEXT("创建有效测试物品"), Slot->SetItem(Item, false));
        Chest->OnTreasureChestSlotListChanged.Broadcast({Slot});
        TestEqual(TEXT("界面读取真实非空槽位"), Widget->GetRemainingItemEntryCount(), 1);
        if (Case == 0)
        {
            // 一次无变化/失败操作不得关闭仍有物品的窗口。
            Chest->OnTreasureChestSlotListChanged.Broadcast({Slot});
            World->GetTimerManager().Tick(0.10f);
            TestTrue(TEXT("有剩余物品保持显示"), (Widget->GetVisibility() == ESlateVisibility::Visible));
        }
        else
        {
            Chest->OnTreasureChestSlotListChanged.Broadcast({});
            TestTrue(TEXT("当前提交栈中不提前关闭"), (Widget->GetVisibility() == ESlateVisibility::Visible));
            if (Case == 1)
            {
                Chest->SetTreasureChestState(ELxInteractionDataState::Finished);
                World->GetTimerManager().Tick(0.10f);
                TestFalse(TEXT("最后物品取走后自动关闭"), (Widget->GetVisibility() == ESlateVisibility::Visible));
                TestTrue(TEXT("关闭保留宝箱完成状态"), Chest->GetInteractionState() == ELxInteractionDataState::Finished);
            }
            else
            {
                Widget->SetTreasureChestComponent(NewObject<ULxTreasureChestInteractionComponent>(World));
                World->GetTimerManager().Tick(0.10f);
                TestTrue(TEXT("旧宝箱取空回调不关闭新会话"), (Widget->GetVisibility() == ESlateVisibility::Visible));
            }
        }
        Widget->SetTreasureChestComponent(nullptr);
        World->DestroyWorld(false);
    }
    return true;
}
#endif
