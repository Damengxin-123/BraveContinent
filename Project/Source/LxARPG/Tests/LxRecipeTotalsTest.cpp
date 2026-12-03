#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxSource/Model/Interaction/Logic/LxItemTransferInteractionComponent.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemEnmuType.h"

/** 核对普通传递与制作入口的区分，以及同类消耗合计和产出数量边界。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxRecipeTotalsTest, "BraveContinent.Interaction.RecipeTotals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 使用临时配方检验份数换算，无需修改物品配置或真实背包。 */
bool FLxRecipeTotalsTest::RunTest(const FString& Parameters)
{
	auto* Feature = NewObject<ULxItemTransferInteractionComponent>();
	FLxItemExchangeRecipe Recipe;
	Recipe.Reward = FLxItemQuote(LxTag_Item_Consumable, 2);
	Recipe.Costs = {FLxItemQuote(LxTag_Item_Material_ChestKey, 2), FLxItemQuote(LxTag_Item_Material_Currency_Gold, 4),
		FLxItemQuote(LxTag_Item_Material_ChestKey, 3)};
	Feature->ApplyConfig({}, &Recipe);
	TestTrue(TEXT("配方打开独立界面"), Feature->ShouldOpenFunctionUI());
	TArray<FLxItemQuote> Costs;
	FLxItemQuote Reward;
	TestTrue(TEXT("三份制作合计"), Feature->GetRecipeTotals(3, Costs, Reward)
		&& Reward.ItemCount == 6 && Costs.Num() == 2 && Costs[0].ItemCount == 15 && Costs[1].ItemCount == 12);
	TestFalse(TEXT("不能制作零份"), Feature->GetRecipeTotals(0, Costs, Reward));
	TestFalse(TEXT("拒绝产出溢出"), Feature->GetRecipeTotals(MAX_int32, Costs, Reward));
	TestFalse(TEXT("拒绝同类消耗相加溢出"), Feature->GetRecipeTotals(MAX_int32 / 4, Costs, Reward));
	TestTrue(TEXT("无效数量不留下部分报价"), Costs.IsEmpty() && Reward.ItemCount == 0);
	Feature->ApplyConfig({});
	TestFalse(TEXT("普通传递不打开制作窗口"), Feature->ShouldOpenFunctionUI());
	return true;
}
#endif
