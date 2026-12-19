// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameplayTagContainer.h"
#include "Components/SlateWrapperTypes.h"
#include "LxARPG/LxSource/Model/Item/DataType/LxItemOperationTypes.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestHint.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxItemSaveData.h"
#include "LxPlayerController.generated.h"

class ALxPlayerCharacter;


class ALxBaseCharacter;
class IInputProcessor;
class SWidget;
class ULxPauseMenuWidget;
class ULxUIManager;
class AActor;
class ULxInputComponent;
class ULxPlayerChatComponent;
class ULxPlayerSystemOperateComponent;
class ULxWarehouseInteractionComponent;
class ULxItemTransferInteractionComponent;
class ULxRegionTravelComponent;

/** 通用物品操作最终结果事件，界面只匹配请求并展示结果，不在回调内修改容器数据。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxItemOperationCompleted, const FLxItemOperationResult&);

/**
 * @class ALxPlayerController
 * @brief 玩家控制器类，负责管理和控制玩家角色。
 *
 * 该类继承自APlayerController，提供了创建、控制和同步玩家角色的功能。它支持在不同游戏模式下（如单机或客户端-服务器模式）创建和管理玩家角色，并处理与角色相关的各种事件。
 */
UCLASS(Blueprintable, DisplayName="玩家控制器")
class LXARPG_API ALxPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	/** 权威端为当前死亡角色开启一次待复活流程。 */
	void BeginPlayerRespawn(ALxPlayerCharacter* DeadCharacter);

	/** 从死亡通知提交当前角色的复活请求。 */
	UFUNCTION(BlueprintCallable, Category="角色|复活", meta=(DisplayName="请求在复活点复活"))
	void RequestRespawn();

	/** 本地玩家正在等待死亡通知中的复活操作。 */
	bool IsAwaitingRespawn() const { return LocalRespawnId != 0; }


	ALxPlayerController();
	/** 获取玩家的跨区预加载和加载界面组件。 */
	ULxRegionTravelComponent* GetRegionTravelComponent() const { return RegionTravelComponent; }
	/** 同步拥有者的唯一角色索引和配置身份，地图位置由服务器决定。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** 引擎在通知退出前会先移除受控角色，因此在控制器销毁入口先保存下线位置。 */
	virtual void Destroyed() override;
	/** 网络控制器绑定本地玩家后补齐界面和输入初始化，兼容晚于 BeginPlay 的绑定。 */
	virtual void ReceivedPlayer() override;
	/** 读取跨连接稳定的角色档案 GUID，不能使用网络连接序号替代。 */
	UFUNCTION(BlueprintPure, Category="存档|联机", DisplayName="获取唯一角色索引")
	FGuid GetSessionCharacterIndex() const { return SessionCharacterIndex; }
	/** 获取该连接选中的角色配置，服务器按项目配置解析可创建的类型。 */
	UFUNCTION(BlueprintPure, Category="存档|联机", DisplayName="获取连接角色配置")
	FGameplayTag GetSessionCharacterConfigID() const { return SessionCharacterConfigID; }
	/** 服务器为未创建角色的连接绑定档案身份，拒绝重复索引与无效角色配置。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="存档|联机", DisplayName="设置连接角色身份")
	bool SetSessionCharacterIdentity(const FGuid& CharacterIndex, FGameplayTag ConfigID);
	/** 客户端把本机选中的角色唯一身份提交到自己的服务器控制器。 */
	UFUNCTION(BlueprintCallable, Category="存档|联机", DisplayName="提交本地角色身份")
	void SubmitLocalCharacterIdentity();
	/** 出生前把服务器的玩家流送源放在地图记录位置，区域就绪后才创建角色。 */
	bool PrepareMapSpawnRegion(const FTransform& TargetTransform);
	/** 查询是否仍在等待地图出生区域，用于游戏模式逐帧重试创建。 */
	bool IsWaitingForMapSpawn() const { return bWaitingForMapSpawn; }
	/** 角色接管或退出连接后交还引擎默认的玩家流送源位置。 */
	void FinishMapSpawnRegion() { bWaitingForMapSpawn = false; }
	/** 等待出生时使用服务器确认的位置，避免尚无角色时加载到错误区域。 */
	virtual void GetStreamingSourceLocationAndRotation(FVector& OutLocation, FRotator& OutRotation) const override;

private:
	/** 每个玩家独立维护的跨区通行组件。 */
	UPROPERTY(VisibleDefaultsOnly, Category="世界|跨区加载", meta=(DisplayName="跨区加载组件"))
	TObjectPtr<ULxRegionTravelComponent> RegionTravelComponent;

public:

	/** 切换游戏内暂停菜单；菜单阶段和其他暂停来源不会被接管。 */
	UFUNCTION(BlueprintCallable, Category="游戏|暂停菜单", meta=(DisplayName="切换暂停菜单"))
	bool TogglePauseMenu();
	/** 关闭当前暂停菜单并恢复世界、角色界面和输入状态。 */
	UFUNCTION(BlueprintCallable, Category="游戏|暂停菜单", meta=(DisplayName="关闭暂停菜单并继续"))
	void ResumeFromPauseMenu();
	/** 查询暂停菜单是否正在阻止玩法和角色界面。 */
	UFUNCTION(BlueprintPure, Category="游戏|暂停菜单", meta=(DisplayName="暂停菜单是否打开"))
	bool IsPauseMenuOpen() const { return PauseMenuWidget != nullptr; }
	/** 获取暂停菜单，供蓝图扩展与验证。 */
	UFUNCTION(BlueprintPure, Category="游戏|暂停菜单", meta=(DisplayName="获取暂停菜单"))
	ULxPauseMenuWidget* GetPauseMenuWidget() const { return PauseMenuWidget; }
	/** 从当前暂停菜单申请把受控角色移到附近可站立的地面。 */
	bool RequestUnstuck();
	
	/**
	 * @brief 创建玩家角色。
	 *
	 * 该函数作为创建角色的总接口，负责根据当前的游戏环境（如单机或客户端-服务器模式）来实例化并初始化玩家角色。
	 * 它可能调用其他更具体的函数来完成角色的创建过程，确保角色能够在适当的游戏模式下正确地被生成和配置。
	 */
	UFUNCTION(BlueprintCallable, Category="创建角色", DisplayName="创建玩家角色")
	void CreatePlayerCharacter();

	/** 客户端开始或结束 NPC 对话时同步权威朝向，节点序号无效时表示结束当前会话。 */
	UFUNCTION(Server, Reliable)
	void ServerUpdateNpcConversation(AActor* NpcActor, int32 RuntimeNodeIndex, int32 TreeRevision);

	/** 发起通用快速存取或拆分请求；容器的数据修改由服务器数据模块执行。 */
	UFUNCTION(BlueprintCallable, Category="物品|操作", meta=(DisplayName="请求物品操作"))
	void RequestItemOperation(const FLxItemOperationRequest& Request);

	/** 最终操作结果事件，供角色界面与拆分窗口绑定。 */
	FOnLxItemOperationCompleted OnItemOperationCompleted;

	/** 在服务器上的指定仓库功能模块与玩家背包之间移动物品。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器移动背包与仓库物品")
	void ServerMoveItemBetweenBackpackAndWarehouse(AActor* WarehouseOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision,
		int32 SourceSlotIndex, int32 TargetSlotIndex, bool bMoveToWarehouse);

	/** 在服务器上移动玩家背包槽位。 */
	UFUNCTION(Server, Reliable, Category="物品|网络", DisplayName="服务器移动背包槽位")
	void ServerMoveBackpackSlot(int32 SourceSlotIndex, int32 TargetSlotIndex);
	/** 仓库界面打开或关闭时更新专用服库存订阅。 */
	void WatchDedicatedWarehouse(ULxWarehouseInteractionComponent* Warehouse);
	/** 向仍有交互资格的当前查看者分块发送最新库存。 */
	bool SendDedicatedWarehouseInventory(ULxWarehouseInteractionComponent& Warehouse, const TArray<FLxItemSaveRecord>& Slots);

    /** 服务器按所属角色的真实槽位执行背包与装备交换，统一校验单双手占用。 */
    UFUNCTION(Server, Reliable, Category="装备|网络", DisplayName="服务器交换装备槽位")
    void ServerMoveEquipmentSlot(bool bSourceEquipment, int32 SourceSlotIndex, int32 TargetSlotIndex);

	/** 只允许读取本角色真实背包槽位的职业书。 */
	UFUNCTION(Server, Reliable, Category="职业|网络", meta=(DisplayName="服务端使用职业书"))
	void ServerReadProfessionBook(int32 BackpackSlotIndex, FGameplayTag ExpectedItem);

	/** 客户端请求使用背包中的普通消耗品或次元行囊，由主机执行。 */
	UFUNCTION(Server, Reliable)
	void ServerUseBackpackConsumable(int32 BackpackSlotIndex, FGameplayTag ExpectedItem);

	/** 服务端按 NPC 与当前交互树节点核验职业教学请求。 */
	UFUNCTION(Server, Reliable, Category="职业|网络", meta=(DisplayName="服务端向NPC学习职业"))
	void ServerLearnProfessionFromNPC(AActor* Teacher, int32 NodeIndex, int32 TreeRevision);

	/** 在服务器上的指定仓库功能模块内移动槽位。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器移动仓库槽位")
	void ServerMoveWarehouseSlot(AActor* WarehouseOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision,
		int32 SourceSlotIndex, int32 TargetSlotIndex);

	/** 在服务器上把指定宝箱功能模块的物品移动到背包。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器取出宝箱物品")
	void ServerMoveTreasureChestSlotToBackpack(AActor* TreasureChestOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision,
		int32 TreasureChestSlotIndex, int32 BackpackSlotIndex);

	/** 主机验证交互节点和范围后，响应直接开启或确认消耗钥匙的请求。 */
	UFUNCTION(Server, Reliable)
	void ServerRequestChestOpen(AActor* ChestOwner, int32 NodeIndex, int32 TreeRevision, bool bUseKey);

	/** 移除当前玩家的宝箱搜索会话。 */
	UFUNCTION(Server, Reliable)
	void ServerCloseChest(AActor* ChestOwner, int32 NodeIndex, int32 TreeRevision);

	/** 拒绝开启时向发起方恢复解锁提示。 */
	UFUNCTION(Client, Reliable)
	void ClientChestOpenFailed(AActor* ChestOwner, int32 NodeIndex);

	/** 本机宝箱界面接收失败并允许重试。 */
	TMulticastDelegate<void(AActor*, int32)> OnChestOpenFailed;

	/** 在服务器上购买指定商城功能模块中的商品。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器购买商城商品")
	void ServerBuyTradeSlot(AActor* TradeOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision, int32 TradeSlotIndex);

	/** 在服务器校验交互上下文后按指定数量购买，拒绝非法数量和超出库存的请求。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器购买指定数量商品")
	void ServerBuyTradeSlotCount(AActor* TradeOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision,
		int32 TradeSlotIndex, UPARAM(DisplayName="购买数量") int32 Count);

	/** 在服务器上购买商品并放入指定背包槽位。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器购买商品到背包槽位")
	void ServerBuyTradeSlotToBackpackSlot(AActor* TradeOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision,
		int32 TradeSlotIndex, int32 BackpackSlotIndex);

	/** 在服务器上向指定商城功能模块出售背包物品。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器出售背包物品")
	void ServerSellBackpackSlot(AActor* TradeOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision, int32 BackpackSlotIndex);

	/** 在服务器上执行指定物品传递功能节点。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器执行物品传递")
	void ServerExecuteItemTransfer(AActor* ItemTransferOwner, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision);

	/** 本地每次只提交一批物品制作，关闭窗口或更换配方也不能重复提交。 */
	void RequestRecipeCraft(ULxItemTransferInteractionComponent* Recipe, int32 Quantity);

	/** 即使来源已销毁，也等待本次可靠请求的响应。 */
	bool IsRecipeCraftPending() const { return !PendingRecipe.IsExplicitlyNull(); }

	/** 将制作结果交给原配方的窗口，并通知其他窗口恢复提交。 */
	TMulticastDelegate<void(ULxItemTransferInteractionComponent*, bool, const FText&)> OnRecipeCraftCompleted;

	/** 在服务器上执行指定机关功能节点。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器触发机关")
	void ServerTriggerMechanism(UPARAM(DisplayName="机关交互组件") class ULxInteractableComponent* Mechanism, int32 RuntimeNodeIndex, UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision);

	/** 在任务实际接取或结算成功后，只向操作玩家显示提示。 */
	UFUNCTION(Client, Reliable, Category="交互|任务", DisplayName="显示任务结算通知")
	void ClientShowQuestNotice(const FText& Title, const FText& Message);

	/** 按请求时的任务状态重新验证服务器交互。 */
	UFUNCTION(Server, Reliable, Category="交互|网络", DisplayName="服务器执行任务交互")
	void ServerExecuteQuestInteraction(AActor* QuestOwner, int32 RuntimeNodeIndex,
		UPARAM(DisplayName="交互树版本") int32 InteractionTreeRevision, UPARAM(DisplayName="请求时的任务提示") ELxQuestHint ExpectedHint);

	/** 获取玩家聊天组件。 */
	UFUNCTION(BlueprintPure, Category="聊天", DisplayName="获取玩家聊天组件")
	ULxPlayerChatComponent* GetPlayerChatComponent() const { return m_pChatComponent; }

	// 显示鼠标光标
	/**
	 * @brief 显示鼠标光标并切换到游戏与界面混合输入模式。
	 */
	void ShowCursorFun();
	// 隐藏鼠标光标
	/**
	 * @brief 隐藏鼠标光标并切换回纯游戏输入模式。
	 */
	void HideCursorFun();
	
protected:
	/**
	 * @brief 玩家控制器开始运行时触发。
	 *
	 * 会初始化输入组件、系统操作组件以及本地玩家子系统引用。
	 */
	virtual void BeginPlay() override;
	/** 此视点的临时天气表现载体，随控制器一起释放。 */
	TWeakObjectPtr<AActor> WeatherViewActor;
	/** 控制器销毁时解除按键监听并清理暂停状态。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;

private:
	/** 当前正在等待响应的配方，不延长 NPC 的生命周期。 */
	TWeakObjectPtr<ULxItemTransferInteractionComponent> PendingRecipe;

	/** 按原角色、交互对象、节点和修订重新查找配方，消耗与产出由服务端计算。 */
	UFUNCTION(Server, Reliable, Category="交互|物品制作", DisplayName="服务端制作物品")
	void ServerCraftRecipe(APawn* ExpectedPawn, AActor* Provider, int32 NodeIndex, int32 TreeRevision, int32 Quantity);

	/** 完成当前玩家的制作请求，背包由原有复制流程同步。 */
	UFUNCTION(Client, Reliable, Category="交互|物品制作", DisplayName="接收物品制作结果")
	void ClientRecipeCraftResult(bool bSuccess, const FText& Message);

	/** 在本地界面可用后同步仍在等待操作的死亡通知。 */
	void RefreshDeathNotice();

	/** 角色被替换时关闭旧角色的复活流程。 */
	void CancelRespawnForPawnChange(APawn* NewPawn);

	/** 向拥有该控制器的玩家推送本次死亡。 */
	UFUNCTION(Client, Reliable)
	void ClientShowDeathNotice(int32 DeathId);

	/** 在权威端验证本次死亡并尝试复活。 */
	UFUNCTION(Server, Reliable)
	void ServerRequestRespawn(int32 DeathId);

	/** 通知本地玩家复活结果，失败时允许重试。 */
	UFUNCTION(Client, Reliable)
	void ClientFinishRespawn(int32 DeathId, bool bSucceeded);

	/** 当前死亡角色，仅由服务器识别。 */
	TWeakObjectPtr<ALxPlayerCharacter> PendingRespawnCharacter;

	/** 由服务器为每次死亡递增的编号，用于排除过期请求。 */
	int32 RespawnSequence = 0;

	/** 当前本地死亡通知的编号，零表示没有通知。 */
	int32 LocalRespawnId = 0;

	/** 已发送请求时禁止重复提交。 */
	bool bRespawnRequestPending = false;

	/** 只为当前本地玩家初始化界面、暂停键及系统输入，可安全重复调用。 */
	void InitializeLocalPlayer();
	/** 服务器等待角色出生的地图目标，引擎边界内使用厘米变换。 */
	FTransform PendingMapSpawnTransform = FTransform::Identity;
	/** 仅服务器在玩家尚无角色时启用指定区域流送。 */
	bool bWaitingForMapSpawn = false;
	/** 只允许拥有此控制器的客户端提交身份，具体出生位置不由客户端上传。 */
	UFUNCTION(Server, Reliable, Category="存档|联机", DisplayName="服务器接收角色身份")
	void ServerSubmitCharacterIdentity(const FGuid& CharacterIndex, FGameplayTag ConfigID);
	/** 当前连接的角色档案索引，主机换角色时可在下次创建之前替换。 */
	UPROPERTY(Transient, Replicated, BlueprintReadOnly, Category="存档|联机", DisplayName="连接唯一角色索引", meta=(AllowPrivateAccess="true"))
	FGuid SessionCharacterIndex;
	/** 与角色索引配套的可玩角色配置标签。 */
	UPROPERTY(Transient, Replicated, BlueprintReadOnly, Category="存档|联机", DisplayName="连接角色配置", meta=(AllowPrivateAccess="true"))
	FGameplayTag SessionCharacterConfigID;
	/** 服务器重新验证来源完整记录和容器权限，再执行整次安全操作。 */
	UFUNCTION(Server, Reliable, Category="物品|网络", meta=(DisplayName="服务器执行物品操作"))
	void ServerExecuteItemOperation(const FLxItemOperationRequest& Request);

	/** 把最终数据层结果回传拥有此控制器的客户端。 */
	UFUNCTION(Client, Reliable, Category="物品|网络", meta=(DisplayName="客户端完成物品操作"))
	void ClientCompleteItemOperation(const FLxItemOperationResult& Result);

	/** 记录已完成请求并回传结果，避免同一请求因网络重发重复执行。 */
	void CompleteItemOperation(const FLxItemOperationResult& Result);

	/** 最近完成的操作结果，既包含成功也包含失败。 */
	TMap<FGuid, FLxItemOperationResult> CompletedItemOperations;

	/** 已完成请求的插入顺序，用于限制去重缓存大小。 */
	TArray<FGuid> CompletedItemOperationOrder;

	/** 正在同步提交的请求标识，防止最终数据通知中重发抢先缓存失败结果。 */
	TSet<FGuid> ExecutingItemOperations;

	/** 注册只处理当前游戏视口 Esc 的输入预处理器。 */
	void InitializePauseMenuInput();
	/** 服务器只从当前受控角色的位置搜索落点。 */
	UFUNCTION(Server, Reliable, Category="游戏|脱离卡死", meta=(DisplayName="服务器寻找脱困落点"))
	void ServerRequestUnstuck(APawn* ExpectedPawn);
	/** 将查找结果回传给发起请求的本地暂停菜单。 */
	UFUNCTION(Client, Reliable, Category="游戏|脱离卡死", meta=(DisplayName="接收脱困结果"))
	void ClientFinishUnstuck(bool bSucceeded);
	/** 等待权威端回复时防止菜单重复发出请求。 */
	bool bUnstuckRequestPending = false;
	/** 仅更新实际发出脱困请求的那一次暂停菜单。 */
	TWeakObjectPtr<ULxPauseMenuWidget> UnstuckRequestMenu;
	/** 暂停期间置于角色界面上方的蓝图实例。 */
	UPROPERTY(Transient, VisibleAnywhere, Category="游戏|暂停菜单", meta=(DisplayName="暂停菜单实例"))
	TObjectPtr<ULxPauseMenuWidget> PauseMenuWidget;
	/** 暂停时隐藏的角色界面，弱引用避免跨关卡保留。 */
	TWeakObjectPtr<ULxUIManager> PausedGameplayUI;
	/** 角色界面原始可见性。 */
	ESlateVisibility PreviousGameplayVisibility = ESlateVisibility::Visible;
	/** 打开菜单前的鼠标显示状态。 */
	bool bCursorBeforePause = false;
	/** 打开菜单前的焦点，关闭时恢复仍然存在的控件。 */
	TWeakPtr<SWidget> FocusBeforePause;
	/** 支持 UI 焦点与暂停状态下处理 Esc，并在结束时注销。 */
	TSharedPtr<IInputProcessor> PauseInputProcessor;
	
	/**
 	 * @brief 当玩家控制器开始控制一个新的Pawn时调用。
 	 *
 	 * 此函数在每次玩家控制器接管一个新的Pawn对象（例如角色）的控制权时被调用。
 	 * 它可以用于初始化与新Pawn相关的设置，比如输入绑定、UI更新等。
 	 *
 	 * @param InPawn 即将被此玩家控制器所控制的新Pawn对象。
 	 */
	virtual void OnPossess(APawn* InPawn) override;

	/**
 	 * @brief 设置当前控制的Pawn。
 	 *
 	 * 该函数重写自APlayerController，用于设置当前控制的Pawn对象。
 	 *
 	 * @param InPawn 要设置的Pawn对象指针。
 	 */
	virtual void SetPawn(APawn* InPawn) override;

	/**
 	 * @brief 当玩家控制器不再控制任何Pawn时调用。
 	 *
 	 * 此函数在每次玩家控制器失去对Pawn对象（例如角色）的控制权时被调用。
 	 * 它可以用于清理与之前控制的Pawn相关的设置，比如解除输入绑定、更新UI等。
 	 */
	virtual void OnUnPossess() override;

	/**
 	 * @brief 同步控制的角色。
 	 *
 	 * 该方法用于同步当前控制的角色状态。
 	 *
 	 * @param InPawn 要同步的Pawn对象指针。
 	 */
	void SyncControlledCharacter(APawn* InPawn);

	/** 在单机或服务器上通过游戏模式生成角色并接管控制。 */
	void SpawnAndPossessPlayerCharacter();

	/**
	 * @brief 在服务器上创建玩家角色。
	 *
	 * 该函数仅在服务器端调用，用于在服务器环境中创建并初始化玩家角色。通过标记为`Server`和`Reliable`，确保了该调用的可靠性和安全性，适用于需要在服务器端生成角色的场景，如网络游戏中的新玩家加入或角色重生等。
	 */
	UFUNCTION(Server, Reliable)
	void CreateServerPlayerCharacter();
	/** 按交互对象和节点身份请求仓库，空对象关闭当前订阅。 */
	UFUNCTION(Server, Reliable, Category="联机|仓库", DisplayName="服务器请求指定仓库")
	void ServerWatchDedicatedWarehouse(AActor* WarehouseOwner, int32 NodeIndex, int32 TreeRevision);
	/** 向请求者分块返回符合当前订阅的库存。 */
	UFUNCTION(Client, Reliable, Category="联机|仓库", DisplayName="客户端接收仓库分块")
	void ClientReceiveDedicatedWarehouse(AActor* WarehouseOwner, int32 NodeIndex, int32 TreeRevision, int32 Offset, bool bLast,
		const TArray<FLxItemSaveRecord>& Slots);
	/** 服务端和客户端各自记录本控制器当前查看的仓库。 */
	TWeakObjectPtr<ULxWarehouseInteractionComponent> ViewedDedicatedWarehouse;
	/** 客户端正在接收的完整仓库快照。 */
	UPROPERTY(Transient)
	TArray<FLxItemSaveRecord> PendingDedicatedWarehouseSlots;


	UPROPERTY(Blueprintable, EditAnywhere, Category="组件|输入组件",DisplayName="用户输入组件")
	TObjectPtr<ULxInputComponent> m_pInputComponent;

	UPROPERTY(Blueprintable, EditAnywhere, Category="组件|系统组件",DisplayName="系统操作组件")
	TObjectPtr<ULxPlayerSystemOperateComponent> m_pSystemOperateComponent;

	/** 玩家聊天组件，负责玩家聊天同步和本地聊天消息分发。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件|聊天组件", DisplayName="玩家聊天组件", meta=(AllowPrivateAccess="true"))
	TObjectPtr<ULxPlayerChatComponent> m_pChatComponent;


	
private:
	/**
	 * @brief 当前控制的角色指针。
	 *
	 * 该变量存储了当前由玩家控制器所控制的Pawn对象（通常是角色）的指针。它用于在游戏逻辑中快速访问和操作当前控制的角色，例如更新角色状态、处理输入等。
	 */
	UPROPERTY()
	TObjectPtr<ALxBaseCharacter> m_pCurrentCharacter;
	
};
