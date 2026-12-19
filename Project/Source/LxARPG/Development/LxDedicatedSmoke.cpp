#if WITH_DEV_AUTOMATION_TESTS
#include "AIController.h"
#include "LxARPG/Tests/Support/LxCharacterTestAccess.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Components/BoxComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "LxSource/Model/Damage/DataType/LxDamageTags.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxSource/Model/Interaction/Logic/LxWarehouseInteractionComponent.h"
#include "LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Player/Characters/LxAICharacter.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Player/Controllers/LxAIController.h"
#include "LxSource/Player/Controllers/LxPlayerController.h"
#include "LxSource/Systems/LAN/LxLANPlayerComponent.h"
#include "LxSource/Systems/LAN/LxLANSubsystem.h"
#include "LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxSource/World/InteractionObjects/LxGroundLootActor.h"
#include "Migration/LxMigrationServiceActor.h"

namespace LxDedicatedSmoke
{
    /** 仅在显式联调参数下，由三个进程分别采集真实网络结果。 */
    struct FRun
    {
        /** 本进程身份及隔离验证目录。 */
        FString Role, Directory;
        /** 游戏连接端口。 */
        int32 Port = 0;
        /** 联调开始时间。 */
        double Started = FPlatformTime::Seconds();
        /** 服务器创建的怪物，客户端根据同一出生位置定位复制实例。 */
        TWeakObjectPtr<ALxAICharacter> Monster;
        /** 当前测试怪物的起点及受击后位置。 */
        FVector Origin{}, DeathPoint{};
        /** 记录真实导航移动、玩家掉血和测试击杀。 */
        bool bMoving = false, bDamage = false, bKilled = false;
        /** 服务器只在测试场景启动时生成一次导航，并验证真实路径跟随。 */
        bool bBuiltNavigation = false, bFollowedPath = false;
        /** 测试进程临时补齐试验场的导航范围，不改动关卡资产。 */
        bool bCreatedNavBounds = false;
        /** 每个进程独立记录角色初始血量，后续只有实际下降才计为命中。 */
        TMap<TWeakObjectPtr<ALxPlayerCharacter>, float> InitialHealth;
        /** 将实际进入、登录和离开操作各发起一次。 */
        bool bLogin = false, bJoin = false, bLeave = false;
        /** 已准备服务台仓库，或客户端已请求该仓库。 */
        bool bWarehouse = false;

        /** 写入原子标记供另两个进程比对。 */
        bool Write(const FString& Name, const FString& Detail)
        {
            const FString Path = Directory / Name;
            const FString Temp = Path + TEXT(".tmp");
            return FFileHelper::SaveStringToFile(Detail, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
                && IFileManager::Get().Move(*Path, *Temp, true);
        }

        /** 读取其他进程已经写完的标记。 */
        FString Read(const FString& Name) const
        {
            FString Result;
            FFileHelper::LoadFileToString(Result, *(Directory / Name));
            return Result;
        }

        /** 输出验收结果，退出本脚本启动的进程。 */
        bool Finish(bool bSuccess, const TCHAR* Detail)
        {
            UE_LOG(LogTemp, Display, TEXT("LX_DEDICATED_%s %s %s"), bSuccess ? TEXT("PASS") : TEXT("FAIL"), *Role, Detail);
            FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1);
            return false;
        }

        /** 对照共享生命属性的实际网络值，避免只检查动画。 */
        bool HasPlayerDamage(UWorld& World)
        {
            for (TActorIterator<ALxPlayerCharacter> It(&World); It; ++It)
            {
                FLxTypedAttributeSnapshot Snapshot;
                It->FindComponentByClass<ULxCharacterDataTransactionComponent>()->GetTypedAttributeSnapshot(Snapshot);
                for (const auto& Resource : Snapshot.ResourceAttributes)
                    if (Resource.AttributeIDTag == LxTag_Attribute_Resource_Health && Resource.ValueLimit > 0.00f && Resource.Value > 0.00f)
                    {
                        const float Initial = InitialHealth.FindOrAdd(TWeakObjectPtr<ALxPlayerCharacter>(*It), Resource.Value);
                        if (Resource.Value < Initial - 0.01f) return true;
                    }
            }
            return false;
        }

        /** 在指定怪物的掉落范围内，比较双方收到的物品和数量。 */
        FString Drops(UWorld& World, const FVector& Center) const
        {
            TArray<FString> Rows;
            for (TActorIterator<ALxGroundLootActor> It(&World); It; ++It)
            {
                const FVector Location = It->GetActorLocation();
                const auto& Item = It->GetPickupItem();
                if (Item.ItemCount > 0 && FVector::DistSquared(Location, Center) < FMath::Square(500.00))
                    Rows.Add(FString::Printf(TEXT("%s|%d"), *Item.ItemIDTag.ToString(), Item.ItemCount));
            }
            Rows.Sort();
            return FString::Join(Rows, TEXT("\n"));
        }

        /** 通过正式伤害处理让已完成实际攻击的怪物死亡。 */
        bool DefeatMonster(ALxPlayerCharacter& Player)
        {
            FLxEffectPackage Package;
            Package.SourceContext.SourceType = ELxEffectPackageSource::Other;
            Package.SourceContext.SourceActor = &Player;
            Package.TargetActor = Monster.Get();
            Package.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
            FLxDamageEffect& Effect = Package.DamageEffects.AddDefaulted_GetRef();
            Effect.TargetAttributeIDTag = LxTag_Attribute_Resource_Health;
            Effect.DamageValue = 10000.00f;
            FLxDamageValue& Value = Effect.DamageValues.AddDefaulted_GetRef();
            Value.DamageTypeTag = LxTag_CommonEffect_DamageEffect_Normal;
            Value.DamageValue = Effect.DamageValue;
            FLxDamageReceiveResult Result;
            auto* Process = Monster->FindComponentByClass<ULxCharacterDataTransactionComponent>();
            return Process && Process->ReceiveIncomingEffectPackage(Package, Result, true)
                && !Monster->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive();
        }

        /** 给缺失导航范围的测试图注册一个以出生点为中心的运行时导航区域。 */
        bool AddTestNavigationBounds(UWorld& World, UNavigationSystemV1& Navigation, const FVector& Center)
        {
            auto* Volume = World.SpawnActor<ANavMeshBoundsVolume>(Center, FRotator::ZeroRotator);
            if (!Volume) return false;
            auto* Box = NewObject<UBoxComponent>(Volume);
            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Box->SetCanEverAffectNavigation(false);
            Box->SetBoxExtent(FVector(12.00, 12.00, 3.00) * 100.00);
            Box->SetupAttachment(Volume->GetRootComponent());
            Volume->AddInstanceComponent(Box);
            Box->RegisterComponent();
            Navigation.OnNavigationBoundsUpdated(Volume);
            return Volume->GetComponentsBoundingBox(true).IsValid != 0;
        }

        /** 查找试验场服务台已绑定的真实仓库。 */
        ULxWarehouseInteractionComponent* FindWarehouse(UWorld& World) const
        {
            for (TActorIterator<ALxMigrationServiceActor> It(&World); It; ++It)
                if (It->Interaction)
                    for (auto* Feature : It->Interaction->GetInteractionFeatures())
                        if (auto* Warehouse = Cast<ULxWarehouseInteractionComponent>(Feature)) return Warehouse;
            return nullptr;
        }

        /** 在隔离世界给仓库准备一格金币，引导双方进入实际交互检查范围。 */
        bool PrepareWarehouse(UWorld& World, const TArray<ALxPlayerCharacter*>& Players)
        {
            auto* Warehouse = FindWarehouse(World);
            auto* Slot = Warehouse ? Warehouse->GetWarehouseSlotAt(0) : nullptr;
            if (!Slot) return false;
            auto* Item = ULxItemBase::CreateItemObject(Warehouse, FLxItemQuote(LxTag_Item_Material_Currency_Gold, 7));
            if (!Item || !Item->ItemIsValid()) return false;
            Slot->SetItem(Item);
            for (int32 Index = 0; Index < Players.Num(); ++Index)
            {
                ALxPlayerCharacter* Player = Players[Index];
                const FVector Position = Warehouse->GetOwner()->GetActorLocation() + FVector(Index * 100.00, -150.00, 45.00);
                Player->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
                if (auto* PC = Cast<ALxPlayerController>(Player->GetController())) PC->ClientSetLocation(Position, Player->GetActorRotation());
                Player->ForceNetUpdate();
            }
            return Write(TEXT("warehouse"), TEXT("ready"));
        }

        /** 两名玩家就绪后，使用项目现有怪物和导航网格验证追击及攻击。 */
        bool TickServer(UWorld& World)
        {
            if (World.GetNetMode() != NM_DedicatedServer) return Finish(false, TEXT("服务端进程的网络模式不是专用服务器。"));
            TArray<ALxPlayerCharacter*> Players;
            for (auto It = World.GetPlayerControllerIterator(); It; ++It)
                if (auto* Player = Cast<ALxPlayerCharacter>(It->Get()->GetPawn()); Player && Player->HasAuthority())
                    Players.Add(Player);
            if (bKilled)
            {
                const FString Result = Drops(World, DeathPoint);
                if (!Result.IsEmpty() && Read(TEXT("loot")).IsEmpty() && !Write(TEXT("loot"), Result))
                    return Finish(false, TEXT("写入服务端掉落结果失败。"));
                if (!bWarehouse && !Read(TEXT("A.loot")).IsEmpty() && !Read(TEXT("B.loot")).IsEmpty())
                {
                    if (!PrepareWarehouse(World, Players)) return Finish(false, TEXT("试验场服务台仓库不可用。"));
                    bWarehouse = true;
                }
                if (!Read(TEXT("A.done")).IsEmpty() && !Read(TEXT("B.done")).IsEmpty()
                    && !Read(TEXT("relogin-complete")).IsEmpty() && Players.IsEmpty())
                    return Finish(true, TEXT("两名玩家进场，怪物沿导航移动并真实命中，掉落一致，仓库按需返回，双方存档后离开。"));
                return true;
            }
            HasPlayerDamage(World);
            if (Players.Num() != 2) return true;
            ALxPlayerCharacter* Target = Players[0];
            if (!Monster.IsValid())
            {
                auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
                FNavLocation Destination;
                const FVector PlayerLocation = Target->GetActorLocation();
                if (Nav && !Nav->GetNavigableWorldBounds().IsValid)
                {
                    if (!bCreatedNavBounds)
                    {
                        bCreatedNavBounds = true;
                        if (!AddTestNavigationBounds(World, *Nav, PlayerLocation))
                            return Finish(false, TEXT("无法注册试验场导航范围。"));
                    }
                    return true;
                }
                if (Nav && !bBuiltNavigation)
                {
                    bBuiltNavigation = true;
                    UE_LOG(LogTemp, Display, TEXT("LX_DEDICATED_NAV_SETUP 出生位置=%s 导航范围=%s"),
                        *PlayerLocation.ToString(), *Nav->GetNavigableWorldBounds().ToString());
                    Nav->Build();
                }
                if (!Nav || !Nav->ProjectPointToNavigation(PlayerLocation, Destination, FVector(200.00, 200.00, 300.00))) return true;

                for (const FVector& Offset : {FVector(450.00, 0.00, 0.00), FVector(-450.00, 0.00, 0.00),
                    FVector(0.00, 450.00, 0.00), FVector(0.00, -450.00, 0.00)})
                {
                    FNavLocation Location;
                    if (!Nav->ProjectPointToNavigation(Destination.Location + Offset, Location, FVector(100.00, 100.00, 150.00))) continue;
                    const auto* Path = Nav->FindPathToLocationSynchronously(&World, Location.Location, Destination.Location);
                    if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength() < 300.00) continue;
                    auto* Class = LoadClass<ALxAICharacter>(nullptr,
                        TEXT("/Game/项目内容/功能资产/角色资产/怪物角色资产/宝箱怪/普通宝箱怪.普通宝箱怪_C"));
                    Origin = Location.Location + FVector(0.00, 0.00, 105.00);
                    Monster = Class ? World.SpawnActor<ALxAICharacter>(Class, Origin, (PlayerLocation - Origin).Rotation()) : nullptr;
                    if (!Monster.IsValid()) return Finish(false, TEXT("无法生成普通宝箱怪。"));
                    Monster->SpawnDefaultController();
                    if (!Write(TEXT("origin"), Origin.ToString())) return Finish(false, TEXT("写入怪物出生位置失败。"));
                    UE_LOG(LogTemp, Display, TEXT("LX_DEDICATED_NAV_ROUTE %.2f 米"), Path->GetPathLength() / 100.00);
                    break;
                }
                return true;
            }
            auto* AI = Cast<ALxAIController>(Monster->GetController());
            if (!AI) return Finish(false, TEXT("怪物未取得项目 AI 控制器。"));
            AI->ReportPerceivedTarget(Target, ELxAIPerceptionSource::Sight, true);
            bFollowedPath |= AI->GetMoveStatus() == EPathFollowingStatus::Moving;
            bMoving |= bFollowedPath && FVector::DistSquared2D(Origin, Monster->GetActorLocation()) > FMath::Square(75.00);
            bDamage |= HasPlayerDamage(World);
            if (bMoving && bDamage && !Read(TEXT("A.combat")).IsEmpty() && !Read(TEXT("B.combat")).IsEmpty())
            {
                DeathPoint = Monster->GetActorLocation();
                if (!DefeatMonster(*Target)) return Finish(false, TEXT("正式伤害流程未使怪物死亡。"));
                if (!Write(TEXT("death"), DeathPoint.ToString())) return Finish(false, TEXT("写入怪物死亡位置失败。"));
                bKilled = true;
            }
            return true;
        }

        /** 使用正常账号登录和直连入口，并比对所收到的生命、坐标、掉落。 */
        bool TickClient(UWorld& World)
        {
            auto* GI = World.GetGameInstance();
            auto* Account = GI->GetSubsystem<ULxAccountSyncSubsystem>();
            auto* LAN = GI->GetSubsystem<ULxLANSubsystem>();
            if (bLeave && !LAN->IsRemoteSession())
            {
                if (!LAN->HasDedicatedSaveConfirmation()) return Finish(false, TEXT("断开前未收到专用服存档确认。"));
                if (!Write(Role + TEXT(".done"), TEXT("saved"))) return Finish(false, TEXT("写入客户端离场结果失败。"));
                return Finish(true, TEXT("已收到怪物追击、伤害及掉落，按需收到仓库库存并收到保存确认。"));
            }
            if (!bLogin)
            {
                const FString Password = FPlatformMisc::GetEnvironmentVariable(TEXT("LX_DEDICATED_SMOKE_PASSWORD"));
                if (Password.IsEmpty()) return Finish(false, TEXT("没有提供隔离账号的临时密码。"));
                bLogin = true;
                Account->Login(TEXT("dedicated-smoke-") + Role.ToLower(), Password);
            }
            if (!bJoin && Account->IsLoggedIn()) bJoin = LAN->JoinLocalDedicatedServer(Port);
            auto* PC = Cast<ALxPlayerController>(GI->GetFirstLocalPlayerController());
            if (World.GetNetMode() != NM_Client || !PC || !PC->GetPawn() || !LAN->IsDedicatedSession()) return true;

            if (!Monster.IsValid() && !bMoving && Origin.InitFromString(Read(TEXT("origin"))))
                for (TActorIterator<ALxAICharacter> It(&World); It; ++It)
                    if (It->GetClass()->GetName() == TEXT("普通宝箱怪_C")
                        && FVector::DistSquared2D(Origin, It->GetActorLocation()) < FMath::Square(550.00))
                    { Monster = *It; break; }
            bMoving |= Monster.IsValid() && FVector::DistSquared2D(Origin, Monster->GetActorLocation()) > FMath::Square(75.00);
            bDamage |= HasPlayerDamage(World);
            if (bMoving && bDamage && Read(Role + TEXT(".combat")).IsEmpty()
                && !Write(Role + TEXT(".combat"), TEXT("move and damage"))) return Finish(false, TEXT("写入战斗结果失败。"));

            const FString Expected = Read(TEXT("loot"));
            if (!Expected.IsEmpty() && Read(Role + TEXT(".loot")).IsEmpty()
                && DeathPoint.InitFromString(Read(TEXT("death"))) && Drops(World, DeathPoint) == Expected)
                if (!Write(Role + TEXT(".loot"), TEXT("matched"))) return Finish(false, TEXT("写入客户端掉落结果失败。"));

            auto* Warehouse = !Read(TEXT("warehouse")).IsEmpty() ? FindWarehouse(World) : nullptr;
            auto* Pawn = Cast<ALxPlayerCharacter>(PC->GetPawn());
            auto* Interaction = Pawn ? FLxCharacterTestAccess::Interaction(Pawn) : nullptr;
            auto* Slot = Warehouse ? Warehouse->GetWarehouseSlotAt(0) : nullptr;
            if (!bWarehouse && Slot && Interaction && Interaction->IsInteractableComponentInRange(Warehouse->GetInteractableComponent()))
            {
                if (Slot->GetItem()) return Finish(false, TEXT("打开前收到了仓库库存。"));
                bWarehouse = true;
                PC->WatchDedicatedWarehouse(Warehouse);
            }
            if (!bLeave && bWarehouse && Slot && Slot->GetItem()
                && Slot->GetItem()->ItemIDTag() == LxTag_Item_Material_Currency_Gold && Slot->GetItem()->ItemCount() == 7)
            {
                auto* Connection = PC->FindComponentByClass<ULxLANPlayerComponent>();
                if (!Connection) return Finish(false, TEXT("缺少角色连接组件。"));
                bLeave = true;
                Connection->ServerRequestLeave();
            }
            return true;
        }

        /** 在专用服务器及客户端的真实游戏世界开始后执行验收。 */
        bool Tick(float)
        {
            if (FPlatformTime::Seconds() - Started > 180.00)
            {
                UE_LOG(LogTemp, Error, TEXT("LX_DEDICATED_TIMEOUT %s login=%d join=%d move=%d damage=%d killed=%d leave=%d"),
                    *Role, bLogin, bJoin, bMoving, bDamage, bKilled, bLeave);
                return Finish(false, TEXT("联调超时。"));
            }
            if (GEngine)
                for (const auto& Context : GEngine->GetWorldContexts())
                    if (auto* World = Context.World(); World && World->IsGameWorld() && World->HasBegunPlay() && World->GetGameInstance())
                        return Role == TEXT("Server") ? TickServer(*World) : TickClient(*World);
            return true;
        }
    };

    /** 游戏模块启动时注册显式测试，普通运行不启用。 */
    void Initialize()
    {
        static FRun Run;
        const TCHAR* Command = FCommandLine::Get();
        if (FParse::Value(Command, TEXT("LxDedicatedSmokeRole="), Run.Role)
            && (Run.Role == TEXT("Server") || Run.Role == TEXT("A") || Run.Role == TEXT("B"))
            && FParse::Value(Command, TEXT("LxDedicatedSmokeDir="), Run.Directory)
            && FParse::Value(Command, TEXT("LxDedicatedSmokePort="), Run.Port)
            && IFileManager::Get().DirectoryExists(*Run.Directory))
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(&Run, &FRun::Tick), 0.10f);
    }
}
#endif
