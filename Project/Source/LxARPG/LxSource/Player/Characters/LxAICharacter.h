#pragma once

#include "CoreMinimal.h"
#include "LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAITypes.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxAIBehaviorTreeAsset.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxCombatInteractionTree.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxInstantCombatTree.h"
#include "LxARPG/LxSource/Model/Attribute/DataType/LxTypedAttributeData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxARPG/LxSource/World/AISpawn/LxFieldEncounter.h"
#include "LxAICharacter.generated.h"

class ALxAISpawnPointActor;
class ALxPlayerCharacter;
class ULxAIBehaviorTreeAsset;
class ULxMonsterBehaviorWidget;
class ULxMonsterDamageWidget;
class UUserWidget;
class UWidgetComponent;
class USphereComponent;
struct FLxDamageReceiveResult;

/** 原地转化前，角色自己的行为树提供的攻击能力。 */
struct FLxInheritedSummonAttack
{
	/** 原行为使用的技能物品标签。 */
	FGameplayTag Skill;
	/** 技能允许的释放距离（米）。 */
	float RangeMeters = 0.00f;
	/** 远程技能是否需要专用的远程攻击动作通道。 */
	bool bRangedMotion = false;
};

/** 怪物死亡时单独判定的一项掉落配置。 */
USTRUCT(BlueprintType, meta=(DisplayName="怪物死亡掉落条目"))
struct FLxMonsterDeathLoot
{
	GENERATED_BODY()

	/** 命中时生成的物品和数量。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="死亡掉落", meta=(DisplayName="物品"))
	FLxItemQuote Item;

	/** 该项独立命中的概率，1.00 表示必定掉落。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="死亡掉落",
		meta=(DisplayName="掉落概率", ClampMin="0.00", ClampMax="1.00"))
	float Chance = 1.00f;
};

/** 由配置驱动的AI角色类型，继承角色通用属性、技能和战斗组件。 */
UCLASS(Blueprintable, DisplayName="AI控制角色")
class LXARPG_API ALxAICharacter : public ALxBaseCharacter
{
	GENERATED_BODY()

public:
	/** 创建使用新行为树配置的AI控制角色。 */
	ALxAICharacter();

	/** 可选的个人巡逻路线，只覆盖路线闲逛指令，留空沿用 NPC 行为树中的路线。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色配置|AI", DisplayName="NPC行动路线",
		meta=(Categories="AI.路线", ToolTip="仅对路线闲逛生效。留空时使用行为树配置的导航路线ID。"))
	FGameplayTag NpcRouteOverride;

	/** 任务击杀分类，子标签同时计入其父类目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="任务|怪物", DisplayName="怪物种类", meta=(Categories="角色.怪物"))
	FGameplayTag QuestMonsterKind;

	/** 获取当前角色显式设置或从项目配置继承的怪物种类。 */
	UFUNCTION(BlueprintPure, Category="任务|怪物", DisplayName="获取怪物种类")
	FGameplayTag GetQuestMonsterKind() const;

	/** 开启后，附近玩家可以通过交互邀请角色入队。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|队友", DisplayName="允许邀请入队")
	bool bRecruitable = false;
	/** 只给可驯服的野兽开启；兽人种族、怪物身份和骑乘标记不代表野兽。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="伙伴|转化", DisplayName="允许驯服的野兽")
	bool bTameableBeast = false;
	/** 关闭后即使走了怪物死亡流程，也不能由玩家复活为召唤物。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="伙伴|转化", DisplayName="允许复活为召唤物")
	bool bAllowSummonRevival = true;
	/** 判定该角色是否为存活且未受他人控制的可驯服野兽。 */
	UFUNCTION(BlueprintPure, Category="伙伴|转化", DisplayName="是否为可驯服野兽")
	bool IsTameableBeast() const;
	/** 驯化完成后仍保留野兽特征，供兽王计算伙伴共鸣。 */
	bool HasTameableNature() const { return bTameableBeast; }
	/** 只有生命周期已确认死亡的普通怪物才能被复活。 */
	UFUNCTION(BlueprintPure, Category="伙伴|转化", DisplayName="能否复活为召唤物")
	bool CanRaiseAsSummon() const;
	/** 返回游戏世界中的施法判定点，倒地后跟随布娃娃而非原胶囊。 */
	FVector GetCompanionTargetLocation() const;
	/** 服务端切换为召唤图前记录原有攻击技能，无需运行原树的控制逻辑。 */
	void RememberSummonAttack();
	/** 按原图顺序读取可供空标签攻击节点选用的技能。 */
	TConstArrayView<FLxInheritedSummonAttack> GetInheritedSummonAttacks() const { return InheritedSummonAttacks; }
	/** 空值使用内置跟随和协战图。原角色树始终保留。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="伙伴|队友", DisplayName="入队行为树")
	TObjectPtr<ULxTeammateBehaviorTree> TeammateTree;
	/** 召唤技能可以单独覆盖此配置，空值使用内置指令图。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="伙伴|召唤", DisplayName="召唤行为树")
	TObjectPtr<ULxSummonBehaviorTree> SummonTree;
	/** 自爆只命中范围内可见的敌人。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="伙伴|召唤", DisplayName="自爆半径（米）", meta=(ClampMin="0.50", Units="m", Delta="0.01"))
	float BlastRadiusMeters = 3.00f;
	/** 基础伤害送入正式的属性与减伤结算。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="伙伴|召唤", DisplayName="自爆基础伤害", meta=(ClampMin="0.00"))
	float BlastDamage = 100.00f;
	/** 返回队长或召唤主人，独立活动时为空。 */
	UFUNCTION(BlueprintPure, Category="伙伴", DisplayName="获取队长")
	ALxPlayerCharacter* GetPartyLeader() const;
	/** 召唤身份持续到销毁，避免死亡后被当作普通怪物掉落。 */
	UFUNCTION(BlueprintPure, Category="伙伴", DisplayName="是否为召唤物")
	bool IsSummonedCompanion() const { return bSummonedCompanion; }
	/** 可用于播放自爆特效，仅在指令实际生效时触发。 */
	UFUNCTION(BlueprintImplementableEvent, Category="伙伴|召唤", DisplayName="召唤物自爆表现")
	void OnCompanionBlast(FVector Location, float RadiusMeters);
	/** 返回本角色用于伙伴交互的被动范围。 */
	USphereComponent* GetPartyRange() const;

	/** 绑定受击事件及角色信息显示。 */
	virtual void InitialCharacterInformation() override;
	/** 将正式刷怪点归属同步给客户端的显示逻辑。 */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 获取角色类型选用的行为树配置。 */
	UFUNCTION(BlueprintPure, Category="角色配置|AI", DisplayName="获取AI分析配置资产")
	ULxAIBehaviorTreeAsset* GetAIBehaviorTreeAsset() const { return AIBehaviorTreeAsset; }

	/** 获取角色启用的战斗反应分支。 */
	const ULxCombatInteractionTree* GetCombatInteractionTree() const { return CombatInteractionTree; }

	/** 获取角色可选的即时战斗规则资产。 */
	const ULxInstantCombatTree* GetInstantCombatTree() const { return Cast<ULxInstantCombatTree>(GetCharacterBehaviorTree()); }

	/** 获取角色当前使用的 NPC 或即时战斗事件行为树。 */
	UFUNCTION(BlueprintPure, Category="角色配置|AI", meta=(DisplayName="获取当前角色事件行为树"))
	ULxEventBehaviorTree* GetCharacterBehaviorTree() const;
	/** 在服务端切换事件行为树，传空则使用旧版 AI 行为树配置。 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="角色配置|AI", meta=(DisplayName="切换角色事件行为树"))
	bool SetCharacterBehaviorTree(ULxEventBehaviorTree* NewTree);
	/** 判断当前角色是否运行 NPC 行为树。 */
	bool UsesNpcBehaviorTree() const { return Cast<ULxNpcBehaviorTree>(GetCharacterBehaviorTree()) != nullptr; }
	/** 将 NPC 行为树的免伤开关与正式无敌状态合并。 */
	virtual bool IsInvulnerable() const override;

	/** 当前角色是否由行为树自动控制。 */
	UFUNCTION(BlueprintPure, Category="角色配置|AI", DisplayName="是否启用AI自动控制")
	bool IsAIAutomaticControlEnabled() const { return PartyLeader != nullptr || (!bSummonedCompanion && bEnableAIAutomaticControl); }

	/** 根据自身配置和目标阵营属性计算基础目标关系。 */
	UFUNCTION(BlueprintPure, Category="AI|感知", DisplayName="分析目标基础关系")
	ELxAITargetRelation ResolveBaseTargetRelation(const ALxBaseCharacter* InTargetCharacter) const;

	/** 获取角色当前生命值占上限的比例。 */
	UFUNCTION(BlueprintPure, Category="AI|分析", DisplayName="获取AI生命比例")
	float GetCurrentHealthRatio() const;

	/** 返回有效攻击给对手施加中毒的概率。 */
	float GetPoisonHitChance() const { return PoisonHitChance; }

	/** 生命值归零时是否由已启用的行为树接管死亡流程。 */
	virtual bool ShouldDeferDeathToBehaviorTree() const;

	/** 绑定负责生成当前角色的刷怪点；可在延迟生成完成前注入，传空指针解除绑定。 */
	UFUNCTION(BlueprintCallable, Category="AI|刷怪点", DisplayName="设置所属刷怪点")
	void SetSpawnPoint(ALxAISpawnPointActor* InSpawnPoint);

	/** 获取所属刷怪点；点位销毁或卸载后返回空指针，不会延长其生命周期。 */
	UFUNCTION(BlueprintPure, Category="AI|刷怪点", DisplayName="获取所属刷怪点")
	ALxAISpawnPointActor* GetSpawnPoint() const;
	/** 当前怪物的固定区域与强度，非野外角色保持零档。 */
	const FLxFieldEncounter& GetFieldEncounter() const { return FieldEncounter; }
	/** 为血条或目标栏提供当前怪物等级。 */
	UFUNCTION(BlueprintPure, Category="怪物|野外", DisplayName="获取野外怪物等级")
	int32 GetFieldLevel() const { return FieldEncounter.Level; }
	/** 伤害即将扣至零时记录玩家来源，兼容等待演出结束才确认死亡的首领。 */
	void RecordFieldKiller(AActor* Source);
	/** 本实例专用的标记点；未指定时使用刷怪点或初始放置位置。 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="角色配置|AI", meta=(DisplayName="演出归位标记点"))
	TObjectPtr<class ALxAIPointActor> PerformanceHomePoint;


	/** 判断本角色属于使用长驻留尸体与地面掉落的怪物。 */
	bool UsesMonsterDeath() const;

	/** 获取物理尸体在世界中保留的秒数。 */
	float GetCorpseLifetimeSeconds() const { return FMath::Max(1.00f, CorpseLifetimeSeconds); }

	/** 在生命周期首次确认怪物死亡时生成掉落并隐藏生命条。 */
	void HandleMonsterDeath();
	/** 将抽中的同类掉落合并，并沿用现有房主复制功能创建物品。 */
	void SpawnMonsterLoot(const TArray<FLxItemQuote>& Rewards);

	/** 切换怪物信息条，避免尸体或复活后显示状态残留。 */
	void SetMonsterInfoVisible(bool bVisible);

	/** 仅切换独立的 AI 行为界面。 */
	UFUNCTION(BlueprintCallable, Category="怪物界面", meta=(DisplayName="设置怪物AI行为界面可见"))
	void SetMonsterBehaviorVisible(bool bVisible);

	/** 从权威控制器接收当前行为节点类型。 */
	void SetMonsterBehaviorAction(ELxAIBehaviorAction Action);

protected:
	/** 收到实际伤害时立即将攻击者写入当前AI的敌对记忆。 */
	UFUNCTION(Category="AI|感知", DisplayName="处理AI受到伤害")
	void HandleAIReceivedDamage(const FLxDamageReceiveResult& DamageReceiveResult, AActor* AttackerActor);

	/** 角色属性变化后刷新全部AI角色信息界面的生命值显示。 */
	UFUNCTION(Category="AI|场景界面", DisplayName="处理AI属性变化")
	void HandleAIAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot);

	/** 绑定属性变化事件，并立即刷新场景中已经创建的AI角色信息界面。 */
	void BindCharacterInfoWidgets();

	/** 将当前生命比例推送给角色身上的全部AI角色信息界面。 */
	void RefreshCharacterInfoWidgetsHealth() const;

	/** 当前角色持有的刷怪点弱引用，作为运行时归属同步到客户端。 */
	UPROPERTY(Transient, ReplicatedUsing=OnRep_SpawnPoint, VisibleInstanceOnly, BlueprintReadOnly, Category="AI|刷怪点", DisplayName="所属刷怪点")
	TWeakObjectPtr<ALxAISpawnPointActor> SpawnPoint;

	/** 是否启用当前角色的自动行为树执行。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|AI", DisplayName="启用AI自动控制")
	bool bEnableAIAutomaticControl = true;

	/** 角色类型共享的四入口分析配置；仅类默认值可设置，不提供场景实例覆盖。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|AI", DisplayName="AI控制配置资产")
	TObjectPtr<ULxAIBehaviorTreeAsset> AIBehaviorTreeAsset = nullptr;

	/** 角色可选的战斗反应资产，空值表示只执行简易行为树。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|AI", meta=(DisplayName="战斗交互树"))
	TObjectPtr<ULxCombatInteractionTree> CombatInteractionTree;

	/** 绑定后由即时战斗运行实例独占本角色行动。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色配置|AI", meta=(DisplayName="角色战斗行为树"))
	TObjectPtr<ULxEventBehaviorTree> InstantCombatTree;

	/** 可选的默认 NPC 行为树，配置后优先使用。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="角色配置|AI", meta=(DisplayName="默认NPC行为树"))
	TObjectPtr<ULxNpcBehaviorTree> DefaultNpcBehaviorTree;

	/** 初次初始化时装备到匹配空槽的物品。 */
	UPROPERTY(EditDefaultsOnly, Category="角色配置|装备", meta=(DisplayName="初始装备", Categories="物品.装备"))
	TArray<FGameplayTag> InitialEquipment;

	/** 为未配置怪物角色标签的旧蓝图启用死亡表现。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|怪物掉落", DisplayName="启用怪物死亡流程")
	bool bUseMonsterDeath = false;

	/** 怪物死亡后尸体保留时间。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|怪物掉落",
		meta=(DisplayName="尸体保留时间（秒）", Units="s", ClampMin="1.00"))
	float CorpseLifetimeSeconds = 40.00f;

	/** 在主机上对列表逐项抽取，同种物品合并为独立地面堆栈。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|怪物掉落", DisplayName="死亡掉落列表")
	TArray<FLxMonsterDeathLoot> DeathLoot;

	/** 启用后用怪物实际强度与基准之比调整非必掉概率，零值沿用原配置。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="角色配置|怪物掉落", DisplayName="掉落基准强度", meta=(ClampMin="0"))
	int32 LootReferenceStrength = 0;

	/** 未被格挡且实际造成伤害的命中才会判定中毒。 */
	UPROPERTY(EditDefaultsOnly, Category="角色配置|战斗", meta=(DisplayName="命中中毒概率", ClampMin="0.00", ClampMax="1.00"))
	float PoisonHitChance = 0.00f;

	/** 控制独立的 AI 行为界面是否默认可见。 */
	UPROPERTY(EditDefaultsOnly, Category="怪物界面", meta=(DisplayName="默认显示AI行为"))
	bool bShowMonsterBehavior = false;

	/** 自定义 AI 行为界面布局，留空使用默认布局。 */
	UPROPERTY(EditDefaultsOnly, Category="怪物界面", meta=(DisplayName="AI行为界面类"))
	TSubclassOf<ULxMonsterBehaviorWidget> MonsterBehaviorWidgetClass;

	/** 自定义伤害飘字布局，留空使用默认布局。 */
	UPROPERTY(EditDefaultsOnly, Category="怪物界面", meta=(DisplayName="伤害飘字界面类"))
	TSubclassOf<ULxMonsterDamageWidget> MonsterDamageWidgetClass;

	/** 蓝图每帧逻辑完成后，仅绕世界 Z 轴更新头顶界面方向。 */
	virtual void Tick(float DeltaSeconds) override;

private:
	friend class ULxCompanionComponent;
	/** 排除首领、特殊角色、已归属玩家的角色以及已经被消耗的目标。 */
	bool IsAvailableForConversion() const;
	/** 刷怪点尚未在客户端加载时，也能识别其普通怪物。 */
	UPROPERTY(Transient, Replicated)
	bool bSpawnedMonster = false;
	/** 固定首领和使用首领体型的变种不参与伙伴转化。 */
	UPROPERTY(Transient, Replicated)
	bool bBossSpawn = false;
	/** 仅保存在本次转化的角色实例上，不修改共享的行为树。 */
	TArray<FLxInheritedSummonAttack> InheritedSummonAttacks;
	/** 公共归属供阵营、伤害、交互和 AI 判断。 */
	UPROPERTY(Transient, ReplicatedUsing=RefreshPartyRange)
	TObjectPtr<ALxPlayerCharacter> PartyLeader;
	/** 标识由技能生成的临时角色。 */
	UPROPERTY(Transient, Replicated)
	bool bSummonedCompanion = false;
	/** 本次召唤使用的技能覆盖配置。 */
	UPROPERTY(Transient, Replicated)
	TObjectPtr<ULxSummonBehaviorTree> SummonTreeOverride;
	/** 仅可招募角色或在队成员需要这个范围。 */
	UPROPERTY(Transient)
	TObjectPtr<USphereComponent> PartyRange;
	/** 归属更新后维护交互范围。 */
	UFUNCTION()
	void RefreshPartyRange();
	/** 仅同步表现，伤害在主机结算。 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCompanionBlast(FVector Location, float RadiusMeters);
	/** 本地初始化或点位同步时生成同一份区域信息。 */
	UFUNCTION()
	void OnRep_SpawnPoint();
	/** 怪物出生时确定，追击移动期间保持不变。 */
	FLxFieldEncounter FieldEncounter;
	/** 服务端仅在生命周期确认本次死亡时兑现击杀。 */
	TWeakObjectPtr<ALxPlayerCharacter> FieldKiller;
	/** 此次运行中切换到的事件行为树。 */
	UPROPERTY(Transient, Replicated)
	TObjectPtr<ULxEventBehaviorTree> RuntimeBehaviorTree;
	/** 区分初始配置与运行时显式清空事件树。 */
	UPROPERTY(Transient, Replicated)
	bool bHasRuntimeBehaviorTree = false;
	/** 运行实例回调内请求切换时，保留资产至下一游戏刻。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxEventBehaviorTree> PendingBehaviorTree;
	/** 延迟切换句柄，较新的切换请求可以覆盖旧请求。 */
	FTimerHandle PendingBehaviorTreeTimer;
	/** 在当前行为回调退出后提交待处理的树。 */
	void ApplyPendingBehaviorTree();

	/** 记录一条可复用的飘字及其此次出发点。 */
	struct FDamagePopup
	{
		/** 角色持有的世界空间飘字组件。 */
		TWeakObjectPtr<UWidgetComponent> Component;
		/** 在本地视角右侧确定的世界空间出发点。 */
		FVector Origin = FVector::ZeroVector;
		/** 从最近一次显示起经过的秒数。 */
		float AgeSeconds = 0.00f;
		/** 在三个交错出生位置中占用的位置。 */
		int32 Lane = 0;
	};

	/** 仅向可见该角色的客户端转发一次实际承伤表现。 */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMonsterDamage(float Damage, FGameplayTag DamageType, bool bCritical);

	/** 在能够渲染的本地端创建世界空间 UI 组件。 */
	UWidgetComponent* CreateMonsterWorldWidget(TSubclassOf<UUserWidget> WidgetClass, FIntPoint DrawSize, float Scale);

	/** 按配置创建或隐藏独立的行为界面并同步当前状态。 */
	void RefreshMonsterBehaviorWidget();

	/** 状态复制到客户端后同步行为界面。 */
	UFUNCTION()
	void OnRep_MonsterBehaviorAction();

	/** 同步世界空间界面的朝向、位置以及当前飘字动画。 */
	void UpdateMonsterWorldWidgets(float DeltaSeconds);

	/** 记录改用半尺寸血条的旧版组件，避免重复缩放。 */
	TArray<TWeakObjectPtr<UWidgetComponent>> MonsterHealthWidgets;

	/** 与生命条独立的 AI 行为组件。 */
	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> MonsterBehaviorWidget;

	/** 伤害飘字槽位，按最近显示的先后顺序排列。 */
	TArray<FDamagePopup> DamagePopups;

	/** 单独保存当前行为，供没有 AI 控制器的客户端读取。 */
	UPROPERTY(ReplicatedUsing=OnRep_MonsterBehaviorAction)
	ELxAIBehaviorAction MonsterBehaviorAction = ELxAIBehaviorAction::Wait;

	/** 生命条和行为界面的共同可见性，死亡时隐藏。 */
	bool bMonsterInfoVisible = true;

	/** 表示头顶组件已经完成初始化。 */
	bool bMonsterWidgetsInitialized = false;

	/** 标记拥有旧版头顶界面或具有怪物身份的角色。 */
	bool bUsesMonsterWidgets = false;
};
