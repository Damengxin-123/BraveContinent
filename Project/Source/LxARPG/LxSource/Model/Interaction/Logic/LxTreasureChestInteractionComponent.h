#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "LxInteractionActionComponentBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxItemSaveData.h"
#include "LxTreasureChestInteractionComponent.generated.h"

class ULxCharacterDataTransactionComponent;
class ULxItemBase;
class ULxItemSlotData;
class ULxItemTransferTicket;
class USoundBase;
class ALxGroundLootActor;

/** 一次复制完整的搜索进度，未搜到的格子只发送空记录。 */
USTRUCT()
struct FLxChestSearchSnapshot
{
	GENERATED_BODY()

	/** 是否已首次打开或破坏。 */
	UPROPERTY()
	bool bGenerated = false;

	/** 服务器已经展示的格子数。 */
	UPROPERTY()
	int32 RevealedSlots = 0;

	/** 当前格开始搜索的服务器世界时间（秒）。 */
	UPROPERTY()
	double SearchStartTime = 0.0;

	/** 当前格的搜索时长（秒），零表示尚未开始。 */
	UPROPERTY()
	float SearchDuration = 0.f;

	/** 格子按搜索顺序排列，并保留已取走和未发现的位置。 */
	UPROPERTY()
	TArray<FLxItemSaveRecord> Slots;
};

/** 宝箱状态改变，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxTreasureChestStateChanged, ELxInteractionDataState);
/** 宝箱槽位列表改变，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxTreasureChestSlotListChanged, const TArray<ULxItemSlotData*>&);
/** 物品获取完成，仅供 C++ 监听。 */
DECLARE_MULTICAST_DELEGATE(FOnLxTreasureChestItemAcquireCompleted);

/** 只可取出的宝箱交互模块。根据功能节点配置生成宝箱槽位供 UI 展示和拖出。 */
UCLASS(Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced, DisplayName="宝箱交互模块")
class LXARPG_API ULxTreasureChestInteractionComponent : public ULxInteractionActionComponentBase
{
	GENERATED_BODY()

public:
	/** 创建宝箱模块，并声明自身为宝箱类型交互。 */
	ULxTreasureChestInteractionComponent();

	/** 应用功能节点提供的宝箱初始配置。 */
	void ApplyConfig(const FLxTreasureChestInteractionConfig& InConfig);

	/** 保存剩余槽位内容、交互状态和一次性完成标记。 */
	virtual bool CapturePersistentData(FLxInteractionFeatureSaveRecord& OutRecord) const override;

	/** 整批恢复槽位，读档期间不会触发取走物品或获取完成事件。 */
	virtual bool RestorePersistentData(const FLxInteractionFeatureSaveRecord& InRecord) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 宝箱被交互时进入交互中状态，并通知外部 UI 打开。 */
	virtual bool ExecuteInteraction_Implementation(ULxPlayerInteractionModule* PlayerInteractionComponent) override;

	/** 供服务器进入宝箱，或提交玩家确认的钥匙解锁。 */
	bool OpenForPlayer(ULxPlayerInteractionModule* Player, bool bUseKey);

	/** 取消该玩家的搜索，关闭盖子并保留进度。 */
	void CloseForPlayer(ULxPlayerInteractionModule* Player);

	/** 服务器在宝箱被击破时分配并逐项判定物品损失。 */
	void BreakChest();

	/** 需要钥匙且仍未开启。 */
	UFUNCTION(BlueprintPure, Category="交互|宝箱", DisplayName="宝箱需要解锁")
	bool NeedsUnlock() const { return RequiredKey.IsValid() && !bTreasureChestInitialized; }

	/** 读取解锁所需的材料物品 ID。 */
	UFUNCTION(BlueprintPure, Category="交互|宝箱", DisplayName="获取开箱钥匙")
	FGameplayTag GetRequiredKey() const { return RequiredKey; }

	/** 包含未搜索格子的容量。 */
	int32 GetChestSlotCount() const { return TreasureChestItemSlotList.Num(); }

	/** 已经搜索的格子数。 */
	int32 GetRevealedSlotCount() const { return RevealedSlotCount; }

	/** 根据服务端计时计算当前格的显示进度；无活动搜索时返回负值。 */
	float GetSearchProgress() const;

	/** 是否仍在等首个库存快照或逐格搜索。 */
	bool HasPendingSearch() const { return !bTreasureChestInitialized || RevealedSlotCount < GetChestSlotCount(); }

	/** 读档及外观同步时查询破坏事实。 */
	bool IsBroken() const { return bChestBroken; }
	/** 首领实际刷新时清除旧搜索、奖励与破坏状态，恢复未搜索的初始宝箱。 */
	void ResetForBossSpawn();

	/** 播放对应物品稀有度的本地搜索音效。 */
	void PlaySearchSound(ELxItemRarityType Rarity, UObject* WorldContext) const;

	/** 获取当前宝箱内物品槽位列表，宝箱 UI 使用该列表生成格子。 */
	UFUNCTION(BlueprintCallable, Category="交互|宝箱", DisplayName="获取宝箱内物品槽位列表")
	void GetTreasureChestItemSlotList(TArray<ULxItemSlotData*>& OutTreasureChestSlots) const;

	ULxItemSlotData* GetTreasureChestSlotAt(int32 SlotIndex) const;

	bool MoveTreasureChestSlotToBackpack(ULxCharacterDataTransactionComponent* BackpackComponent, int32 TreasureChestSlotIndex, int32 BackpackSlotIndex);

	/** 只读建立宝箱取出凭证，接收成功前不减少或移除原物品。 */
	UFUNCTION(BlueprintCallable, Category="交互|宝箱|安全操作", DisplayName="安全提取宝箱物品")
	ULxItemTransferTicket* BeginSafeExtractItem(int32 SlotIndex, FText& OutReason);

	/** 安全取出开始提交时，延后槽位刷新与宝箱完成判断。 */
	void BeginSafeItemBatch();

	/** 安全取出完整提交后，只发布一次库存及宝箱完成状态。 */
	void EndSafeItemBatch();

	/** 刷新宝箱物品缓存，并广播槽位列表变化。 */
	UFUNCTION(BlueprintCallable, Category="交互|宝箱", DisplayName="刷新宝箱槽位")
	void RefreshTreasureChestSlots();

	/** 设置宝箱当前交互状态，并广播状态改变事件。 */
	UFUNCTION(BlueprintCallable, Category="交互|宝箱", DisplayName="设置宝箱状态")
	void SetTreasureChestState(ELxInteractionDataState InState);

	/** 宝箱状态改变时触发，蓝图可绑定该事件播放打开、关闭、完成等表现。 */
	FOnLxTreasureChestStateChanged OnTreasureChestStateChanged;

	/** 宝箱槽位列表或槽位内容变化时触发，宝箱界面用它刷新列表。 */
	FOnLxTreasureChestSlotListChanged OnTreasureChestSlotListChanged;

	/** 宝箱内物品全部取走，或达到限定取走项目数后触发。 */
	FOnLxTreasureChestItemAcquireCompleted OnItemAcquireCompleted;

protected:
	/** 功能模块绑定到交互提供组件后初始化宝箱槽位。 */
	virtual void OnInitializeInteractionFeature_Implementation() override;

	/** 保留旧剧情节点的固定奖励配置。 */
	UPROPERTY()
	TArray<FLxItemQuote> TreasureChestItemList;

	/** 可覆盖六级搜索提示音。 */
	UPROPERTY(EditDefaultsOnly, Category="交互|宝箱|音效", DisplayName="搜索完成音效")
	TMap<ELxItemRarityType, TObjectPtr<USoundBase>> SearchSounds;

	/** 取走多少个列表项目后视为完成；0 表示需要全部取走。计数按列表项目数，不按物品数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="交互|宝箱", DisplayName="获取完成限定数量", meta=(ClampMin="0"))
	int32 AcquireCompletionLimit = 0;

	/** 当前宝箱持有的有效物品对象列表，由槽位内容自动重建。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxItemBase>> TreasureChestItems;

	/** 宝箱物品槽位列表，槽位类型固定为 TreasureChest。 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ULxItemSlotData>> TreasureChestItemSlotList;

	/** 联机客户端只接收已经搜索到的物品。 */
	UPROPERTY(ReplicatedUsing=OnRep_TreasureChestSlots)
	FLxChestSearchSnapshot ReplicatedSearch;

private:
	/** 当前宝箱的随机奖励档位。 */
	ELxItemRarityType ChestRarity = ELxItemRarityType::None;
	/** 抽取格子的下限。 */
	int32 MinLootSlots = 3;
	/** 抽取格子的上限。 */
	int32 MaxLootSlots = 6;
	/** 开锁确认消耗的材料标识。 */
	FGameplayTag RequiredKey;
	/** 已公开的槽位前缀长度。 */
	int32 RevealedSlotCount = 0;
	/** 宝箱是否被击破。 */
	bool bChestBroken = false;
	/** 与宝箱槽位关联的地面掉落对象；宝箱存档拥有对应物品。 */
	TArray<TWeakObjectPtr<ALxGroundLootActor>> BrokenLootActors;
	/** 宝箱读档、复位或退出时递增，令旧槽位对应的排队请求失效。 */
	uint32 BrokenLootRevision = 0;
	/** 当前宝箱批次尚未执行的掉落数量。 */
	int32 QueuedBrokenLootCount = 0;
	/** 为尚未领取的幸存物品生成地面拾取对象。 */
	void SpawnBrokenLoot(bool bPlaySound);
	/** 更换库存之前移除旧掉落，防止读档或换树后重复拾取。 */
	void DestroyBrokenLoot();
	/** 防止钥匙扣除回调重新进入生成流程。 */
	bool bOpening = false;
	/** 当前等候账号服务抽取物品的请求身份。 */
	FGuid PendingLootRequest;
	/** 当前开启和搜索该宝箱的角色交互模块。 */
	TWeakObjectPtr<ULxPlayerInteractionModule> SearchingPlayer;
	/** 下一格搜索计时。 */
	FTimerHandle SearchTimer;
	/** 已找到的首格之后，按稀有度继续安排搜索。 */
	void ScheduleSearch();
	/** 确认当前搜索者仍有效并公开下一格。 */
	void RevealNextSlot();
	/** 换树时移除旧模块计时。 */
	virtual void OnShutdownInteractionFeature_Implementation() override;
	/** 当前安全提交的嵌套深度，避免完成事件观察到中间库存。 */
	int32 SafeItemBatchDepth = 0;
	/** 服务器在开启或破坏后才生成本次库存。 */
	void InitializeTreasureChestSlots(bool bFromBreak, const class ALxPlayerCharacter* Player = nullptr);
	/** 将抽中的配置物品装入原有宝箱槽位并开始搜索或掉落。 */
	void ApplyChestLoot(const TArray<FLxItemQuote>& Loot, bool bFromBreak);
	/** 从槽位中重建当前有效物品缓存。 */
	void RebuildTreasureChestItemList();
	/** 广播当前宝箱槽位列表。 */
	void BroadcastTreasureChestSlotsChanged() const;
	/** 检查取走数量是否达到完成条件。 */
	void CheckAcquireCompletion();
	/** 统计已经取走的配置项数量。 */
	int32 GetTakenItemEntryCount() const;
	/** 获取宝箱完成所需的配置项数量。 */
	int32 GetAcquireCompletionTargetCount() const;
	void SyncReplicatedTreasureChestSlots();
	void ApplyReplicatedTreasureChestSlots();
	FLxItemQuote BuildItemQuoteFromSlot(ULxItemSlotData* SlotData) const;

	UFUNCTION()
	void HandleTreasureChestSlotChanged(ULxItemBase* InItemData);

	UFUNCTION()
	void OnRep_TreasureChestSlots();

	/** 是否已经完成初始槽位创建。 */
	bool bTreasureChestInitialized = false;
	/** 防止物品获取完成事件重复广播。 */
	bool bCompletionBroadcasted = false;
	/** 整批应用网络槽位时跳过中间态回调，避免尚未填充的空槽导致提前完成。 */
	bool bApplyingTreasureChestSnapshot = false;
};
