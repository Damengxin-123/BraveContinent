#pragma once

#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionProfile.h"
#include "LxMotionStateTypes.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputData.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIBehaviorTreeAsset.h"
#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxSpecialAttributeTypes.h"
#include "LxARPG/LxSource/Model/Effect/DataType/LxEffectTypes.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"
#include "LxCharacterEntrySource.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFeedback.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotEnum.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTypes.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestRuntimeData.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxItemSaveData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ShowInfoConfig/LxItemRarityType.h"
#include "LxManagedDamageCalculationFlow.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEntryPackage.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxCharacterAnimationTypes.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillCastContext.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillEnum.h"
#include "LxCombatActionTypes.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIMovementConfig.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterFlightTypes.h"
#include "LxCharacterDataTransactionComponent.generated.h"
/** 正式角色界面接收伤害数字的事件，沿用现有蓝图绑定名称。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLxTransactionTestReceivedDamageValueOutput, float, FinalDamageValue);

/** 当前AI行为转换为字符串后的蓝图输出事件。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLxTransactionTestAIBehaviorTextOutput, const FString&, BehaviorText);



class ULxMotionSet;
class ULxCharacterMovementManagementComponent;
class ULxCharacterMovementControlComponent;

/** 转发行为状态变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxTxnBehaviorStateChanged, FGameplayTag, StateTag, bool, bActive);
/** 转发基础运动信号变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTxnBaseMotionSignalChanged, const FLxCharacterMotionSignal&, Signal);
/** 转发动作运动信号变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTxnActionMotionSignalChanged, const FLxCharacterMotionSignal&, Signal);
/** 转发战斗架势变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTxnCombatStanceChanged, bool, bActive);
/** 转发飞行状态变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTxnFlightStateChanged, bool, bFlying);
/** 转发角色动画通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTxnAnimationEvent, const FLxCharacterAnimationEvent&, Event);

class ALxManagedWeaponContact;
class ULxSkillUnitGroup;
class UPrimitiveComponent;

/** 近战命中通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionMeleeAttackHit, const FLxMeleeAttackHitResult&, Result);
/** 近战结束通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionMeleeAttackEnded, const FLxMeleeAttackEndContext&, Result);
/** 格挡命中通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionBlockHit, const FLxBlockHitResult&, Result);
/** 格挡结束通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionBlockEnded, const FLxBlockEndContext&, Result);
/** 战斗动作变化通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionCombatActionChanged, const FLxCombatActionSnapshot&, Result);

class ULxCharacterCombatManagementComponent;

/** 施法占用切换通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxCombatStateEvent, ELxSkillCastState, State);
/** 按住施法进度通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxCombatChargeEvent, FGameplayTag, SkillId, float, Progress);

class ULxSkill;
class ALxSkillUnitActor;

/** 只有实际结算的伤害才通知受击方。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxTransactionDamageReceived, const FLxDamageReceiveResult&, Result, AActor*, Attacker);

/** 伤害输出或承伤流程完成，传递可供界面读取的数值上下文。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionDamageCalculated, const FLxManagedDamageContext&, Context);

class ULxCharacterItemManagementComponent;
class ULxItemSlotData;
class ULxItemTransferTicket;
class ULxItemBase;
class ULxProfessionDefinition;
class ULxSkillItem;
class ULxBuff;
class ULxEntryEffectDataModule;

/** 独立物品模块完成一次变更。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLxItemTransactionChanged);

/** 符文封装提交结束。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxItemRuneResult, FGuid, RequestId, const FText&, Error);

class ALxBaseCharacter;
class ULxCharacterDataManagementComponent;

/** 转发基础属性快照变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLxTransactionTypedAttributeSnapshotChanged, const FLxTypedAttributeSnapshot&, Snapshot);

/** 转发状态标签变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxTransactionStateTagsChanged, FGameplayTag, CategoryTag, const FGameplayTagContainer&, StateTags);

/** 转发生命周期变化。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLxTransactionLifecycleStateChanged, bool, bAlive, FGameplayTag, StateTag);

/** 状态实例增减、压制或阶段变化的通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLxMotionStatesChanged);

/** 维护本角色的功能注册关系，只通过数据与事件访问各项功能。 */
UCLASS(ClassGroup=(Custom), HideCategories=(Activation, Collision, Cooking, Tags, ComponentTick, ComponentReplication, AssetUserData), meta=(DisplayName="角色数据事务接口组件"))
class LXARPG_API ULxCharacterDataTransactionComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()

public:
	/** 查询当前动作的归一化播放进度，未播放时返回零。 */
	UFUNCTION(BlueprintPure, Category="角色事务|运动动画", DisplayName="获取动作播放进度")
	float GetActionProgress() const;
	/** 读取技能的自定义释放标记，找不到时使用项目默认值。 */
	FName GetMotionReleaseMarker(FGuid CastId) const;

	/** 读取最终选择的叠加姿态及其分层参数。 */
	UFUNCTION(BlueprintPure, Category="角色事务|运动动画", DisplayName="获取姿态播放指令")
	FLxMotionPlayback GetPosturePlayback() const;

	/** 判断移动控制能否接受全身动作的动画根运动。 */
	UFUNCTION(BlueprintPure, Category="角色事务|移动控制", DisplayName="允许动画根运动")
	bool AllowsAnimationRootMotion() const;

	/** 读取当前基础动画指令。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|播放", DisplayName="获取基础动画播放指令")
	FLxMotionPlayback GetBasePlayback() const;
	/** 读取当前技能或动作指令。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|播放", DisplayName="获取动作播放指令")
	FLxMotionPlayback GetActionPlayback() const;
	/** 调整指定显式表现的速率，业务动作不能用此入口改写。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|播放", DisplayName="调整运动播放倍率")
	bool SetMotionRateScale(FGuid Id, float Scale);
	/** 设置按进度播放的显式表现，范围零至一。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|播放", DisplayName="设置运动播放进度")
	bool SetMotionProgress(FGuid Id, float Progress);
	/** 校验动作集声明的骨骼、共享图和动画资源。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动作集", DisplayName="检查动作集骨骼兼容性")
	bool IsMotionSetCompatible(const ULxMotionSet* Set) const;
	/** 切换角色动作集，空值恢复组件和角色默认资产。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|动作集", DisplayName="设置角色动作集")
	bool SetMotionSet(ULxMotionSet* Set);
	/** 同来源名称与层级的请求相互替换，返回新的覆盖编号。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|动作集", DisplayName="添加动作覆盖配置")
	FGuid AddMotionOverride(ELxMotionSource Source, FName Key, ULxMotionSet* Set, int32 Priority = 0);
	/** 只撤销持有该编号的动作集覆盖。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|动作集", DisplayName="移除动作覆盖配置")
	bool RemoveMotionOverride(FGuid Id);
	/** 重新检查网格和配置，保留合法动作身份。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|动作集", DisplayName="刷新运动动画配置")
	void RefreshMotionConfig();
	/** 按当前装备和状态检查是否具有对应动画。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动作集", DisplayName="是否具有指定动作")
	bool HasMotionAnimation(ELxCharacterMotionType Motion, FGameplayTag Skill) const;
	/** 返回当前条件下匹配的动画资源，不暴露功能组件。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动作集", DisplayName="查询状态动画资产")
	UAnimationAsset* FindMotionAnimation(ELxCharacterMotionType Motion, FGameplayTag Skill) const;
	/** 查询当前生效的预设和排斥规则。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动作集", DisplayName="获取动作播放参数")
	FLxMotionStyle GetMotionStyle(ELxCharacterMotionType Motion, FGameplayTag Skill) const;
	/** 为角色添加显式表现状态，失败返回无效编号。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|状态", DisplayName="请求运动状态")
	FGuid RequestMotionState(const FLxMotionStateRequest& Request);
	/** 根据编号主动结束显式动作。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|状态", DisplayName="结束运动状态")
	bool EndMotionState(FGuid Id);
	/** 仅打断允许打断的显式表现。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|状态", DisplayName="打断运动状态")
	bool InterruptMotionState(FGuid Id);
	/** 撤销来源提交的所有显式状态。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|状态", DisplayName="移除指定来源运动状态")
	int32 RemoveMotionStatesFromSource(FName Source);
	/** 设置显式动作阶段。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|状态", DisplayName="设置运动阶段")
	bool SetMotionPhase(FGuid Id, ELxMotionPhase Phase);
	/** 取得所有状态，选择是否包含被压制的状态。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="获取全部运动状态")
	TArray<FLxMotionState> GetMotionStates(bool bIncludeSuppressed = false) const;
	/** 当前生效标签包含指定标签或其子标签。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="是否具有运动状态")
	bool HasMotionState(FGameplayTag Tag) const;
	/** 获取本次动作的原生运动状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="获取运动类型标签")
	FGameplayTag GetMotionTag(ELxCharacterMotionType Motion) const;
	/** 基础采样在全身覆盖期间仍然可查。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="获取基础运动状态")
	bool GetBaseMotionState(FLxMotionState& OutState) const;
	/** 查询当前动作通道实例。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="获取当前动作状态")
	bool GetActionMotionState(FLxMotionState& OutState) const;
	/** 按编号查询持续时间，单位秒。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|状态", DisplayName="获取运动已持续时间")
	float GetMotionElapsed(FGuid Id) const;
	/** 状态结构或阶段更新时可重新查询。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|状态", DisplayName="运动状态变化")
	FLxMotionStatesChanged OnMotionStatesChanged;
	/** 由服务器施加击退速度，输入采用米每秒。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|移动控制|位移", DisplayName="施加角色击退")
	bool LaunchByVelocity(FVector VelocityMetersPerSecond, bool bOverrideXY = true, bool bOverrideZ = true);
	/** 请求使用交互座位，由服务器校验范围与节点版本。 */
	void RequestRest(class ALxRestSeat* Seat, int32 Index, int32 Revision);
	/** 请求安全起身。 */
	UFUNCTION(BlueprintCallable, Category="角色|休息", DisplayName="结束休息")
	void StopRest();
	/** 请求切换休息时间加速。 */
	UFUNCTION(BlueprintCallable, Category="角色|休息", DisplayName="切换休息时间加速")
	void ToggleTimeAcceleration();
	/** 查询本角色是否开启时间加速。 */
	UFUNCTION(BlueprintPure, Category="角色|休息", DisplayName="休息时间是否加速")
	bool IsTimeAccelerated() const;
	/** 采集站立位置，避免读档时卡进载具或座位。 */
	FTransform GetStandingTransformForSave() const;
	/** 取消本角色当前交互。 */
	UFUNCTION(BlueprintCallable, Category="角色|交互", DisplayName="取消当前交互")
	void CancelInteraction();
	/** 查询当前已探测到的交互对象。 */
	UFUNCTION(BlueprintPure, Category="角色|交互", DisplayName="获取可交互对象列表")
	TArray<class ULxInteractableComponent*> GetInteractableQueue() const;
	/** 查询是否在交互范围内。 */
	bool IsInteractionInRange(class ULxInteractableComponent* Target) const;
	/** 以本角色的交互会话校验节点。 */
	bool CanRequestInteraction(const class ULxInteractionNode* Node) const;
	/** 快捷栏界面存在时由当前唯一的展示实例解释选择。 */
	DECLARE_DELEGATE_TwoParams(FShortcutReceiver, ELxInputActionID, FLxInputValue);
	/** 本地快捷选择事件，未绑定时使用真实快捷槽。 */
	FShortcutReceiver ShortcutReceiver;
	/** 占有玩家角色时接入统一输入源。 */
	void BindPlayerInput(class ULxPlayerControlComponent* Source);
	/** 失去控制时撤销未结束的输入。 */
	void ReleasePlayerInput();
	/** 重新计算附近可用交互，驾驶切换时可取消会话。 */
	void RefreshInteractionOptions(bool bCancel = false);
	/** 返回角色自身阵营副本，避免队伍关系递归。 */
	FLxCharacterFactionData GetNativeFaction() const;
	/** 瞄准模式变化，供界面订阅。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FAimState, bool);
	/** 本地瞄准变化。 */
	FAimState OnAimingStateChanged;
	/** 查询战斗管理的瞄准状态。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|瞄准", DisplayName="是否正在瞄准")
	bool IsAiming() const;
	/** 获取实时瞄准结果。 */
	bool CalculateAimResult(struct FLxPlayerAimResult& Result) const;
	/** 获取当前瞄准快照。 */
	struct FLxPlayerAimResult GetCurrentAimResult() const;
	/** 将目标筛选交给战斗模块。 */
	void ResolveMonsterSkillAim(struct FLxPlayerAimResult& Result, const TArray<TObjectPtr<class ULxSkillFlowNode>>& Nodes) const;
	/** 创建技能瞄准上下文。 */
	FLxSkillCastContext MakeAimSkillCastContext(UObject* Source) const;
	/** 异步技能结束时只停止该实例正在维持的释放。 */
	bool StopSustainedRelease(ULxSkill* Skill);
	/** 绑定外部衣装配置及基础动画，复用已有网格。 */
	void ConfigureOutfit(const TArray<struct FLxOutfitPiece>& Pieces, const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts,
		UAnimSequence* Idle, UAnimSequence* Walk);
	/** 监听对应动作的通知，供原生工具及动作测试使用。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNativeNotify, const FLxCharacterAnimationEvent&);
	/** 原生动作通知。 */
	FNativeNotify OnMotionNotify;
	/** 查询当前握持的蓄力技能。 */
	FGameplayTag GetHeldSkillId() const;
	/** 确认是否正在按住技能。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|施法", DisplayName="是否正在按住施法")
	bool IsHoldingSkillCast() const;
	/** 跨容器提交后同步背包。 */
	void SyncReplicatedBackpackSlots();
	/** 动作信号的原生监听接口，允许附带 AI 目标。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNativeMotion, const FLxCharacterMotionSignal&);
	/** 当前动作变化。 */
	FNativeMotion OnActionMotionNative;
	/** 按动作标识启动防御姿态。 */
	bool BeginDefendMotion(FGuid Id) { return BeginCastMotion(Id, {}, ELxCharacterMotionType::Defend); }
	/** 结束同一防御姿态。 */
	void EndDefendMotion(FGuid Id) { EndCastMotion(Id); }
	/** 使用战斗外观中的人形握持修正。 */
	FTransform HumanGrip(const class ULxEquipmentVisualDefinition& Definition) const;
	/** 将界面技能实例转换为标识和符文输入。 */
	bool HandleSkillReleaseInput(class ULxSkill* Skill, ELxSkillReleaseInputState Input, const FLxSkillCastContext& Context);
	/** 校验休息是否可用。 */
	bool CanRest() const;
	/** 同步战斗占用、动画和位移。 */
	void ApplyRestState(class ALxRestSeat* Seat, const FTransform& StandingTransform);
	/** 查询休息状态。 */
	UFUNCTION(BlueprintPure, Category="角色|休息", DisplayName="是否正在休息")
	bool IsResting() const;
	/** 绑定角色受伤显示和 AI 行为文本变化事件。 */
	void BindPresentationEvents();

	/** 组件结束运行时解除角色控制器与AI行为事件绑定。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	/** 添加一个测试物品到角色背包。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|物品", DisplayName="添加测试物品到背包", meta=(Categories="物品"))
	bool AddTestItemToBackpack(FGameplayTag InItemIDTag, int32 InItemCount = 1);

	/** 添加一组测试物品到角色背包。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|物品", DisplayName="添加测试物品列表到背包")
	bool AddTestItemListToBackpack(const TArray<FLxItemQuote>& InItemList);

	/** 添加一组不限类型的测试物品，会按物品类型自动分发到普通背包或技能背包。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|物品", DisplayName="添加测试物品列表", meta=(AutoCreateRefTerm="InItemList"))
	bool AddTestItemList(const TArray<FLxItemQuote>& InItemList);

	/** 检查角色是否可以学习测试职业。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|职业", DisplayName="检查能否学习测试职业", meta=(Categories="职业"))
	bool CanLearnTestProfession(FGameplayTag InProfessionIDTag, FLxProfessionLearnCheckResult& OutCheckResult);

	/** 让角色学习一个测试职业。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|职业", DisplayName="学习测试职业", meta=(Categories="职业"))
	bool LearnTestProfession(FGameplayTag InProfessionIDTag);

	/** 给指定类型的已学习职业增加测试经验。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|职业", DisplayName="增加测试职业经验")
	void AddTestProfessionExperienceByType(ELxProfessionType InProfessionType, float InExperience);

	/** 使用攻击者的伤害组件对当前角色执行一次测试伤害，并输出最终实际伤害和攻击者。 */
	UFUNCTION(BlueprintCallable, Category="角色测试|伤害", DisplayName="测试受到攻击者伤害")
	bool ApplyTestDamageFromAttacker(AActor* InAttackerActor, float& OutFinalDamageValue, AActor*& OutAttackerActor, bool bApplyResult = true);
#endif

	/** 获取当前角色AI行为对应的中文字符串。 */
	UFUNCTION(BlueprintPure, Category="角色|行为显示", DisplayName="获取当前AI行为字符串")
	FString GetCurrentAIBehaviorText() const;

	/** 受伤时向角色界面发送最终伤害数字，保留已有蓝图的事件绑定名。 */
	UPROPERTY(BlueprintAssignable, Category="角色|伤害显示", DisplayName="受伤伤害数字变化")
	FOnLxTransactionTestReceivedDamageValueOutput OnTestReceivedDamageValueOutput;

	/** AI行为发生变化时向蓝图输出对应的中文字符串。 */
	UPROPERTY(BlueprintAssignable, Category="角色|行为显示", DisplayName="当前AI行为字符串输出事件")
	FOnLxTransactionTestAIBehaviorTextOutput OnTestAIBehaviorTextOutput;

private:
	/** 已登记的存档参与者，生命周期归各管理组件。 */
	TArray<TWeakObjectPtr<UObject>> SaveParts;
	/** 防止恢复事件引起重复分发。 */
	bool bRestoringCharacter = false;
	/** 功能注册时发现直属存档模块。 */
	void RegisterSaveParts(ULxCharacterComponentBase& Component);
	/** 功能卸载时同步清除存档模块。 */
	void UnregisterSaveParts(ULxCharacterComponentBase& Component);
	/** 获取本次存读档使用的稳定顺序。 */
	bool CollectSaveParts(TArray<UObject*>& Parts) const;
	friend class ALxPlayerController;
	friend class ULxInteractionUIManager;
	friend class ULxNpcQuestMarkerComponent;
	friend class ULxManagedManufacturingModule;
	/** 仅由交互协议内部传递当前角色会话，禁止蓝图或外部索取模块。 */
	static class ULxPlayerInteractionModule* InteractionContext(const class ALxPlayerCharacter* Player);
	/** 仅由制造页面绑定当前会话。 */
	static class ULxManagedManufacturingModule* CraftContext(const class ALxPlayerCharacter* Player);
	/** 分发快捷操作，界面未建立时仍可进行攻击与物品使用。 */
	void RouteShortcut(ELxInputActionID Action, FLxInputValue Value);
	/** 快捷操作选择，负值表示普通攻击。 */
	int32 FallbackShortcut = INDEX_NONE;
	/** 当前由无界面快捷操作按住的普通攻击。 */
	bool bShortcutAttack = false;
	/** 当前由无界面快捷操作按住的技能。 */
	bool bShortcutCast = false;
	/** 取消或结束本次快捷动作。 */
	void FinishShortcut(bool bCancel);
	friend class ALxBaseCharacter;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FLxHumanPoseTest;
	friend class FLxHumanoidCombatMotionTest;
#endif
	/** 将闪避动作提交给战斗管理校验。 */
	bool BeginDodgeMotion(ELxCharacterMotionType Type);
	/** 位移申请失败时撤销对应的闪避。 */
	void AbortDodgeMotion();
	/** 查询动作所需网格。 */
	UStaticMeshComponent* GetSlotMesh(int32 Index) const;
	/** 查询武器表现挂点。 */
	class ULxCharacterAnchorPointComponent* GetWeaponReleasePoint() const;

	/** 将AI行为枚举转换为日志和角色头顶显示可直接使用的中文字符串。 */
	static FString ConvertAIActionToString(ELxAIBehaviorAction InActionType);

	/** 解除旧控制器并绑定新的AI行为变化事件。 */
	void BindAIControllerActionEvent(class ALxAIController* InAIController);

	/** 转发实际受伤结果到角色界面。 */
	UFUNCTION()
	void HandleCharacterDamageReceived(const FLxDamageReceiveResult& InDamageReceiveResult, AActor* InAttackerActor);

	/** 角色控制器变化时重新绑定对应AI控制器的行为事件。 */
	UFUNCTION()
	void HandleOwnerControllerChanged(APawn* InPawn, AController* InOldController, AController* InNewController);

	/** 接收AI行为变化并向蓝图发布转换后的中文行为字符串。 */
	UFUNCTION()
	void HandleAIActionChanged(ELxAIBehaviorAction InActionType);

	/** 当前已绑定行为变化事件的AI控制器。 */
	UPROPERTY(Transient)
	TObjectPtr<class ALxAIController> BoundAIController = nullptr;

public:
	/** 外部衣装资源模块按装备快照更新。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FEquipmentView, const TArray<ULxItemSlotData*>&);
	/** 外观完成更新后的槽位事件。 */
	FEquipmentView OnAppearanceChanged;
	/** 控制器和界面的伤害与技能反馈。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNativeAttributes, const FLxTypedAttributeSnapshot&);
	/** 原生属性变化通知。 */
	FNativeAttributes OnAttributesUpdated;
	/** 原生状态变化通知。 */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FNativeStates, FGameplayTag, const FGameplayTagContainer&);
	/** 状态分类和当前标签。 */
	FNativeStates OnCharacterStateTagsChanged;
	/** 背包槽位更新。 */
	FEquipmentView OnBackpackItemChanged;
	/** 技能槽位更新。 */
	FEquipmentView OnSkillBackpackChanged;
	/** 状态效果列表通知。 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FNativeBuffs, const TArray<ULxBuff*>&);
	/** 当前效果实例快照。 */
	FNativeBuffs OnBuffChanged;
	/** 职业列表更新。 */
	FSimpleMulticastDelegate OnProfessionChanged;
	/** 任务进度变化。 */
	FSimpleMulticastDelegate OnQuestProgressChanged;
	/** 查询是否可徒手攻击。 */
	bool SupportsPunch() const;
	/** 查询当前全身动作占用。 */
	bool IsBodyActionBusy() const { return GetCombatAction().Action != ELxCombatAction::Idle; }
	/** 查询当前施法的上下文。 */
	FLxSkillCastContext GetCurrentCastContext() const;
	/** 获取成功释放时间以判断技能是否已经生效。 */
	bool GetSuccessfulReleaseTime(FGuid Id, double& Time) const;
	/** 通过统一入口开始按住技能。 */
	bool StartHeldSkillItem(ULxSkillItem* Skill, const FLxSkillCastContext& Context);
	/** 切换持续施放技能。 */
	bool SwitchHeldSkillItem(ULxSkillItem* Skill, const FLxSkillCastContext& Context);
	/** 松开或取消持续输入。 */
	bool StopHeldSkillCast(bool bCancel = false);
	/** 获取角色当前已装备槽位快照。 */
	TArray<TObjectPtr<ULxItemSlotData>> GetEquipmentSlots() const;
	/** 获取背包槽位快照。 */
	TArray<TObjectPtr<ULxItemSlotData>> GetAllItems() const;
	/** 交易期间延后槽位广播。 */
	void BeginSafeItemBatch();
	/** 交易完成后统一刷新。 */
	void EndSafeItemBatch();
	/** 查询槽位是否属于当前背包。 */
	bool OwnsBackpackSlot(const ULxItemSlotData* Slot) const;

	/** 查询已装备法杖的尖端位置。 */
	bool TryGetStaffTip(FName TipSocket, FVector& OutLocation) const;

	/** 查询主手配置。 */
	const class ULxEquipmentVisualDefinition* GetGripDefinition() const;
	/** 取得当前主手装备。 */
	class ULxEquipment* GetMainWeapon() const;
	/** 更新装备表现。 */
	void RefreshEquipment();
	/** 检查全身动作占用。 */
	bool CanStartConsumableAction() const;
	/** 开始消耗品动作。 */
	void StartConsumableAction();
	/** 开始回城引导。 */
	bool StartTownRecall();
	/** 支持带成员上下文的生命周期订阅。 */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FLifeEvent, bool, FGameplayTag);
	/** 通知伙伴与原生行为监听者。 */
	FLifeEvent OnLifeEvent;
	/** 返回已开始施放的技能所选目标。 */
	AActor* GetCastingTarget() const;
	/** 从当前施法者构建瞄准上下文。 */
	FLxSkillCastContext MakeSkillCastContext(UObject* Source = nullptr, AActor* Target = nullptr, FVector Point = FVector::ZeroVector, bool bPoint = false, FVector Direction = FVector::ForwardVector, bool bDirection = false) const;
	/** 服务端直接使用角色拥有的技能。 */
	bool ReleaseSkillItemDirectly(ULxSkillItem* Skill, const FLxSkillCastContext& Context);
	/** 获取当前施法可用性。 */
	bool IsSkillCastIdle() const { return GetManagedCastState() == ELxSkillCastState::Idle; }
	/** 统一采集已登记的角色档案。 */
	bool CaptureCharacterRecord(struct FLxCharacterSaveRecord& Record) const;
	/** 分发已确认身份的角色记录。 */
	bool RestoreCharacterRecord(const struct FLxCharacterSaveRecord& Record);
	/** 访问快捷栏中的物品槽。 */
	ULxItemSlotData* GetShortcutSlot(int32 Index);
	/** 收集本地快捷绑定。 */
	void CaptureLANShortcuts(TArray<struct FLxShortcutSaveRecord>& Records) const;
	/** 按已有实例恢复快捷绑定。 */
	bool RestoreLANShortcuts(const TArray<struct FLxShortcutSaveRecord>& Records);
	/** 查询本角色是否已注册对应的有效功能组件。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务", meta=(DisplayName="是否具有角色功能"))
	bool HasFeature(UPARAM(DisplayName="角色功能") ELxCharacterFeature Feature) const;

	/** 基础属性快照变化时通知监听方。 */
	UPROPERTY(BlueprintAssignable, Category="角色|数据事务|事件", DisplayName="基础属性快照变化")
	FLxTransactionTypedAttributeSnapshotChanged OnTypedAttributeSnapshotChanged;

	/** 状态标签变化时通知监听方。 */
	UPROPERTY(BlueprintAssignable, Category="角色|数据事务|事件", DisplayName="状态标签变化")
	FLxTransactionStateTagsChanged OnStateTagsChanged;

	/** 生命周期变化时通知监听方。 */
	UPROPERTY(BlueprintAssignable, Category="角色|数据事务|事件", DisplayName="生命周期变化")
	FLxTransactionLifecycleStateChanged OnLifecycleStateChanged;

	/** 获取角色分类属性快照。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="获取角色分类属性快照")
	void GetTypedAttributeSnapshot(FLxTypedAttributeSnapshot& OutAttributeSnapshot) const;

	/** 计算角色总强度。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="计算角色总强度")
	int32 CalculateTotalStrength() const;

	/** 获取魔力输出率。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="获取魔力输出率")
	float GetManaOutputPerSecond() const;

	/** 获取魔力每秒恢复值。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="获取魔力每秒恢复值")
	float GetManaRecoveryPerSecond() const;

	/** 为技能供给魔力。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="为技能供给魔力")
	float SupplyManaForSkill(float RequestedMana, float MaxOutputMana);

	/** 尝试支付技能魔力。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="尝试支付技能魔力")
	bool TrySpendSkillMana(float Cost);

	/** 应用属性修改效果。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="应用属性修改效果")
	void ReceiveAttributeModifierEffects(const FLxEffectSourceContext& SourceContext, ELxEffectPackageApplyPolicy ApplyPolicy, const TArray<FLxAttributeModifierEffect>& Effects);

	/** 应用资源恢复效果。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="应用资源恢复效果")
	void ReceiveAttributeRecoveryEffects(const TArray<FLxAttributeRecoveryEffect>& Effects);

	/** 应用资源恢复增量。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="应用资源恢复增量")
	void ApplyResourceRecoveryDeltas(const TMap<FGameplayTag, float>& ResourceDeltas);

	/** 应用角色基础词条状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="应用角色基础词条状态")
	void ApplyCharacterBaseEntryStates();

	/** 刷新角色移动速度。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="刷新角色移动速度")
	void RefreshCharacterMovementSpeed();

	/** 开始资源自然恢复。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="开始资源自然恢复")
	void StartRecovery();

	/** 停止资源自然恢复。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="停止资源自然恢复")
	void StopRecovery();

	/** 资源自然恢复是否运行。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="资源自然恢复是否运行")
	bool IsRecoveryRunning() const;

	/** 结算资源自然恢复。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="结算资源自然恢复")
	void SettleRecoveryToCurrentTime();

	/** 刷新资源恢复速率。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="刷新资源恢复速率")
	void RefreshRecoveryRates();

	/** 获取标量属性。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="获取标量属性")
	bool GetScalarAttribute(FGameplayTag AttributeIDTag, FLxScalarAttributeData& OutAttribute) const;

	/** 获取全部标量属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="获取全部标量属性")
	void GetAllScalarAttributes(TArray<FLxScalarAttributeData>& OutAttributes) const;

	/** 修改标量属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="修改标量属性")
	bool ModifyScalarAttribute(const FLxScalarAttributeModifier& Modifier);

	/** 获取资源属性。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="获取资源属性")
	bool GetResourceAttribute(FGameplayTag AttributeIDTag, FLxResourceAttributeData& OutAttribute) const;

	/** 获取全部资源属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="获取全部资源属性")
	void GetAllResourceAttributes(TArray<FLxResourceAttributeData>& OutAttributes) const;

	/** 修改资源属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="修改资源属性")
	bool ModifyResourceAttribute(const FLxResourceAttributeModifier& Modifier);

	/** 获取区间属性。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|基础属性", DisplayName="获取区间属性")
	bool GetRangeAttribute(FGameplayTag AttributeIDTag, FLxRangeAttributeData& OutAttribute) const;

	/** 获取全部区间属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="获取全部区间属性")
	void GetAllRangeAttributes(TArray<FLxRangeAttributeData>& OutAttributes) const;

	/** 修改区间属性。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|基础属性", DisplayName="修改区间属性")
	bool ModifyRangeAttribute(const FLxRangeAttributeModifier& Modifier);

	/** 获取指定分类状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|状态属性", DisplayName="获取指定分类状态标签")
	bool GetStateTagsByCategory(FGameplayTag StateCategoryTag, FGameplayTagContainer& OutStateTags) const;

	/** 设置指定分类状态标签。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="设置指定分类状态标签")
	bool SetStateTagsByCategory(FGameplayTag StateCategoryTag, const FGameplayTagContainer& StateTags);

	/** 添加状态标签。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="添加状态标签")
	bool AddStateTag(FGameplayTag StateCategoryTag, FGameplayTag StateTag);

	/** 移除状态标签。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="移除状态标签")
	bool RemoveStateTag(FGameplayTag StateCategoryTag, FGameplayTag StateTag);

	/** 是否拥有状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|状态属性", DisplayName="是否拥有状态标签")
	bool HasStateTag(FGameplayTag StateTag) const;

	/** 指定分类是否拥有状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|状态属性", DisplayName="指定分类是否拥有状态标签")
	bool HasStateTagInCategory(FGameplayTag StateCategoryTag, FGameplayTag StateTag) const;

	/** 获取全部状态标签。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="获取全部状态标签")
	void GetAllStateTags(FGameplayTagContainer& OutStateTags) const;

	/** 清空指定分类状态标签。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="清空指定分类状态标签")
	bool ClearStateTagsByCategory(FGameplayTag StateCategoryTag);

	/** 按来源维持状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="按来源维持状态")
	bool AddStateTagFromSource(FGameplayTag StateCategoryTag, FGameplayTag StateTag, FName SourceKey);

	/** 撤回来源状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|状态属性", DisplayName="撤回来源状态")
	void RemoveStateTagsFromSource(FName SourceKey);

	/** 判断阵营关系。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|阵营属性", DisplayName="判断阵营关系")
	ELxCharacterFactionRelation GetFactionRelation(const FGameplayTagContainer& TargetFactionTags) const;

	/** 判断目标角色阵营关系。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|阵营属性", DisplayName="判断目标角色阵营关系")
	ELxCharacterFactionRelation GetCharacterFactionRelation(const ALxBaseCharacter* TargetCharacter) const;

	/** 获取我方阵营标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|阵营属性", DisplayName="获取我方阵营标签")
	FGameplayTagContainer GetFriendlyTags() const;

	/** 阵营配置是否为空。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|阵营属性", DisplayName="阵营配置是否为空")
	bool IsFactionConfigurationEmpty() const;

	/** 设置角色阵营。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|阵营属性", DisplayName="设置角色阵营")
	void SetCharacterFactionData(const FLxCharacterFactionData& CharacterFaction);

	/** 角色是否存活。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|生命周期属性", DisplayName="角色是否存活")
	bool IsCharacterAlive() const;

	/** 设置角色存活。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|生命周期属性", DisplayName="设置角色存活")
	void SetCharacterAlive();

	/** 设置角色死亡。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|生命周期属性", DisplayName="设置角色死亡")
	void SetCharacterDead();

	/** 设置角色生命周期状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|生命周期属性", DisplayName="设置角色生命周期状态")
	void SetCharacterAliveState(bool bAlive);

	/** 获取当前生命周期状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|生命周期属性", DisplayName="获取当前生命周期状态标签")
	FGameplayTag GetCurrentLifecycleStateTag() const;

	/** 获取存活状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|生命周期属性", DisplayName="获取存活状态标签")
	FGameplayTag GetAliveStateTag() const;

	/** 获取死亡状态标签。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|生命周期属性", DisplayName="获取死亡状态标签")
	FGameplayTag GetDeadStateTag() const;

	/** 设置等待智能角色死亡行为。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|生命周期属性", DisplayName="设置等待智能角色死亡行为")
	void SetDeferDeathForAI(bool bDefer);

	/** 记录致命命中。 */
	void RecordFatalImpact(const FLxDeathImpact& Impact);

	/** 获取接管物理前的表现变换。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|生命周期属性", DisplayName="获取接管物理前的表现变换")
	FTransform GetPresentationTransform(const FTransform& Current) const;

	/** 应用生命周期表现。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|生命周期属性", DisplayName="应用生命周期表现")
	void ApplyLifecycleState(bool bAlive);

	/** 背包变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="背包变化")
	FLxItemTransactionChanged OnBackpackChanged;

	/** 装备变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="装备变化")
	FLxItemTransactionChanged OnEquipmentChanged;

	/** 技能背包变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="技能背包变化")
	FLxItemTransactionChanged OnSkillsChanged;

	/** 增益效果变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="增益效果变化")
	FLxItemTransactionChanged OnBuffsChanged;

	/** 职业变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="职业变化")
	FLxItemTransactionChanged OnProfessionsChanged;

	/** 任务变更通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="任务变化")
	FLxItemTransactionChanged OnQuestsChanged;

	/** 通知符文封装请求结果。 */
	UPROPERTY(BlueprintAssignable, Category="角色|物品事务|事件", DisplayName="符文提交完成")
	FLxItemRuneResult OnRuneSkillSubmitted;

	/** 按标识读取标量、资源或区间属性的当前数值。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务", DisplayName="查询角色属性数值")
	bool QueryCharacterAttributeValue(FGameplayTag InAttributeIDTag, float& OutAttributeValue) const;

	/** 按背包位置使用物品，客户端返回是否已提交。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="使用背包物品")
	bool UseBackpackItem(int32 SlotIndex);

	/** 仅筛选有效槽位，类型与稀有度可分别忽略。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="按类型与稀有度筛选背包")
	void QueryBackpackItemsByFilter(ELxItemType InItemType, ELxItemRarityType InRarityType, TArray<ULxItemSlotData*>& OutItemSlots) const;

	/** 命中和受击双方可独立提交战斗活动时间。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|增益效果", DisplayName="记录角色战斗行为")
	void RecordCombatActivity();

	/** 获取当前背包槽位列表的副本。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="获取全部背包槽位")
	void GetAllBackpackItems(TArray<ULxItemSlotData*>& OutSlots) const;

	/** 获取当前装备槽位列表的副本。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|装备", DisplayName="获取全部装备槽位")
	void GetAllEquipment(TArray<ULxItemSlotData*>& OutSlots) const;

	/** 检查已穿戴物品。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|装备", DisplayName="是否穿戴指定物品")
	bool HasEquippedItem(FName ItemTag) const;

	/** 统计装备上的同种宝石。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|装备", DisplayName="统计镶嵌宝石")
	int32 CountEquippedGems(FName Gem) const;

	/** 按实例编号返回符文配方副本。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|符文", DisplayName="查询符文配方")
	bool FindRuneRecipe(FGuid Id, FLxRuneSkillRecipe& OutRecipe) const;

	/** 将战斗反馈送到装备触发词条。 */
	void HandleEquipmentSkillFeedback(const FLxSkillFeedback& Feedback);

	/** 请求角色按学习条件获取一级职业。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|职业", DisplayName="请求学习职业")
	bool RequestLearnProfession(FGameplayTag ProfessionID);

	/** 检查背包能否容纳指定的物品列表。 */
	UFUNCTION(BlueprintCallable, Category="角色|背包", DisplayName="检查能否添加物品列表")
	bool CanAddItemList(const TArray<FLxItemQuote>& InItemList) const;

	/** 添加物品列表到背包。 */
	UFUNCTION(BlueprintCallable, Category="角色|背包", DisplayName="添加物品列表")
	bool AddItemList(const TArray<FLxItemQuote>& InItemList);

	/** 检查背包是否拥有物品列表中的所有物品。 */
	UFUNCTION(BlueprintCallable, Category="角色|背包", DisplayName="检查是否拥有物品列表")
	bool CheckHaveItemList(const TArray<FLxItemQuote>& InItemList) const;

	/** 从背包中移除指定的物品列表。 */
	UFUNCTION(BlueprintCallable, Category="角色|背包", DisplayName="移除物品列表")
	bool RemoveItemList(const TArray<FLxItemQuote>& InItemList);

	/** 按物品类型和稀有度对背包物品重新排序。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="整理背包")
	void SortingOfItems();

	/** 获取指定索引处的背包槽位。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|背包", DisplayName="获取背包指定槽位")
	ULxItemSlotData* GetBackpackSlotAt(int32 SlotIndex) const;

	/** 汇总背包实际槽位中的全部金币堆叠，不创建独立货币余额。 */
	UFUNCTION(BlueprintPure, Category="背包|概况", DisplayName="获取背包金币数量")
	int64 GetGoldCount() const;

	/** 获取当前装有有效物品的槽位数量，金币堆叠同样占用槽位。 */
	UFUNCTION(BlueprintPure, Category="背包|概况", DisplayName="获取背包已用槽位数量")
	int32 GetUsedSlotCount() const;

	/** 获取已初始化的真实槽位数量，与存档及网络快照中的容量一致。 */
	UFUNCTION(BlueprintPure, Category="背包|概况", DisplayName="获取背包总槽位数量")
	int32 GetTotalSlotCount() const;

	/** 装配真实背包中的次元行囊，每名角色仅提升一次。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="装配次元行囊")
	bool InstallDimensionalSatchel();

	/** 存档使用的扩展标记，容量仍由现有背包记录保存。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|背包", DisplayName="是否已装配次元行囊")
	bool HasDimensionalSatchel() const;

	/** 读档时只还原负重效果，不重复增加已经保存的格数。 */
	void RestoreDimensionalSatchel(bool bInstalled);

	/** 将槽位从源索引移动到目标索引。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|背包", DisplayName="移动背包物品")
	bool MoveBackpackSlot(int32 SourceSlotIndex, int32 TargetSlotIndex);

	/** 从真实槽位创建安全提取凭证；来源在接收提交前保持完整。 */
	UFUNCTION(BlueprintCallable, Category="背包|安全操作", DisplayName="安全提取背包物品")
	ULxItemTransferTicket* BeginSafeExtractItem(int32 SlotIndex, FText& OutReason);

	/** 只读检查整堆物品能否进入背包，可用于客户端预检查。 */
	UFUNCTION(BlueprintCallable, Category="背包|安全操作", DisplayName="背包能否安全接收物品")
	bool CanAcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason) const;

	/** 在权威数据层接收完整物品；失败不改变来源和目标。 */
	UFUNCTION(BlueprintCallable, Category="背包|安全操作", DisplayName="背包安全接收物品")
	bool AcceptSafeItem(ULxItemTransferTicket* Ticket, FText& OutReason);

	/** 将指定数量拆到独立空格，本次拆分不会合并其他堆叠。 */
	UFUNCTION(BlueprintCallable, Category="背包|安全操作", DisplayName="拆分背包物品堆叠")
	bool SplitItemStack(int32 SlotIndex, int32 Count, FText& OutReason);

	/** 从存档整体替换背包容量及槽位；关闭应用时只验证，不执行奖励或使用逻辑。 */
	bool RestoreBackpackSaveData(int32 InSlotCount, const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply = true);

	/** 判断槽位是否属于当前实际装备栏，临时存档校验槽不参与安装事务。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|装备", DisplayName="是否属于本角色装备栏")
	bool OwnsEquipmentSlot(const ULxItemSlotData* Slot) const;

	/** 统一执行涉及装备栏的交换，双手武器自动将副手原实例放回背包。 */
	ELxItemSlotDropResult MoveEquipmentItem(ULxItemSlotData* Target, ULxItemSlotData* Source);

	/** 直接安装完整物品实例，替换下来的装备同样保留在背包中。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|装备", DisplayName="安装装备实例")
	bool SetEquipmentItem(ULxItemSlotData* Target, ULxItemBase* Item);

	/** 批量恢复装备后统一通知。关闭应用时只校验，由事务接口替换现有效果。 */
	bool RestoreEquipmentSaveData(const TArray<FLxItemSlotSaveRecord>& InSlots, bool bApply = true);

	/** 按标签 ID 批量永久添加技能物品；技能背包中同一种技能只保留一份。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="批量添加技能物品", meta=(Categories="物品.技能"))
	bool AddSkillItemsByTagID(const TArray<FGameplayTag>& InSkillItemIDTags);

	/** 同步全部已穿戴装备授予的技能；空列表回收装备独占技能，永久技能不受影响。 */
	void SyncEquipmentGrantedSkillItems(const TArray<FGameplayTag>& InSkillItemIDTags);

	/** 获取所有技能背包槽位。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="获取所有技能槽位")
	void GetAllSkillItemSlots(TArray<ULxItemSlotData*>& OutSkillItemSlots) const;

	/** 按技能物品标签筛选技能槽位。传入空标签时返回全部技能槽位。 */
	UFUNCTION(BlueprintCallable, Category="技能|技能背包", DisplayName="按标签筛选技能槽位", meta=(Categories="物品.技能"))
	void QuerySkillItemSlotsByTag(FGameplayTag InSkillTag, TArray<ULxItemSlotData*>& OutSkillItemSlots) const;

	/** 按技能物品标签 ID 查找角色已拥有的技能物品，供服务端校验施法请求。 */
	UFUNCTION(BlueprintPure, Category="技能|技能背包|网络", DisplayName="按标签ID获取技能物品", meta=(Categories="物品.技能"))
	ULxSkillItem* FindSkillItemByTagID(FGameplayTag InSkillItemIDTag) const;

	/** 按稳定实例标识获取已封装的自制技能。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="查找自制技能")
	ULxSkillItem* FindRuneSkill(FGuid Id) const;

	/** 查询本角色已经习得的魔法技术。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="获取已学符文")
	TArray<FLxRuneDisplayData> GetLearnedRunes() const;

	/** 由任务、掉落或其他权威奖励永久授予符文。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="技能|符文", DisplayName="永久学习符文")
	bool LearnRune(FName RuneId);

	/** 商店实扣金币后标记待习得的符文，只在卷轴实际被学习时计入教学任务。 */
	void RecordPaidRunePurchase(FName RuneId);

	/** 角色当前能为每个阶段使用的修饰数量。 */
	UFUNCTION(BlueprintPure, Category="技能|符文", DisplayName="获取修饰符文槽上限")
	int32 GetRuneModifierLimit() const;

	/** 角色职业提供的常驻修饰槽数量。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|技能背包", DisplayName="获取基础修饰符文槽上限")
	int32 GetBaseRuneModifierLimit() const;

	/** 卸下法典后保留自制技能，重新满足槽位条件即可施放。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|技能背包", DisplayName="能否施放符文配方")
	bool CanCastRuneRecipe(FGuid Id) const;

	/** 获取当前角色符文与自制技能记录，供角色存档使用。 */
	FLxRuneSkillBook GetRuneBook() const;

	/** 校验或恢复角色符文记录，保留同一实例的物品对象。 */
	bool RestoreRuneBook(const FLxRuneSkillBook& Book, bool bApply);

	/** 比较新旧孔位并计算实际封装费用。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|技能背包", DisplayName="获取配方晶石消耗")
	int32 CrystalCost(const FLxRuneSkillRecipe& Draft) const;

	/** 统计背包中可消费的符文水晶。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|技能背包", DisplayName="获取符文晶石余额")
	int64 CrystalBalance() const;

	/** 根据职业身份永久授予符文。 */
	void GrantProfessionRunes(FGameplayTag Profession);

	/** 提交权威封装，成功后新建或更新技能物品。 */
	FText CommitRuneSkill(FLxRuneSkillRecipe Recipe);

	/** 请求封装当前草稿，结果由封装回调返回。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|技能背包", DisplayName="请求封装符文技能")
	bool RequestRuneSkill(const FLxRuneSkillRecipe& Recipe, FGuid RequestId);

	/** 添加或刷新增益，返回本次生效的增益数据。 */
	UFUNCTION(BlueprintCallable, Category="角色|增益效果", DisplayName="添加Buff")
	ULxBuff* AddBuff(FGameplayTag InBuffIDTag, float InEffectProportion = 1.f, float InDurationOverride = -1.f, ELxCharacterEntrySource InEntrySource = ELxCharacterEntrySource::Other);

	/** 使用完整效果来源上下文添加 Buff，持续技能可通过相同来源上下文精确撤回。 */
	ULxBuff* AddBuffFromSourceContext(FGameplayTag InBuffIDTag, float InEffectProportion, float InDurationOverride, const FLxEffectSourceContext& InSourceContext, bool bMaintainBySource = false);

	/** 移除指定 Buff 对象。 */
	UFUNCTION(BlueprintCallable, Category="角色|增益效果", DisplayName="移除Buff")
	bool RemoveBuff(ULxBuff* InBuffLogic);

	/** 移除指定来源对 Buff 的引用；该 Buff 没有任何来源引用后才会真正移除。 */
	int32 RemoveBuffSourceReferenceByTagID(FGameplayTag InBuffIDTag, ELxCharacterEntrySource InEntrySource, int32 InReferenceCount = 1);

	/** 移除指定效果来源上下文持有的所有 Buff 引用，常用于持续光环离开范围时撤回目标效果。 */
	int32 RemoveBuffSourceReferencesBySourceContext(const FLxEffectSourceContext& InSourceContext);

	/** 清空所有 Buff。 */
	UFUNCTION(BlueprintCallable, Category="角色|增益效果", DisplayName="清空所有Buff")
	void ClearBuffs();

	/** 获取当前所有有效 Buff。 */
	UFUNCTION(BlueprintPure, Category="角色|增益效果", DisplayName="获取全部Buff")
	void GetActiveBuffs(TArray<ULxBuff*>& OutBuffList) const;

	/** 获取指定运行时 Buff 的效果比例；Buff 不存在时返回默认比例 1。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|增益效果", DisplayName="获取增益效果比例")
	float GetBuffEffectProportion(ULxBuff* InBuffLogic) const;

	/** 检查角色是否可以学习指定职业，可选择跳过前置职业、属性和状态需求。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="检查能否学习职业", meta=(Categories="职业"))
	bool CanLearnProfession(FGameplayTag InProfessionIDTag, FLxProfessionLearnCheckResult& OutCheckResult, bool bCheckRequirements = true);

	/** 学习指定职业，并设置初始等级、升级权限和是否检查学习需求。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="学习职业", meta=(Categories="职业"))
	bool LearnProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel = 1, bool bInCanUpgrade = true, bool bCheckRequirements = true);

	/** 跳过学习前置后赋予职业，仍须满足种族与互斥；重复赋予可提升等级或开放升级权限。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="无视需求赋予职业", meta=(Categories="职业"))
	bool GrantProfession(FGameplayTag InProfessionIDTag, int32 InInitialLevel = 1, bool bInCanUpgrade = false);

	/** 增加同类型职业经验。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="增加同类型职业经验")
	void AddProfessionExperienceByType(ELxProfessionType InProfessionType, float InExperience);

	/** 根据当前已学习职业构建全部职业效果包。 */
	void BuildAllProfessionEffectPackages(TArray<FLxEffectPackage>& OutEffectPackages);

	/** 获取所有已学习职业运行时数据。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="获取已学习职业")
	void GetLearnedProfessions(TArray<FLxProfessionRuntimeData>& OutProfessionList) const;

	/** 导出职业进度的纯属性记录，不保存职业定义类或效果对象。 */
	void CaptureProfessionSaveData(TArray<FLxProfessionSaveRecord>& OutRecords) const;

	/** 直接恢复职业进度并统一重建效果，不调用学习或增加经验；关闭应用时只验证。 */
	bool RestoreProfessionSaveData(const TArray<FLxProfessionSaveRecord>& InRecords, bool bApply = true);

	/** 获取所有可显示职业定义。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="获取所有职业定义")
	void GetAllProfessionDefinitions(TArray<ULxProfessionDefinition*>& OutProfessionDefinitions) const;

	/** 根据职业标签 ID 获取职业定义。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="获取职业定义", meta=(Categories="职业"))
	ULxProfessionDefinition* GetProfessionDefinition(FGameplayTag InProfessionIDTag) const;

	/** 根据职业标签 ID 获取职业运行时数据。 */
	UFUNCTION(BlueprintCallable, Category="职业|角色职业", DisplayName="获取职业运行时数据", meta=(Categories="职业"))
	bool GetProfessionRuntimeData(FGameplayTag InProfessionIDTag, FLxProfessionRuntimeData& OutProfessionData) const;

	/** 检查角色是否已经学习指定职业。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|职业", DisplayName="是否已学习职业")
	bool HasProfession(FGameplayTag InProfessionIDTag) const;

	/** 获取指定任务当前状态；没有记录时返回未接取。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="获取任务状态")
	ELxQuestRuntimeState GetQuestState(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 判断任务是否未接取且实际任务配置中的全部直接前置任务均已完成。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="能否接取任务")
	bool CanAcceptQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 通过对话接取任务，仅无目标任务立即设为可提交。 */
	UFUNCTION(BlueprintCallable, Category="角色|任务", DisplayName="接取对话型任务")
	bool AcceptDialogueQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId);

	/** 由野外死亡结算记录击杀，头目也算对应档位的普通目标。 */
	void RecordFieldKill(int32 Tier, bool bElite, FGameplayTag MonsterKind = {});

	/** 在接取、穿戴和背包变动时检查持有目标，达标后不会因制作消耗而回退。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|任务", DisplayName="刷新任务物品目标")
	void RefreshItemGoals();

	/** 记录已成功的使用行为，特殊目标可带上当次技能实例。 */
	void RecordItemUse(FGameplayTag Item, FGuid ActionInstanceId = {});

	/** 配方整批结算成功后，登记实际制作数量。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|任务", DisplayName="记录制作物品")
	void RecordCraftedItem(FGameplayTag Item, int32 Quantity);

	/** 判断指定任务当前是否允许提交。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="能否提交任务")
	bool CanSubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 提交可提交状态的任务，并把任务设为已完成。 */
	UFUNCTION(BlueprintCallable, Category="角色|任务", DisplayName="提交任务")
	bool SubmitQuest(FGameplayTag QuestSeriesId, FGameplayTag QuestId);

	/** 判断指定任务是否已经完成。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="任务是否已完成")
	bool IsQuestCompleted(FGameplayTag QuestSeriesId, FGameplayTag QuestId) const;

	/** 复制取得玩家当前保存的全部任务运行时记录。 */
	UFUNCTION(BlueprintPure, Category="角色|任务", DisplayName="获取全部任务记录")
	TArray<FLxQuestRuntimeRecord> GetAllQuestRecords() const;

	/** 直接恢复任务状态，不重新接取、提交或发奖；关闭应用时只验证。 */
	bool RestoreQuestSaveData(const TArray<FLxQuestRuntimeRecord>& InRecords, bool bApply = true);

	/** 按已完成任务计算声望，扣除该阵营已结算的兑换开支。 */
	UFUNCTION(BlueprintPure, Category="角色|声望", DisplayName="获取阵营声望")
	int32 GetReputation(ELxReputationFaction Faction) const;

	/** 已获得的市政荣誉称号，无相关贡献时返回空文本。 */
	UFUNCTION(BlueprintPure, Category="角色|称号", DisplayName="获取荣誉称号")
	FText GetHonorTitle() const;

	/** 格式化NPC所展示的个人声望和称号记录。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|任务", DisplayName="获取市民记录")
	FText GetCivicRecordText() const;

	/** 在兑换开始前预扣声望，无权威或余额不足时拒绝。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|任务", DisplayName="扣除声望")
	bool SpendReputation(ELxReputationFaction Faction, int32 Amount);

	/** 背包结算失败时还原本次预扣。 */
	UFUNCTION(BlueprintCallable, Category="角色|物品事务|任务", DisplayName="返还声望")
	void RefundReputation(ELxReputationFaction Faction, int32 Amount);

	/** 返回需要写入个人档的声望开支。 */
	UFUNCTION(BlueprintPure, Category="角色|物品事务|任务", DisplayName="获取声望消耗")
	TArray<int32> GetReputationSpent() const;

	/** 验证旧档或恢复各阵营声望开支。 */
	bool RestoreReputationSpent(const TArray<int32>& Values, bool bApply);

	/** 角色正式承伤后的结果。 */
	UPROPERTY(BlueprintAssignable, Category="角色|数据事务|效果处理", DisplayName="受到伤害事件")
	FLxTransactionDamageReceived OnCharacterDamageReceived;

	/** 伤害计算结果，含预览。 */
	UPROPERTY(BlueprintAssignable, Category="角色|数据事务|效果处理", DisplayName="伤害计算完成")
	FLxTransactionDamageCalculated OnDamageCalculationFinished;

	/** 用来源标识生成稳定句柄。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|效果缓存", DisplayName="根据来源生成缓存句柄")
	static FName MakeEffectCacheHandle(const FLxEffectSourceContext& SourceContext);

	/** 获取本角色的伤害计算流程，供蓝图单独预览计算节点，不返回组件或业务模块。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|效果处理", DisplayName="获取伤害计算流程")
	ULxManagedDamageCalculationFlow* GetDamageCalculationFlow() const;

	/** 角色是否处于脱战冷却期。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|效果处理", DisplayName="近期是否参与战斗")
	bool HasRecentCombatActivity() const;

	/** 本地投递完整效果包，包含伤害和普通词条。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果传递", DisplayName="应用角色效果包")
	bool ApplyEffectPackage(const FLxEffectPackage& Package);

	/** 解除本角色由野外怪物施加的中毒。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果处理", DisplayName="解除怪物中毒")
	void ClearMonsterPoison();

	/** 查询八秒内队长的最近目标或队伍威胁。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|效果处理", DisplayName="查询队伍近期交战角色")
	ALxBaseCharacter* GetRecentPartyContact(bool bThreat) const;

	/** 处理技能命中效果。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果处理", DisplayName="处理技能命中效果")
	void ProcessSkillHitEffects(ULxSkill* SourceSkill, const TArray<FLxSkillEntryPackage>& InSkillEntryPackages, const TArray<AActor*>& HitTargets, bool bPersistentEffect = false, ALxSkillUnitActor* PersistentSourceSkillUnit = nullptr);

	/** 解除持续技能效果。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果处理", DisplayName="解除持续技能效果")
	void RemovePersistentSkillEffects(ALxSkillUnitActor* SourceSkillUnit, const TArray<AActor*>& EffectTargets);

	/** 构建输出效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果处理", DisplayName="构建输出效果包")
	bool BuildOutgoingEffectPackage(const FLxEffectPackage& InSourceEffectPackage, AActor* TargetActor, FLxEffectPackage& OutEffectPackage);

	/** 接收输入效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果处理", DisplayName="接收输入效果包")
	bool ReceiveIncomingEffectPackage(const FLxEffectPackage& InEffectPackage, FLxDamageReceiveResult& OutDamageReceiveResult, bool bApplyResult = true);

	/** 应用或更新缓存效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果缓存", DisplayName="应用或更新缓存效果包")
	bool ApplyOrUpdateCachedEffectPackage(FName EffectCacheHandle, const FLxEffectPackage& InEffectPackage);

	/** 移除缓存效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果缓存", DisplayName="移除缓存效果包")
	bool RemoveCachedEffectPackage(FName EffectCacheHandle);

	/** 清空缓存效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果缓存", DisplayName="清空缓存效果包")
	void ClearCachedEffectPackages();

	/** 获取缓存效果包数量。 */
	UFUNCTION(BlueprintPure, Category="角色|数据事务|效果缓存", DisplayName="获取缓存效果包数量")
	int32 GetCachedEffectPackageCount() const;

	/** 向目标发送效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果传递", DisplayName="向目标发送效果包")
	bool SendEffectPackageToTarget(const FLxEffectPackage& InEffectPackage, AActor* TargetActor);

	/** 向多个目标发送效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果传递", DisplayName="向多个目标发送效果包")
	void SendEffectPackageToTargets(const FLxEffectPackage& InEffectPackage, const TArray<AActor*>& TargetActors);

	/** 接收效果包。 */
	UFUNCTION(BlueprintCallable, Category="角色|数据事务|效果传递", DisplayName="接收效果包")
	bool ReceiveEffectPackage(const FLxEffectPackage& InEffectPackage);

	/** 提交新技能背包中的技能，服务端按编号重新校验目标、物品和施法状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|施法", DisplayName="提交技能释放输入")
	bool SubmitSkillInput(FGameplayTag SkillId, ELxSkillReleaseInputState Input, const FLxSkillCastContext& Context, FGuid RuneId);

	/** 取消当前占用，不影响独立运行的其他开关技能。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|战斗|施法", DisplayName="取消当前施法")
	bool CancelManagedCast();

	/** 获取施法业务状态。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|施法", DisplayName="获取当前施法状态")
	ELxSkillCastState GetManagedCastState() const;

	/** 获取本次动作的唯一编号，供命中窗口核对。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|施法", DisplayName="获取当前施法动作编号")
	FGuid GetManagedCastId() const;

	/** 查询当前按住充能的进度。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|施法", DisplayName="获取施法充能进度")
	float GetCastCharge() const;

	/** 查询指定开关技能是否正在维持。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|施法", DisplayName="开关技能是否开启")
	bool IsManagedToggleActive(FGameplayTag SkillId) const;

	/** 通知界面和行为逻辑施法状态发生变化。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="施法状态变化")
	FLxCombatStateEvent OnSkillCastStateChanged;

	/** 同步按住技能的供能进度。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="施法充能变化")
	FLxCombatChargeEvent OnCastChargeChanged;

	/** 普通攻击，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="普通攻击")
	bool Attack(FGameplayTag Skill = FGameplayTag());

	/** 按住普通攻击，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="按住普通攻击")
	bool BeginBasicAttack(FGameplayTag Skill = FGameplayTag());

	/** 松开普通攻击，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="松开普通攻击")
	bool EndBasicAttack(FVector Direction = FVector::ZeroVector);

	/** 设置魔力箭蓄力，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="设置魔力箭蓄力")
	bool SetMagicArrowHeld(bool bPressed, FVector Direction = FVector::ZeroVector);

	/** 选择箭矢，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="选择箭矢")
	bool SelectBowAmmo(FGameplayTag Ammo);

	/** 设置持盾格挡，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="设置持盾格挡")
	bool SetBlocking(bool bPressed);

	/** 后撤闪避，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="后撤闪避")
	bool Dodge();

	/** 侧跳闪避，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="侧跳闪避")
	bool SideHop(bool bLeft, FVector Facing);

	/** 取消战斗动作，客户端返回提交结果，最终由服务端校验。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|输入", DisplayName="取消战斗动作")
	bool CancelCombatAction();

	/** 获取战斗动作快照。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取战斗动作快照")
	FLxCombatActionSnapshot GetCombatAction() const;

	/** 获取近身战斗状态。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取近身战斗状态")
	ELxCloseCombatState GetCloseCombatState() const;

	/** 近身战斗是否空闲。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="近身战斗是否空闲")
	bool IsCloseCombatIdle() const;

	/** 获取拉弦幅度。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取拉弦幅度")
	float GetBowDraw() const;

	/** 是否正在拉弓。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否正在拉弓")
	bool IsDrawingBow() const;

	/** 是否正在举盾。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否正在举盾")
	bool IsHoldingShield() const;

	/** 是否正在闪避。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否正在闪避")
	bool IsDodging() const;

	/** 是否装备盾牌。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否装备盾牌")
	bool HasShield() const;

	/** 是否装备弓。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否装备弓")
	bool HasBow() const;

	/** 是否装备连发弩。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否装备连发弩")
	bool HasRepeatingCrossbow() const;

	/** 是否装备近战武器。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否装备近战武器")
	bool HasMeleeWeapon() const;

	/** 机关弩正在装填。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="机关弩正在装填")
	bool IsCrossbowReloading() const;

	/** 机关弩剩余弹数。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="机关弩剩余弹数")
	int32 GetCrossbowShotsRemaining() const;

	/** 获取当前箭种。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取当前箭种")
	FGameplayTag GetBowAmmo() const;

	/** 获取当前近战请求。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取当前近战请求")
	FLxMeleeAttackRequest GetCurrentAttackRequest() const;

	/** 获取当前格挡请求。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="获取当前格挡请求")
	FLxBlockRequest GetCurrentBlockRequest() const;

	/** 获取当前弓弦上的搭箭位置，供角色手部动画使用。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|远程", DisplayName="获取搭箭位置")
	bool GetBowNock(FVector& Position) const;

	/** 查询招式是否属于当前主手。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|查询", DisplayName="是否为当前武器普攻")
	bool IsBasicAttackSkill(FGameplayTag Skill) const;

	/** 本机命中检测须同时核对接触部件与来向。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|格挡", DisplayName="判定盾面接触")
	bool CanBlockContact(const UPrimitiveComponent* Contact, FVector IncomingDirection) const;

	/** 开始有明确碰撞来源的攻击，可绑定本次技能编号。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|战斗|近战", DisplayName="开始近战攻击")
	bool StartAttack(const FLxMeleeAttackRequest& Request, FGuid CastId);

	/** 仅结束对应技能组的近战。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|战斗|近战", DisplayName="结束近战攻击")
	bool EndAttack(ULxSkillUnitGroup* Group = nullptr);

	/** 以角色的自定义盾面举盾。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|战斗|格挡", DisplayName="开始格挡")
	bool StartBlock(const FLxBlockRequest& Request);

	/** 盾面和方向有效后执行最终格挡规则，蓝图可接入破防判定。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="角色|战斗|格挡", DisplayName="判定格挡是否成功")
	bool EvaluateBlockHit(const FLxBlockHitResult& Contact) const;
	/** 缺省规则要求攻击来源有效且处于有效格挡时间。 */
	virtual bool EvaluateBlockHit_Implementation(const FLxBlockHitResult& Contact) const;

	/** 判断是否位于武器或拳头的有效期。 */
	UFUNCTION(BlueprintPure, Category="角色|战斗|近战", DisplayName="近战伤害窗口是否开启")
	bool IsDamageWindowOpen() const { return GetCombatAction().bWindow; }

	/** 主动结束格挡。 */
	UFUNCTION(BlueprintCallable, Category="角色|战斗|格挡", DisplayName="结束格挡")
	bool EndBlock();

	/** 由权威逻辑提交自定义水平闪避。 */
	bool TryDodgeInDirection(FVector Direction, float Seconds = 0.64f, bool bRecovery = false, float Meters = 1.90f);
	/** 由权威逻辑提交面向目标的侧跳。 */
	bool TrySideHop(FVector Facing, FVector Exit, float Seconds, float Meters = 1.90f);
	/** 仅取消编号仍匹配的即时动作。 */
	void CancelInstantAction(FGuid Id);

	/** 近战命中事件。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="近战命中")
	FLxTransactionMeleeAttackHit OnMeleeAttackHit;

	/** 近战结束事件。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="近战结束")
	FLxTransactionMeleeAttackEnded OnMeleeAttackEnded;

	/** 格挡命中事件。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="格挡命中")
	FLxTransactionBlockHit OnBlockHit;

	/** 格挡结束事件。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="格挡结束")
	FLxTransactionBlockEnded OnBlockEnded;

	/** 战斗动作变化事件。 */
	UPROPERTY(BlueprintAssignable, Category="角色|战斗|事件", DisplayName="战斗动作变化")
	FLxTransactionCombatActionChanged OnCombatActionChanged;

	/** 设置行为动作。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|行为控制", DisplayName="设置行为动作")
	void SetBehaviorMotion(ELxCharacterMotionType InMotionType);

	/** 获取当前运动类型。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取当前运动类型")
	ELxCharacterMotionType GetCurrentMotionType() const;

	/** 获取请求行为动作。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取请求行为动作")
	ELxCharacterMotionType GetRequestedBehaviorMotionType() const;

	/** 执行角色移动输入。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="执行角色移动输入")
	void HandleMoveInput(const FVector2D& InMoveValue);

	/** 执行角色跳跃输入。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="执行角色跳跃输入")
	void HandleJumpInput(bool bPressed);

	/** 执行角色视角输入。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="执行角色视角输入")
	void HandleLookInput(const FVector2D& InLookValue);

	/** 请求移动到目标，位置及到达距离均以米计。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="请求移动到目标")
	bool RequestMoveToActor(AActor* InTargetActor, float InAcceptanceRadius, bool bIncludeCollisionRadii = true);

	/** 请求移动到位置，位置及到达距离均以米计。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="请求移动到位置")
	bool RequestMoveToLocation(FVector InTargetLocation, float InAcceptanceRadius);

	/** 直接移动到位置，位置及到达距离均以米计。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="直接移动到位置")
	bool RequestMoveToLocationDirect(FVector InTargetLocation, float InAcceptanceRadius);

	/** 停止角色移动。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="停止角色移动")
	void StopActiveMovement();

	/** 是否正在寻路移动。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="是否正在寻路移动")
	bool IsNavigationMoving() const;

	/** 增加行为状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="增加行为状态")
	void AddBehaviorState(FGameplayTag InBehaviorStateTag);

	/** 移除行为状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="移除行为状态")
	void RemoveBehaviorState(FGameplayTag InBehaviorStateTag);

	/** 是否拥有行为状态。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="是否拥有行为状态")
	bool HasBehaviorState(FGameplayTag InBehaviorStateTag) const;

	/** 获取全部行为状态。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取全部行为状态")
	FGameplayTagContainer GetActiveBehaviorStateTags() const;

	/** 处于战斗架势。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="处于战斗架势")
	bool IsCombatStanceActive() const;

	/** 设置智能角色交战状态。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|行为控制", DisplayName="设置智能角色交战状态")
	void SetAICombatEngaged(bool bEngaged);

	/** 设置武器架势覆盖。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|行为控制", DisplayName="设置武器架势覆盖")
	void SetInstantWeaponStance(bool bOverride, bool bActive);

	/** 增加朝向控制请求。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="增加朝向控制请求")
	void AddFacingControlRequest();

	/** 释放朝向控制请求。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="释放朝向控制请求")
	void RemoveFacingControlRequest(float InHoldDuration = -1.00f);

	/** 刷新战斗朝向保持。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="刷新战斗朝向保持")
	void RefreshFacingControl(float InHoldDuration = -1.00f);

	/** 设置期望朝向。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="设置期望朝向")
	void SetDesiredFacingDirection(FVector InWorldDirection);

	/** 获取攻击朝向。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取攻击朝向")
	FVector GetAttackFacingDirection() const;

	/** 是否正在控制朝向。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="是否正在控制朝向")
	bool IsFacingControlActive() const;

	/** 增加移动转向锁。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="增加移动转向锁")
	void AddMoveRotationLock();

	/** 移除移动转向锁。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="移除移动转向锁")
	void RemoveMoveRotationLock();

	/** 允许移动转向。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="允许移动转向")
	bool CanRotateByMoveInput() const;

	/** 刷新基础行为状态。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="刷新基础行为状态")
	void RefreshBaseBehaviorState();

	/** 发送基础动画运动信号。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="发送基础动画运动信号")
	void SendBaseAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 发送动作动画运动信号。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="发送动作动画运动信号")
	void SendActionAnimationMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 重发基础动画运动信号。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|行为控制", DisplayName="重发基础动画运动信号")
	void ResendCurrentBaseAnimationMotionSignal();

	/** 获取当前基础运动信号。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取当前基础运动信号")
	FLxCharacterMotionSignal GetCurrentBaseMotionSignal() const;

	/** 获取当前动作运动信号。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|行为控制", DisplayName="获取当前动作运动信号")
	FLxCharacterMotionSignal GetCurrentActionMotionSignal() const;

	/** 设置移动速度配置。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|基础运动", DisplayName="设置移动速度配置")
	bool SetMovementConfig(const FLxAIMovementConfig& InConfig);

	/** 获取移动速度配置。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取移动速度配置")
	FLxAIMovementConfig GetMovementConfig() const;

	/** 获取移动速度倍率。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取移动速度倍率")
	float GetMovementSpeedMultiplier() const;

	/** 获取高速基准速度（米每秒）。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取高速基准速度（米每秒）")
	float GetHighSpeedThreshold() const;

	/** 设置冲刺输入。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|基础运动", DisplayName="设置冲刺输入")
	void SetSprintRequested(bool bRequested);

	/** 是否请求冲刺。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="是否请求冲刺")
	bool IsSprintRequested() const;

	/** 刷新运行时体型导航。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|基础运动", DisplayName="刷新运行时体型导航")
	void RefreshRuntimeBodyNavigation();

	/** 获取网格尺寸（米）。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取网格尺寸（米）")
	FVector GetRuntimeMeshBoundsSize() const;

	/** 获取导航代理半径（米）。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取导航代理半径（米）")
	float GetRuntimeNavigationAgentRadius() const;

	/** 获取导航代理高度（米）。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|基础运动", DisplayName="获取导航代理高度（米）")
	float GetRuntimeNavigationAgentHeight() const;

	/** 尝试开始飞行。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|飞行", DisplayName="尝试开始飞行")
	bool TryStartFlight(const FLxCharacterFlightConfig& Config, UObject* Source);

	/** 停止飞行。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色|运动|飞行", DisplayName="停止飞行")
	void StopFlight(UObject* Source = nullptr);

	/** 是否正在飞行。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|飞行", DisplayName="是否正在飞行")
	bool IsFlying() const;

	/** 飞行是否由指定来源维持。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|飞行", DisplayName="飞行是否由指定来源维持")
	bool IsFlightOwnedBy(UObject* Source) const;

	/** 获取飞行状态。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|飞行", DisplayName="获取飞行状态")
	FLxCharacterFlightState GetFlightState() const;

	/** 接收基础运动信号。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|动画处理", DisplayName="接收基础运动信号")
	void ReceiveBaseMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 接收动作运动信号。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|动画处理", DisplayName="接收动作运动信号")
	void ReceiveActionMotionSignal(const FLxCharacterMotionSignal& InMotionSignal);

	/** 设置技能动作姿势保持。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|动画处理", DisplayName="设置技能动作姿势保持")
	void SetSkillActionPoseHeld(bool bHeld);

	/** 获取当前基础动画信号。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动画处理", DisplayName="获取当前基础动画信号")
	FLxCharacterAnimationSignal GetCurrentBaseAnimationSignal() const;

	/** 获取当前动作动画信号。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动画处理", DisplayName="获取当前动作动画信号")
	FLxCharacterAnimationSignal GetCurrentActionAnimationSignal() const;

	/** 获取当前动画行为状态。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动画处理", DisplayName="获取当前动画行为状态")
	FGameplayTagContainer GetCurrentBehaviorStateTags() const;

	/** 获取当前动作集。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动画处理", DisplayName="获取当前动作集")
	ULxMotionSet* GetActiveMotionSet() const;

	/** 转换为动画信号。 */
	UFUNCTION(BlueprintPure, Category="角色|运动|动画处理", DisplayName="转换为动画信号")
	FLxCharacterAnimationSignal ConvertMotionSignalToAnimationSignal(const FLxCharacterMotionSignal& InMotionSignal) const;

	/** 提交角色动画通知。 */
	UFUNCTION(BlueprintCallable, Category="角色|运动|动画处理", DisplayName="提交角色动画通知")
	void NotifyAnimationEvent(const FLxCharacterAnimationEvent& Event);

	/** 行为状态变化通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="行为状态变化")
	FLxTxnBehaviorStateChanged OnBehaviorStateChanged;

	/** 基础运动信号变化通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="基础运动信号变化")
	FLxTxnBaseMotionSignalChanged OnBaseMotionSignalChanged;

	/** 动作运动信号变化通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="动作运动信号变化")
	FLxTxnActionMotionSignalChanged OnActionMotionSignalChanged;

	/** 战斗架势变化通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="战斗架势变化")
	FLxTxnCombatStanceChanged OnCombatStanceChanged;

	/** 飞行状态变化通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="飞行状态变化")
	FLxTxnFlightStateChanged OnFlightStateChanged;

	/** 角色动画通知通知。 */
	UPROPERTY(BlueprintAssignable, Category="角色|运动|事件", DisplayName="角色动画通知")
	FLxTxnAnimationEvent OnAnimationEvent;

protected:
	/** 项目角色在游戏开始时自动补齐新运动入口，手动挂载时复用现有组件。 */
	virtual void BeginPlay() override;

private:
	friend class ULxCharacterMovementManagementComponent;
	friend class ULxMotionEventModule;
	/** 战斗模块只提交动作快照，运动模块负责状态与表现。 */
	void PresentCombatAction(const FLxCombatActionSnapshot& Snapshot);
	friend class ULxManagedAnimationModule;
	friend class ULxManagedBehaviorModule;
	friend class ULxLifecycleAttributeDataModule;
	/** 按当前生命周期应用移动占用。 */
	void ApplyLifeMovement(bool bAlive);
	friend class ULxManagedCombatMotion;
	friend class ALxManagedWeaponContact;
	friend class ALxManagedArrow;
	friend class ULxManagedMeleeModule;
	friend class ULxManagedGuardModule;
	friend class ULxManagedRangedModule;
	friend class ULxManagedBasicModule;
	/** 本角色唯一的战斗命令提交入口。 */
	bool SendCombatCommand(ELxCombatCommand Command, FGameplayTag Skill = {}, FVector Direction = FVector::ZeroVector);
	/** 通知防御方已确认的格挡。 */
	bool ConfirmBlock(const FLxBlockHitResult& Hit);
	/** 绑定本次武器流程的命中分支。 */
	bool AttachWeaponContact(ALxManagedWeaponContact* Contact);
	friend class ULxCharacterCombatManagementComponent;
	friend class ULxManagedSkillCastModule;

	/** 内部解析战斗功能。 */
	ULxCharacterCombatManagementComponent* ResolveCombat() const;
	friend class ULxCharacterMovementControlComponent;
	friend class ULxManagedDisplacementModule;
	friend class ULxManagedFacingModule;
	friend class ULxManagedLocomotionModule;
	/** 只在事务内部解析角色物理控制能力。 */
	ULxCharacterMovementControlComponent* ResolveMovementControl() const;
	/** 读取动作对移动速度的约束。 */
	float GetActionMovementFactor() const;
	/** 查询当前实际速度对应的步态。 */
	ELxCharacterMotionType ResolveGait(float Speed) const;
	/** 消费一次跳跃输入标记。 */
	bool ConsumeJumpStart();
	/** 行为状态改变时通知物理控制重算上限。 */
	void RefreshPhysicalSpeed();
	/** 转发攻击朝向占用。 */
	void ReportAttackFacing(bool bActive);
	/** 发布朝向变化，不重复发送客户端请求。 */
	void ReportControlState(FGameplayTag Tag, bool bActive);
	/** 执行战斗模块已经同意的位移请求。 */
	bool PerformDodge(FVector Direction, FVector Facing, float Seconds, float Meters, bool bSide);
	/** 撤销运动源及它持有的朝向。 */
	void StopDodge();
	/** 内部解析运动功能。 */
	ULxCharacterMovementManagementComponent* ResolveMovement() const;
	/** 检查角色能否接受新的技能动作。 */
	bool CanPlayCastMotion() const;
	/** 请求播放指定施法动作。 */
	bool BeginCastMotion(FGuid Id, FGameplayTag Skill, ELxCharacterMotionType Motion);
	/** 申请维持当前施法姿势。 */
	void HoldCastMotion(FGuid Id, bool bHeld);
	/** 仅停止属于本次施法的动作。 */
	void EndCastMotion(FGuid Id);
	/** 建立或释放施法朝向请求。 */
	void SetCastFacing(bool bActive, FVector Direction);
	/** 更新施法朝向。 */
	void UpdateCastFacing(FVector Direction);
	/** 接收运动组件验证过的动画事件。 */
	void NotifyCastMotion(const FLxCharacterAnimationEvent& Event);

	friend class ULxManagedEffectProcessModule;
	friend class ULxManagedEffectTransferModule;
	friend class ULxManagedEffectCacheModule;

	/** 将已经剥离伤害的剩余效果交给词条模块处理一次。 */
	void DispatchResolvedEntries(const FLxEffectPackage& Package);

	/** 更新常驻来源的完整缓存并执行数值替换。 */
	void ReplacePersistentSource(const FLxEffectPackage& Package);

	friend class ULxCharacterItemManagementComponent;
	friend class ULxEntryEffectDataModule;

	/** 仅在事务组件内部解析当前角色的词条处理模块。 */
	ULxEntryEffectDataModule* ResolveEntryEffects() const;

	/** 按来源转发物品数据变化，不传递业务组件对象。 */
	void RefreshItemEntries(ELxCharacterEntrySource Source, ULxItemBase* UsedItem = nullptr);

	/** 将背包扩容等已经生成的效果包交给词条模块。 */
	void SubmitItemEffects(const FLxEffectPackage& Package);

	/** 读取一次增益的激活、结束时刻和来源维持规则。 */
	bool ReadBuffTiming(ULxBuff* Buff, double& Start, double& End, bool& bMaintained) const;

	/** 写入增益显示剩余秒数，批量处理后统一刷新网络快照。 */
	void UpdateBuffRemaining(ULxBuff* Buff, float Seconds);

	/** 发布本次计时处理产生的增益快照。 */
	void PublishBuffTiming();

	/** 在组件内部解析已经注册的角色物品功能。 */
	ULxCharacterItemManagementComponent* ResolveItems() const;

	friend class ULxCharacterDataManagementComponent;

	/** 仅供事务接口内部解析本角色已注册的数据管理功能。 */
	ULxCharacterDataManagementComponent* ResolveDataManagement() const;

	/** 转发基础属性快照变化。 */
	void ForwardTypedAttributeSnapshotChanged(const FLxTypedAttributeSnapshot& Snapshot);

	/** 转发状态标签变化。 */
	void ForwardStateTagsChanged(FGameplayTag CategoryTag, const FGameplayTagContainer& StateTags);

	/** 转发生命周期变化。 */
	void ForwardLifecycleStateChanged(bool bAlive, FGameplayTag StateTag);

	friend class ULxCharacterComponentBase;

	/** 注册同一角色的功能组件，拒绝覆盖已有的有效注册。 */
	void RegisterFeature(ULxCharacterComponentBase& Component);

	/** 只移除由该组件建立的注册。 */
	void UnregisterFeature(ULxCharacterComponentBase& Component);

	/** 角色持有组件生命周期，注册表不延长组件寿命，也不参与序列化。 */
	TMap<ELxCharacterFeature, TWeakObjectPtr<ULxCharacterComponentBase>> Features;
};
