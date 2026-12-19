#if WITH_DEV_AUTOMATION_TESTS
#include "LxGroundLootSmoke.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxSource/Systems/SaveSystem/LxSaveProfileStore.h"
#include "LxSource/World/InteractionObjects/LxChestInteractionActor.h"
#include "LxSource/World/InteractionObjects/LxGroundLootActor.h"
#include "LxSource/World/InteractionObjects/LxInteractiveUnitComponent.h"
#include "LxSource/World/Spawn/LxActorSpawnQueueSubsystem.h"

namespace
{
	/** 架构试验场真实摆放的石匣存档身份。 */
	FGameplayTag ChestID()
	{
		return FGameplayTag::RequestGameplayTag(TEXT("存档.交互对象.架构试验场.石砌藏物匣"), false);
	}

	/** 通过确定的存档身份选择真实宝箱。 */
	ALxChestInteractionActor* FindChest(UWorld& World)
	{
		for (TActorIterator<ALxChestInteractionActor> It(&World); It; ++It)
			if (ChestID().IsValid() && It->InteractionFunctions->InteractionIDTag == ChestID()) return *It;
		return nullptr;
	}

	/** 采集同一个场景中仍可拾取的世界对象。 */
	TArray<ALxGroundLootActor*> GetDrops(UWorld& World)
	{
		TArray<ALxGroundLootActor*> Drops;
		for (TActorIterator<ALxGroundLootActor> It(&World); It; ++It)
			if (It->GetPickupItem().ItemCount > 0) Drops.Add(*It);
		return Drops;
	}

	/** 对比物品类型、数量以及世界坐标，正常网络量化误差在匹配时容许。 */
	FString DescribeDrop(const ALxGroundLootActor& Drop)
	{
		const FLxItemQuote& Item = Drop.GetPickupItem();
		return FString::Printf(TEXT("%s|%d|%s"), *Item.ItemIDTag.ToString(), Item.ItemCount, *Drop.GetActorLocation().ToString());
	}

	/** 在另一端按物品与位置定位同一个地面对象。 */
	ALxGroundLootActor* FindDrop(const TArray<ALxGroundLootActor*>& Drops, const FString& Description)
	{
		TArray<FString> Fields;
		Description.ParseIntoArray(Fields, TEXT("|"), false);
		FVector Position;
		if (Fields.Num() != 3 || !Position.InitFromString(Fields[2])) return nullptr;
		for (ALxGroundLootActor* Drop : Drops)
		{
			const FLxItemQuote& Item = Drop->GetPickupItem();
			if (Item.ItemIDTag.ToString() == Fields[0] && Item.ItemCount == FCString::Atoi(*Fields[1])
				&& FVector::DistSquared(Position, Drop->GetActorLocation()) <= FMath::Square(0.05 * 100.00)) return Drop;
		}
		return nullptr;
	}

	/** 只比较恢复后的物品身份和数量，允许剩余物重新分布。 */
	FString GetDropInventory(const TArray<ALxGroundLootActor*>& Drops)
	{
		TArray<FString> Rows;
		for (const ALxGroundLootActor* Drop : Drops)
			Rows.Add(FString::Printf(TEXT("%s|%d"), *Drop->GetPickupItem().ItemIDTag.ToString(), Drop->GetPickupItem().ItemCount));
		Rows.Sort();
		return FString::Join(Rows, TEXT("\n"));
	}

	/** 验证客户端收到网格、光柱和入口配置。 */
	bool HasPickupPresentation(const ALxGroundLootActor& Drop)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Drop);
		int32 VisibleMeshes = 0;
		for (const UStaticMeshComponent* Mesh : Meshes)
			if (Mesh->GetStaticMesh() && Mesh->IsVisible()) ++VisibleMeshes;
		const ULxInteractableComponent* Provider = Drop.FindComponentByClass<ULxInteractableComponent>();
		const TArray<ULxInteractionNode*> Roots = Provider ? Provider->GetRootInteractionNodes() : TArray<ULxInteractionNode*>();
		return VisibleMeshes == 3 && Roots.Num() == 1 && Roots[0]->GetInteractionFeature()
			&& Roots[0]->GetPromptText().ToString().EndsWith(FString::Printf(TEXT("×%d"), Drop.GetPickupItem().ItemCount));
	}

	/** 计算某个角色背包中物品的实际数量。 */
	int64 CountItem(const ALxPlayerController& Controller, FGameplayTag Item)
	{
		const ALxPlayerCharacter* Player = Cast<ALxPlayerCharacter>(Controller.GetPawn());
		ULxCharacterDataTransactionComponent* Bag = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		int64 Count = 0;
		if (Bag)
			for (ULxItemSlotData* Slot : Bag->GetAllItems())
				if (Slot && Slot->IsValid() && Slot->GetItem()->ItemIDTag() == Item) Count += Slot->GetItem()->ItemCount();
		return Count;
	}

	/** 通过服务端传送让两名玩家都进入实际拾取检测范围。 */
	void Approach(ALxPlayerController& Controller, const ALxGroundLootActor& Drop, double OffsetMeters)
	{
		if (ALxPlayerCharacter* Pawn = Cast<ALxPlayerCharacter>(Controller.GetPawn()))
		{
			Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
		const FVector Position = Drop.GetActorLocation() + FVector(0.00, OffsetMeters * 100.00,
			Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Pawn->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		if (!Controller.IsLocalController()) Controller.ClientSetLocation(Position, Pawn->GetActorRotation());
			Pawn->ForceNetUpdate();
		}
	}

	/** 取得正常拾取选项，继续使用玩家范围检测和项目的权威物品传递请求。 */
	bool Pickup(ALxPlayerController& Controller, ALxGroundLootActor& Drop, bool bSubmit)
	{
		const ALxPlayerCharacter* Pawn = Cast<ALxPlayerCharacter>(Controller.GetPawn());
		ULxPlayerInteractionModule* Player = Pawn ? FLxCharacterTestAccess::Interaction(Pawn) : nullptr;
		ULxInteractableComponent* Provider = Drop.FindComponentByClass<ULxInteractableComponent>();
		if (!Player || !Provider || !Player->IsInteractableComponentInRange(Provider)) return false;
		const TArray<ULxInteractionNode*> Nodes = Provider->GetRootInteractionNodes();
		if (Nodes.Num() != 1 || !Nodes[0]->IsNodeInteractable(Player)) return false;
		if (!bSubmit) return true;
		FLxInteractionOption Option;
		Option.SourceInteractionComponent = Provider;
		Option.InteractionNode = Nodes[0];
		Option.InteractionType = ELxInteractionActionType::ItemTransfer;
		return Player->ActivateInteractionOption(Option);
	}

	/** 让两个输入同时到达同一个真实掉落，即使主机的本地输入先完成。 */
	void SetRaceLatency(UWorld& World)
	{
#if DO_ENABLE_NET_TEST
		if (UNetDriver* Driver = World.GetNetDriver())
		{
			FPacketSimulationSettings Settings;
			Settings.PktLag = 220;
			Driver->SetPacketSimulationSettings(Settings);
		}
#endif
	}

	/** 把地面库存对应的存档槽位和装备身份转成可跨进程比较的记录。 */
	FString DescribeChestRecord(const FLxInteractionFeatureSaveRecord& Record)
	{
		if (!Record.bChestBroken || !Record.bChestLootGenerated || Record.ItemSlots.IsEmpty()) return FString();
		TArray<FString> Rows;
		for (const FLxInteractionItemSaveRecord& Item : Record.ItemSlots)
			Rows.Add(FString::Printf(TEXT("%d|%s|%d|%s"), Item.SlotIndex, *Item.ItemIDTag.ToString(),
				Item.ItemCount, *Item.EquipmentInstanceID.ToString()));
		Rows.Sort();
		return FString::Join(Rows, TEXT("\n"));
	}

	/** 通过宝箱正式存档入口采集当前仍留在地面的实例。 */
	FString CaptureChest(const ALxChestInteractionActor& Chest)
	{
		for (const ULxInteractionActionComponentBase* Feature : Chest.InteractionFunctions->GetInteractionFeatures())
			if (const auto* Loot = Cast<ULxTreasureChestInteractionComponent>(Feature))
			{
				FLxInteractionFeatureSaveRecord Record;
				if (Loot->CapturePersistentData(Record)) return DescribeChestRecord(Record);
			}
		return FString();
	}
}

bool FLxGroundLootSmoke::Initialize()
{
	bReload = FParse::Param(FCommandLine::Get(), TEXT("LxLootSmokeReload"));
	return FParse::Value(FCommandLine::Get(), TEXT("LxLootSmokeDir="), Directory) && FPaths::DirectoryExists(Directory);
}

bool FLxGroundLootSmoke::Write(const TCHAR* Name, const FString& Value) const
{
	const FString Path = Directory / Name;
	const FString Temporary = Path + TEXT(".tmp");
	return FFileHelper::SaveStringToFile(Value, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& IFileManager::Get().Move(*Path, *Temporary, true);
}

bool FLxGroundLootSmoke::Read(const TCHAR* Name, FString& Value) const
{
	const FString Path = Directory / Name;
	return IFileManager::Get().FileExists(*Path) && FFileHelper::LoadFileToString(Value, *Path);
}

TOptional<bool> FLxGroundLootSmoke::TickHost(UWorld& World, ALxPlayerController& Host, ULxMainMenuSubsystem& Menu, FString& Detail)
{
	ALxChestInteractionActor* Chest = FindChest(World);
	if (!Chest)
	{
		Detail = TEXT("架构试验场未找到具有稳定存档 ID 的石砌藏物匣。");
		return false;
	}
	if (bReload)
	{
		if (const auto* Queue = World.GetSubsystem<ULxActorSpawnQueueSubsystem>(); Queue && Queue->IsTickable()) return {};
		FString ExpectedDrops, ExpectedRecord;
		const bool bMatched = Read(TEXT("reload-items.txt"), ExpectedDrops) && Read(TEXT("reload-chest.txt"), ExpectedRecord)
			&& GetDropInventory(GetDrops(World)) == ExpectedDrops && CaptureChest(*Chest) == ExpectedRecord;
		Detail = bMatched ? TEXT("新主机进程读档恢复了准确的宝箱破坏状态、剩余物品和装备身份。")
			: FString::Printf(TEXT("回读不符。实际地面物品：%s，实际宝箱存档：%s。"), *GetDropInventory(GetDrops(World)), *CaptureChest(*Chest));
		return bMatched;
	}

	ALxPlayerController* Guest = nullptr;
	for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
		if (auto* Candidate = Cast<ALxPlayerController>(It->Get()); Candidate && !Candidate->IsLocalController() && Candidate->GetPawn())
		{ Guest = Candidate; break; }
	if (!Guest && Step < 5) return {};
	if (Step == 0)
	{
		if (LootStartedAt <= 0.00)
		{
			UClass* Class = LoadClass<ALxAICharacter>(nullptr, TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/宝箱怪/普通宝箱怪.普通宝箱怪_C"));
			ALxAICharacter* Monster = Class ? World.SpawnActor<ALxAICharacter>(Class,
				Chest->GetActorLocation() + FVector(0.00, 6.50 * 100.00, 1.10 * 100.00), FRotator::ZeroRotator) : nullptr;
			if (!Monster)
			{
				Detail = TEXT("无法创建普通宝箱怪测试实例。");
				return false;
			}
			Monster->FindComponentByClass<ULxCharacterDataTransactionComponent>()->SetCharacterDead();
			UGameplayStatics::ApplyDamage(Chest, 1000.00f, &Host, Host.GetPawn(), nullptr);
			LootStartedAt = FPlatformTime::Seconds();
		}
		if (const auto* Queue = World.GetSubsystem<ULxActorSpawnQueueSubsystem>(); Queue && Queue->IsTickable()) return {};
		const TArray<ALxGroundLootActor*> AllDrops = GetDrops(World);
		int32 MonsterCount = 0;
		int32 ChestCount = 0;
		for (ALxGroundLootActor* Drop : AllDrops)
		{
			if (FVector::DistSquared2D(Chest->GetActorLocation(), Drop->GetActorLocation()) < FMath::Square(2.50 * 100.00))
			{
				if (!ChestTarget.IsValid()) ChestTarget = Drop;
				++ChestCount;
			}
			else
			{
				if (Drop->GetPickupItem().ItemIDTag == LxTag_Item_Material_Currency_Gold) MonsterTarget = Drop;
				++MonsterCount;
			}
		}
		if (!MonsterTarget.IsValid() || !ChestTarget.IsValid() || MonsterCount < 2 || ChestCount < 2)
		{
			if (FPlatformTime::Seconds() - LootStartedAt < 4.00) return {};
			Detail = TEXT("怪物和宝箱都必须产生足量的实际掉落实例。");
			return false;
		}
		TArray<FString> Descriptions;
		for (const ALxGroundLootActor* Drop : AllDrops) Descriptions.Add(DescribeDrop(*Drop));
		GuestGoldBefore = CountItem(*Guest, LxTag_Item_Material_Currency_Gold);
		Approach(*Guest, *MonsterTarget, 0.00);
		if (!Write(TEXT("monster-target.txt"), DescribeDrop(*MonsterTarget))
			|| !Write(TEXT("initial-drops.txt"), FString::Join(Descriptions, TEXT("\n"))))
		{
			Detail = TEXT("无法发布初始掉落快照。");
			return false;
		}
		++Step;
		UE_LOG(LogTemp, Display, TEXT("LOOT_SMOKE_HOST 怪物 %d 堆，宝箱 %d 堆。"), MonsterCount, ChestCount);
	}
	FString Message;
	if (Step == 1 && Read(TEXT("guest-monster-picked.txt"), Message) && !MonsterTarget.IsValid())
	{
		const int64 Delta = CountItem(*Guest, LxTag_Item_Material_Currency_Gold) - GuestGoldBefore;
		if (Delta != FCString::Atoi(*Message))
		{
			Detail = TEXT("访客拾取的怪物掉落未正确进入其服务端背包。");
			return false;
		}
		const FLxItemQuote& RaceItem = ChestTarget->GetPickupItem();
		RaceItemID = RaceItem.ItemIDTag;
		RaceQuantity = RaceItem.ItemCount;
		HostBefore = CountItem(Host, RaceItemID);
		GuestBefore = CountItem(*Guest, RaceItemID);
		Approach(Host, *ChestTarget, -0.29);
		Approach(*Guest, *ChestTarget, 0.29);
		SetRaceLatency(World);
		if (!Write(TEXT("race-target.txt"), DescribeDrop(*ChestTarget))) return false;
		++Step;
	}
	if (Step == 2 && Read(TEXT("guest-ready.txt"), Message) && ChestTarget.IsValid() && Pickup(Host, *ChestTarget, false))
	{
		AttemptAt = FPlatformTime::Seconds() + 0.75;
		if (!Write(TEXT("race-time.txt"), FString::Printf(TEXT("%.6f"), AttemptAt))) return false;
		++Step;
	}
	if (Step == 3 && FPlatformTime::Seconds() >= AttemptAt)
	{
		if (!ChestTarget.IsValid() || !Pickup(Host, *ChestTarget, true))
		{
			Detail = TEXT("主机没有通过正常交互入口成功提交抢拾。");
			return false;
		}
		++Step;
	}
	if (Step == 4 && FPlatformTime::Seconds() >= AttemptAt + 1.00 && Read(TEXT("guest-race-submitted.txt"), Message))
	{
		const int64 HostDelta = CountItem(Host, RaceItemID) - HostBefore;
		const int64 GuestDelta = CountItem(*Guest, RaceItemID) - GuestBefore;
		if (ChestTarget.IsValid() || HostDelta + GuestDelta != RaceQuantity || (HostDelta && GuestDelta))
		{
			Detail = FString::Printf(TEXT("两端抢拾数量错误：主机 %+lld，访客 %+lld，应只增加 %d。"), HostDelta, GuestDelta, RaceQuantity);
			return false;
		}
		if (!Write(TEXT("race-guest-delta.txt"), FString::Printf(TEXT("%lld"), GuestDelta))) return false;
		UE_LOG(LogTemp, Display, TEXT("LOOT_SMOKE_HOST 抢拾 %s ×%d，主机 %+lld，访客 %+lld。"),
			*RaceItemID.ToString(), RaceQuantity, HostDelta, GuestDelta);
		++Step;
	}
	if (Step == 5 && Read(TEXT("guest-race-checked.txt"), Message))
	{
		auto* Global = World.GetGameInstance()->GetSubsystem<ULxGameInstanceSubsystem>();
		const FString ExpectedRecord = CaptureChest(*Chest);
		if (!Global || ExpectedRecord.IsEmpty() || !Global->RequestSaveGame())
		{
			Detail = TEXT("无法把击破宝箱的剩余物品保存到隔离地图档。");
			return false;
		}
		FString Prefix;
		FParse::Value(FCommandLine::Get(), TEXT("LxMenuSavePrefix="), Prefix);
		if (const auto* Account = World.GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>(); Account && Account->IsLoggedIn())
			Prefix += TEXT("_Account_") + Account->GetAccountID();
		ULxSaveProfileStore* Store = NewObject<ULxSaveProfileStore>();
		const ULxGameSaveData* Saved = Store->Initialize(Prefix, 0, FString()) ? Store->ReadWorld(Menu.GetSelectedWorldID()) : nullptr;
		const FLxInteractionSaveRecord* SavedChest = Saved ? Saved->Interactions.Find(ChestID()) : nullptr;
		if (!SavedChest || SavedChest->Features.Num() != 1 || DescribeChestRecord(SavedChest->Features.CreateConstIterator().Value()) != ExpectedRecord)
		{
			Detail = TEXT("磁盘地图快照不包含预期的宝箱剩余槽位和装备身份。");
			return false;
		}
		TArray<ALxGroundLootActor*> ChestDrops;
		for (ALxGroundLootActor* Drop : GetDrops(World))
			if (FVector::DistSquared2D(Chest->GetActorLocation(), Drop->GetActorLocation()) < FMath::Square(2.50 * 100.00)) ChestDrops.Add(Drop);
		if (ChestDrops.IsEmpty() || !Write(TEXT("reload-items.txt"), GetDropInventory(ChestDrops))
			|| !Write(TEXT("reload-chest.txt"), ExpectedRecord)) return false;
		Detail = FString::Printf(TEXT("双方请求已提交且总计只入包 %d，磁盘保存 %d 堆宝箱剩余物。"), RaceQuantity, ChestDrops.Num());
		return true;
	}
	return {};
}

TOptional<bool> FLxGroundLootSmoke::TickGuest(UWorld& World, ALxPlayerController& Guest, FString& Detail)
{
	FString Message;
	if (Step == 0 && Read(TEXT("initial-drops.txt"), Message))
	{
		TArray<FString> Descriptions;
		Message.ParseIntoArrayLines(Descriptions);
		const TArray<ALxGroundLootActor*> Drops = GetDrops(World);
		if (Drops.Num() != Descriptions.Num()) return {};
		for (const FString& Description : Descriptions)
		{
			const ALxGroundLootActor* Drop = FindDrop(Drops, Description);
			if (!Drop || !HasPickupPresentation(*Drop)) return {};
		}
		FString Target;
		if (!Read(TEXT("monster-target.txt"), Target)) return {};
		MonsterTarget = FindDrop(Drops, Target);
		if (!MonsterTarget.IsValid() || !Pickup(Guest, *MonsterTarget, false)) return {};
		const int32 Quantity = MonsterTarget->GetPickupItem().ItemCount;
		GuestGoldBefore = CountItem(Guest, LxTag_Item_Material_Currency_Gold);
		if (!Pickup(Guest, *MonsterTarget, true) || !Write(TEXT("monster-quantity.txt"), FString::FromInt(Quantity))) return false;
		UE_LOG(LogTemp, Display, TEXT("LOOT_SMOKE_GUEST 确认 %d 堆掉落的名称、数量、位置、网格和光柱复制。"), Drops.Num());
		++Step;
	}
	if (Step == 1 && !MonsterTarget.IsValid() && Read(TEXT("monster-quantity.txt"), Message))
	{
		const int64 Delta = CountItem(Guest, LxTag_Item_Material_Currency_Gold) - GuestGoldBefore;
		if (Delta != FCString::Atoi(*Message)) return {};
		if (!Write(TEXT("guest-monster-picked.txt"), Message)) return false;
		++Step;
	}
	if (Step == 2 && Read(TEXT("race-target.txt"), Message))
	{
		ChestTarget = FindDrop(GetDrops(World), Message);
		if (!ChestTarget.IsValid() || !Pickup(Guest, *ChestTarget, false)) return {};
		RaceItemID = ChestTarget->GetPickupItem().ItemIDTag;
		GuestBefore = CountItem(Guest, RaceItemID);
		SetRaceLatency(World);
		if (!Write(TEXT("guest-ready.txt"), TEXT("准备完成"))) return false;
		++Step;
	}
	if (Step == 3 && Read(TEXT("race-time.txt"), Message) && FPlatformTime::Seconds() >= FCString::Atod(*Message))
	{
		if (!ChestTarget.IsValid() || !Pickup(Guest, *ChestTarget, true))
		{
			Detail = TEXT("访客未能在复制移除前提交自己的抢拾请求。");
			return false;
		}
		if (!Write(TEXT("guest-race-submitted.txt"), TEXT("已通过正常拾取入口提交"))) return false;
		++Step;
	}
	if (Step == 4 && !ChestTarget.IsValid() && Read(TEXT("race-guest-delta.txt"), Message))
	{
		if (CountItem(Guest, RaceItemID) - GuestBefore != FCString::Atoi64(*Message)) return {};
		if (!Write(TEXT("guest-race-checked.txt"), TEXT("背包数量和掉落移除均同步"))) return false;
		Detail = TEXT("访客核对两类掉落同步，成功拾取怪物金币并提交宝箱抢拾，最终背包与主机一致。");
		return true;
	}
	return {};
}
#endif
