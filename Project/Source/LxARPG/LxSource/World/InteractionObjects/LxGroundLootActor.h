#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxGroundLootActor.generated.h"

class ALxBaseCharacter;
class UDataTable;
class ULevel;
class ULxInteractableComponent;
class ULxItemSlotData;
class UMaterialInterface;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/** 一次掉落的起点和主机时间。起点相对已贴地的拾取 Actor。 */
USTRUCT()
struct FLxGroundLootLaunch
{
	GENERATED_BODY()

	/** 起飞点相对落点的可视位移。 */
	UPROPERTY()
	FVector_NetQuantize10 OriginOffset = FVector::ZeroVector;

	/** 服务端开始弹出的时间（秒）。负值表示直接显示已落地的状态。 */
	UPROPERTY()
	double StartSeconds = -1.00;

	/** 本批第一堆物品在落地时播放原有音效。 */
	UPROPERTY()
	bool bPlayLandingSound = false;
};

/** 共用地面物品。运行时物品弹出后悬浮，关卡摆放款使用静态外观。 */
UCLASS(Blueprintable, meta=(DisplayName="地面物品"), HideCategories=(Input, HLOD, Replication, Actor, Cooking, DataLayers))
class LXARPG_API ALxGroundLootActor : public AActor
{
	GENERATED_BODY()

public:
	/** 创建可拾取网格、光柱和标准交互入口。 */
	ALxGroundLootActor();

	/** 按数组顺序逐帧散落地面物品，数量应由调用方按单堆上限拆分。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="物品|地面掉落", meta=(DisplayName="排队生成地面掉落"))
	static void QueueDrops(AActor* Source, const TArray<FLxItemQuote>& Drops);

	/** 执行队列中的一堆宝箱掉落，并绑定其持久槽位。读档直接恢复落地外观。 */
	static ALxGroundLootActor* SpawnDrop(AActor& Source, const FLxItemQuote& Item, int32 DropIndex,
		int32 DropCount, bool bPlayDropSound, ULxItemSlotData* PersistentSlot, bool bAnimateDrop);

	/** 返回入口展示和客户端容量预检使用的物品引用。 */
	const FLxItemQuote& GetPickupItem() const { return PickupItem; }

	/** 在主机上把当前物品原子转入角色背包。 */
	bool TransferToBackpack(const ALxBaseCharacter& Character);

	/** 初始化范围与可视表现。 */
	virtual void BeginPlay() override;

	/** 给实例绑定类默认对象上的共享交互树，供两端按稳定路径引用。 */
	virtual void PostInitializeComponents() override;

	/** 在放置关卡物品时预览已指定的网格。 */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** 只更新本地网格的弹出及悬浮表现。 */
	virtual void Tick(float DeltaSeconds) override;

	/** 让客户端接收主机创建的物品种类和掉落表现。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** 使用入队时保存的坐标贴地生成物品，怪物移除后仍可完成同一关卡内的请求。 */
	static ALxGroundLootActor* SpawnDropAt(UWorld& World, ULevel& Level, const FTransform& SourceTransform,
		const AActor* FloorTraceIgnoredActor, const FLxItemQuote& Item, int32 DropIndex, int32 DropCount,
		bool bPlayDropSound, ULxItemSlotData* PersistentSlot, bool bAnimateDrop);

	/** 支持直接摆放的静态物品，也作为动态掉落对外公开的物品和数量。 */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_PickupPresentation, Category="地面物品", meta=(DisplayName="拾取物品"))
	FLxItemQuote PickupItem;

	/** 关卡摆放或特殊物品可指定准确模型。 */
	UPROPERTY(EditAnywhere, Category="地面物品", meta=(DisplayName="物品模型"))
	TObjectPtr<UStaticMesh> ItemMeshOverride;

	/** 玩家胶囊体进入后由统一交互入口发现。 */
	UPROPERTY(VisibleAnywhere, Category="地面物品", meta=(DisplayName="拾取范围"))
	TObjectPtr<USphereComponent> PickupRange;

	/** 由物品分类或实际装备网格驱动。 */
	UPROPERTY(VisibleAnywhere, Category="地面物品", meta=(DisplayName="物品网格"))
	TObjectPtr<UStaticMeshComponent> ItemMesh;

	/** 两个交叉的软边光柱面片，保证不同角度可见。 */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> BeamPanels;

	/** 复用物品传递及现有交互范围、入口和联机请求。 */
	UPROPERTY(VisibleAnywhere, Category="地面物品", meta=(DisplayName="拾取交互"))
	TObjectPtr<ULxInteractableComponent> Interaction;

	/** 仅运行时创建的掉落启用悬浮、光柱和落地音。 */
	UPROPERTY(ReplicatedUsing=OnRep_PickupPresentation)
	bool bDropped = false;

	/** 仅在生成时复制一次，客户端按主机时间追上同一条轨迹。 */
	UPROPERTY(ReplicatedUsing=OnRep_PickupPresentation)
	FLxGroundLootLaunch Launch;

	/** 当前本机是否已切入落地表现，避免每帧重复设置光柱。 */
	bool bShowingLanding = false;

	/** 当前客户端已处理过这次落地声音。 */
	bool bHandledDropSound = false;

	/** 防止提交背包刷新时重复拾取同一掉落。 */
	bool bTransferring = false;

	/** 掉落是否引用宝箱保存的真实物品槽位。 */
	bool bUsesPersistentSlot = false;

	/** 击破宝箱后，物品原来的实例和槽位由宝箱持久化。 */
	TWeakObjectPtr<ULxItemSlotData> SourceSlot;

	/** 供不同物品类型缺少专用模型时使用的药瓶。 */
	UPROPERTY()
	TObjectPtr<UStaticMesh> PotionMesh;

	/** 材料及无独立模型的物品使用小包裹外观。 */
	UPROPERTY()
	TObjectPtr<UStaticMesh> BundleMesh;

	/** 货币的低矮圆形模型。 */
	UPROPERTY()
	TObjectPtr<UStaticMesh> CoinMesh;

	/** 矿石和晶体采用有切面的矿物模型。 */
	UPROPERTY()
	TObjectPtr<UStaticMesh> OreMesh;

	/** 掉落物使用独立的稀有度光柱材质。 */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> BeamMaterial;

	/** 沿用背包和提示框已经配置的稀有度颜色。 */
	UPROPERTY()
	TObjectPtr<UDataTable> RarityTable;

	/** 怪物和宝箱共用的落地提示音。 */
	UPROPERTY()
	TObjectPtr<USoundBase> DropSound;

	/** 网格原点对齐、应用稀有度并同步当前掉落阶段。 */
	UFUNCTION()
	void OnRep_PickupPresentation();

	/** 按主机时间更新视觉轨迹，碰撞和拾取根节点始终位于落点。 */
	void UpdateDropMotion();
};
