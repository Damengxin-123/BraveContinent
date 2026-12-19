#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "../LxCompanionTypes.h"
#include "LxCompanionComponent.generated.h"

class ULxDriverSeatComponent;
class ULxSummonBehaviorTree;
class ALxPlayerCharacter;

/** 客户端可从最新队伍快照刷新界面。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLxPartyChanged);
/** 主机完成或无法完成一次召唤指令时通知玩法蓝图。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FLxOrderFinished, ALxAICharacter*, Summon, ELxSummonOrder, Order, bool, bSuccess);

/** 蓝图可据此切换乘坐动画或镜头。退出时传入空座位。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxDrivingChanged, ULxDriverSeatComponent*, Seat);

/** 同步座位与本次上下车的位置，避免本地驾驶者在下车后留在座位中心。 */
USTRUCT()
struct FLxDrivingState
{
	GENERATED_BODY()

	/** 本次占用的座位。 */
	UPROPERTY()
	TObjectPtr<ULxDriverSeatComponent> Seat;
	/** 上车前的位置或主机确认的下车位置。 */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;
	/** 下车时角色的水平朝向。 */
	UPROPERTY()
	float Yaw = 0.00f;
	/** 防止延迟到达的方向输入影响下一次驾驶。 */
	UPROPERTY()
	uint32 Serial = 0;
};

/** 玩家与伙伴的运行状态入口。驾驶期间控制器仍属于玩家。 */
UCLASS(BlueprintType, DisplayName="伙伴组件", HideCategories=(Activation, ComponentTick, Tags, AssetUserData))
class LXARPG_API ULxCompanionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 开启状态复制，仅在驾驶期间更新输入。 */
	ULxCompanionComponent();

	/** 获取当前队伍快照。 */
	UFUNCTION(BlueprintPure, Category="伙伴|队伍", DisplayName="获取伙伴列表")
	TArray<FLxCompanionMember> GetMembers() const { return Members; }

	/** 按守护成员的队伍顺序计算环绕队长的防守位置。 */
	FVector GetGuardPosition(const ALxAICharacter* Character, float DistanceMeters) const;

	/** 查询单体指挥技能的当前接收者。 */
	UFUNCTION(BlueprintPure, Category="伙伴|召唤", DisplayName="获取选中召唤物")
	ALxAICharacter* GetSelectedSummon() const;

	/** 邀请附近允许招募的队友，或让自己的成员离队、解除召唤、切换选择。 */
	UFUNCTION(BlueprintCallable, Category="伙伴|队伍", DisplayName="请求伙伴交互")
	bool RequestPartyAction(ALxAICharacter* Character, ELxPartyInteraction Action);

	/** 供权威端的剧情或任务直接邀请成员，不要求开放附近招募。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="伙伴|队伍", DisplayName="队友入队")
	bool AddTeammate(ALxAICharacter* Character);

	/** 在主人附近的可站立位置生成召唤物，存续时间为零时不设时限。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="伙伴|召唤", DisplayName="召唤伙伴")
	ALxAICharacter* Summon(TSubclassOf<ALxAICharacter> CharacterClass, float LifetimeSeconds, ULxSummonBehaviorTree* Tree = nullptr);

	/** 驯兽师通过技能收服存活的野兽，保留当前属性和技能。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="伙伴|召唤师", DisplayName="驯服野兽")
	bool TameBeast(ALxAICharacter* Target, float RangeMeters = 6.00f);

	/** 亡灵法师使尚未消失的怪物尸体恢复生命并听从指令。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="伙伴|召唤师", DisplayName="复活怪物")
	bool RaiseMonster(ALxAICharacter* Target, float RangeMeters = 6.00f);

	/** 技能生效后给指定召唤物下令，空召唤物代表本队全体召唤物。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="伙伴|召唤", DisplayName="指挥召唤物")
	int32 CommandSummons(ELxSummonOrder Order, ALxAICharacter* Summon, ALxBaseCharacter* Target, FVector Destination, bool bHasDestination);

	/** 队员、选中对象或指令变化。 */
	UPROPERTY(BlueprintAssignable, Category="伙伴|队伍", DisplayName="伙伴列表变化")
	FLxPartyChanged OnPartyChanged;
	/** 仅在服务端触发，持续性跟随和守护不产生完成事件。 */
	UPROPERTY(BlueprintAssignable, Category="伙伴|召唤", DisplayName="召唤指令完成")
	FLxOrderFinished OnOrderFinished;
	/** 同时入队的 AI 队友上限。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="伙伴|队伍", DisplayName="队友上限", meta=(ClampMin="0"))
	int32 MaxTeammates = 4;
	/** 同时存在的召唤物上限。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="伙伴|队伍", DisplayName="召唤物上限", meta=(ClampMin="0"))
	int32 MaxSummons = 4;

	/** 查找本队记录，队伍变更后需要重新查询。 */
	const FLxCompanionMember* FindMember(const ALxAICharacter* Character) const;
	/** 判断当前角色能否看到该成员的交互入口。 */
	bool CanInteractWith(const ALxAICharacter* Character) const;
	/** 自爆任务到达后由主机再次校验目标和位置。 */
	bool IsAtDetonationPoint(const FLxCompanionMember& Member) const;
	/** 只结算当前序号的指令。 */
	void FinishOrder(ALxAICharacter* Character, uint32 OrderId, bool bSuccess);
	/** 结束游戏、失去控制或死亡时释放全部成员。 */
	void ClearParty();
	/** 查询玩家是否被固定在座位上。 */
	UFUNCTION(BlueprintPure, Category="伙伴|驾驶", DisplayName="是否正在驾驶")
	bool IsDriving() const { return State.Seat != nullptr; }

	/** 查询当前座位，座位的拥有者即被驾驶对象。 */
	UFUNCTION(BlueprintPure, Category="伙伴|驾驶", DisplayName="获取驾驶座位")
	ULxDriverSeatComponent* GetDriverSeat() const;

	/** 提交上车请求，联机客户端返回是否发出请求，以状态事件为准。 */
	UFUNCTION(BlueprintCallable, Category="伙伴|驾驶", DisplayName="请求驾驶")
	bool RequestDrive(ULxDriverSeatComponent* Seat);

	/** 请求在附近的安全位置下车，没有空间时继续驾驶。 */
	UFUNCTION(BlueprintCallable, Category="伙伴|驾驶", DisplayName="请求结束驾驶")
	bool RequestDismount();

	/** 状态在本机应用后触发，供动画与界面使用。 */
	UPROPERTY(BlueprintAssignable, Category="伙伴|驾驶", DisplayName="驾驶状态变化")
	FLxDrivingChanged OnDrivingChanged;

	/** 生命周期结束时由主机无条件释放座位。 */
	void ForceDismount();
	/** 累加本帧移动轴，X 向右，Y 向前。 */
	void AddDriveInput(FVector2D Input);
	/** 获取可用于下次登录的站立位置，不持久化占用状态。 */
	FTransform GetStandingTransform() const;

	/** 消费本帧方向，在主机驱动坐骑或载具。 */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	/** 角色移除时清理座位。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 同步本次驾驶状态。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** 当前拥有者仍可操作伙伴时返回角色。 */
	ALxPlayerCharacter* GetActiveLeader() const;
	/** 判断该类成员是否尚有名额。 */
	bool HasRoom(ELxCompanionKind Kind) const;
	/** 技能生效时校验职业、当前归属、目标种类、距离和遮挡。 */
	bool ConvertWildTarget(ALxAICharacter* Target, float RangeMeters, bool bRaise);
	/** 登记角色并为其启动独立的伙伴行为树实例。 */
	bool Join(ALxAICharacter* Character, ELxCompanionKind Kind);
	/** 移除关系，仍在场的队友恢复原来的树。 */
	void RemoveMember(ALxAICharacter* Character, bool bEndingPlay = false);
	/** 角色卸载、超时或从世界中移除时注销。 */
	UFUNCTION()
	void OnMemberEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
	/** 成员死亡时交回身份，不再占用名额。 */
	void OnMemberLife(bool bAlive, FGameplayTag StateTag, ALxAICharacter* Character);
	/** 主机复核招募距离及成员归属。 */
	UFUNCTION(Server, Reliable)
	void ServerPartyAction(ALxAICharacter* Character, ELxPartyInteraction Action);
	/** 广播队伍快照并更新交互列表。 */
	UFUNCTION()
	void OnRep_Party();
	/** 只向队长同步队伍与指令明细。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_Party)
	TArray<FLxCompanionMember> Members;
	/** 单体技能的目标召唤物。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_Party)
	TObjectPtr<ALxAICharacter> SelectedSummon;
	/** 每次改令递增，离队再入队也不重用旧序号。 */
	uint32 LastOrderId = 0;
	/** 释放整队期间禁止回调再次入队。 */
	bool bClearingParty = false;
	/** 主机执行下车，强制退出找不到落脚点时退回上车处。 */
	bool Dismount(bool bForced);
	/** 同步座位、移动锁和交互入口。 */
	UFUNCTION()
	void OnRep_State();
	/** 服务端再次检查上下车条件。 */
	UFUNCTION(Server, Reliable)
	void ServerChangeSeat(ULxDriverSeatComponent* Seat, bool bExit, uint32 Serial);
	/** 仅向发起下车的玩家报告附近无法落脚。 */
	UFUNCTION(Client, Reliable)
	void ClientExitBlocked();
	/** 仅同步移动意图，不接收客户端坐标或速度。 */
	UFUNCTION(Server, Unreliable)
	void ServerDriveInput(FVector2D Input, float ViewYaw, uint32 Serial);

	/** 权威端确认的驾驶记录。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_State)
	FLxDrivingState State;
	/** 本机是否已暂存角色状态。 */
	bool bLocked = false;
	/** 上车前角色是否开启碰撞。 */
	bool bHadCollision = true;
	/** 上车前引擎角色移动组件的更新开关。 */
	bool bMovementTick = true;
	/** 蓝图可能开启控制器带动角色旋转，驾驶期间临时关闭三条轴。 */
	bool bControllerPitch = false;
	/** 原控制器水平转向设置。 */
	bool bControllerYaw = false;
	/** 原控制器侧倾设置。 */
	bool bControllerRoll = false;
	/** 上车前的地面运动模式。 */
	uint8 GroundMode = 0;
	/** 本地玩家本帧各动作的合并输入。 */
	FVector2D PendingInput = FVector2D::ZeroVector;
	/** 最近发送或收到的移动意图。 */
	FVector2D DriveInput = FVector2D::ZeroVector;
	/** 最近收到的水平视角。 */
	float DriveYaw = 0.00f;
	/** 上次传输输入的时间，用于限频及断流制动。 */
	double LastInputTime = -1.00;
};
