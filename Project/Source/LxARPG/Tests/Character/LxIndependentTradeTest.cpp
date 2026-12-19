#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxTradeContainerInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

/** 验证交易只访问买家自己的槽位，失败不扣款，成功同步金币、库存和商品。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxIndependentTradeTest, "BraveContinent.Character.IndependentTrade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxIndependentTradeTest::RunTest(const FString& Parameters)
{
	if (!LxItemConfig::GetMaterialItemMap().IsEmpty() || !LxItemConfig::GetEquipmentItemMap().IsEmpty()
		|| !LxItemConfig::GetConsumableItemMap().IsEmpty() || !LxItemConfig::GetBuffItemMap().IsEmpty()
		|| !LxItemConfig::GetSkillItemMap().IsEmpty())
	{
		AddError(TEXT("请在未加载物品配置的独立空世界运行交易测试。"));
		return false;
	}
	ON_SCOPE_EXIT { LxItemConfig::ClearItemConfig(); };
	FLxMaterialInformation Item;
	Item.ItemType = ELxItemType::Material;
	Item.ItemCountMax = 100;
	Item.ItemIDTag = LxTag_Item_Material_Currency_Gold;
	LxItemConfig::SetMaterialItemData(Item);
	Item.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.小麦种子"));
	Item.ItemSellPrice = 5;
	LxItemConfig::SetMaterialItemData(Item);

	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!World) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	/** 创建真正拥有独立背包的玩家。 */
	auto SpawnBuyer = [World](float X)
	{
		auto* Player = World->SpawnActor<ALxPlayerCharacter>(FVector(X * 100.00, 0.00, 0.00), FRotator::ZeroRotator);
		if (!Player) return static_cast<ULxCharacterDataTransactionComponent*>(nullptr);
		Player->FindComponentByClass<ULxCharacterItemManagementComponent>()->BaseComponentInitialize();
		return Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	};
	auto* Buyer = SpawnBuyer(0.00f);
	auto* Other = SpawnBuyer(5.00f);
	if (!TestTrue(TEXT("两个独立背包"), Buyer && Other && Buyer->AddItemList({FLxItemQuote(LxTag_Item_Material_Currency_Gold, 50)}))) return false;
	auto* Trade = NewObject<ULxTradeContainerInteractionComponent>();
	FLxTradeContainerInteractionConfig Config;
	// 先只初始化指定库存，避免自动添加地契等依赖正式数据表的商品。
	Config.PurchaseValueRate = 0.00f;
	auto& Offer = Config.TradeItems.AddDefaulted_GetRef();
	Offer.ItemIDTag = Item.ItemIDTag;
	Offer.ItemCount = 3;
	Offer.bLimitedStock = true;
	Trade->ApplyConfig(Config);
	Trade->InitializeInteractionFeature(nullptr, nullptr, 0);
	Trade->SetPurchaseValueRate(1.00f);
	auto* Goods = Trade->GetTradeSlotAt(0);
	auto* Target = Buyer->GetBackpackSlotAt(1);
	auto* Foreign = Other->GetBackpackSlotAt(1);
	if (!TestTrue(TEXT("商品和目标格有效"), Goods && Goods->GetItem() && Target && Foreign && !Target->GetItem() && !Foreign->GetItem())) return false;
	TestFalse(TEXT("禁止将商品放入他人背包"), Trade->BuyTradeSlotToBackpackSlot(Goods, Foreign, Buyer));
	TestFalse(TEXT("禁止超卖"), Trade->BuyTradeSlotCount(Goods, Buyer, 4));
	if (!TestTrue(TEXT("交易失败余额和库存不变"), Buyer->GetGoldCount() == 50 && Goods->GetItem()
		&& Goods->GetItem()->ItemCount() == 3 && !Foreign->GetItem())) return false;
	const int32 Cost = ULxTradeContainerInteractionComponent::CalculateStackTotalPrice(5, 3, Trade->GetTradeItemValueRate());
	if (!TestTrue(TEXT("买入指定格且结清库存"), Cost > 0 && Trade->BuyTradeSlotToBackpackSlot(Goods, Target, Buyer)
		&& Target->GetItem() && Target->GetItem()->ItemCount() == 3 && !Goods->GetItem() && Buyer->GetGoldCount() == 50 - Cost)) return false;
	TestFalse(TEXT("禁止出售他人的物品"), Trade->SellBackpackSlot(Target, Other));
	TestTrue(TEXT("卖回整组，按收购价返还金币"), Trade->SellBackpackSlot(Target, Buyer)
		&& !Target->GetItem() && Buyer->GetGoldCount() == 50 - Cost + 15 && Other->GetGoldCount() == 0);
	Trade->ShutdownInteractionFeature();
	return true;
}
#endif
