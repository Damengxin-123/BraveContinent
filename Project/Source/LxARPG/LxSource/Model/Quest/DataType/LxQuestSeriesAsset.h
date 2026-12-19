#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemInformationBase.h"
#include "LxQuestSeriesAsset.generated.h"

class UEdGraph;
class ULxQuestSeriesAsset;

/** 冒险目标按事件计数，默认保留旧任务的对话规则。 */
UENUM(BlueprintType, meta=(DisplayName="任务目标类型"))
enum class ELxQuestGoal : uint8
{
	Dialogue UMETA(DisplayName="对话"),
	FieldKill UMETA(DisplayName="击败区域怪物"),
	EliteKill UMETA(DisplayName="击败区域头目"),
	Collect UMETA(DisplayName="持有指定物品"),
	Equip UMETA(DisplayName="穿戴指定装备"),
	Use UMETA(DisplayName="使用指定物品"),
	Deliver UMETA(DisplayName="向NPC交付物品"),
	MonsterKill UMETA(DisplayName="击杀指定怪物"),
	Craft UMETA(DisplayName="制作指定物品"),
};

/** 可引用其他系列中已经完成的任务，使用与角色存档相同的标识。 */
USTRUCT(BlueprintType, DisplayName="任务前置")
struct LXARPG_API FLxQuestPrerequisite
{
	GENERATED_BODY()

	/** 前置任务所属系列。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="系列ID", meta=(Categories="任务"))
	FGameplayTag SeriesId;

	/** 必须已经完成的具体任务。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="任务ID", meta=(Categories="任务"))
	FGameplayTag QuestId;
};

/** 单个任务节点的静态配置，运行时通过任务ID标签从所属任务系列中查询。 */
USTRUCT(BlueprintType, DisplayName="任务节点定义")
struct LXARPG_API FLxQuestNodeDefinition
{
	GENERATED_BODY()

	/** 供NPC配置、运行时查询和进度存档使用的任务ID标签。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|标识", DisplayName="任务ID", meta=(Categories="任务"))
	FGameplayTag QuestId;

#if WITH_EDITORONLY_DATA
	/** 仅用于稳定关联编辑器画布节点，策划和运行时都不需要使用。 */
	UPROPERTY()
	FGuid EditorNodeId;

	/** 兼容首版任务系列资产保存的旧节点ID，加载后会迁移到编辑器内部ID。 */
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="已由编辑器内部节点ID替代"))
	FGuid NodeId_DEPRECATED;
#endif

	/** 面向开发人员的简短名称，用于编辑器列表和调试输出。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|标识", DisplayName="开发名称")
	FName DeveloperName = NAME_None;

	/** 玩家界面中显示的任务名称。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|显示", DisplayName="可视化名称")
	FText DisplayName;

	/** 玩家界面中显示的任务描述。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|显示", DisplayName="可视化描述", meta=(MultiLine="true"))
	FText DisplayDescription;

	/** 当前节点承载的任务内容，后续可替换为专用任务配置结构。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|内容", DisplayName="任务内容", meta=(MultiLine="true"))
	FText QuestContent;

	/** 图内前置仍由连线表达。此列表用于额外校验其他系列的任务。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="额外前置任务")
	TArray<FLxQuestPrerequisite> CompletedQuestPrerequisites;

	/** 供可选分支计数，只统计此处列出的正式任务结算节点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="可计数的前置任务")
	TArray<FLxQuestPrerequisite> CountedQuestPrerequisites;

	/** 指定列表中至少完成的不同任务数量，零表示无需计数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="最少完成任务数", meta=(ClampMin="0"))
	int32 MinimumCompletedQuestCount = 0;

	/** 非空时，角色须已习得其中至少一个职业。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="满足任一职业", meta=(Categories="职业"))
	TArray<FGameplayTag> AnyLearnedProfessions;

	/** 大于零时，至少一个已学习的战斗职业须达到该等级。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="战斗职业最低等级", meta=(ClampMin="0"))
	int32 MinimumCombatProfessionLevel = 0;

	/** 至少学会一枚伤害或效果修饰符文才能接取。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|前置", DisplayName="需已学修饰符文")
	bool bRequireLearnedModifierRune = false;

	/** 提交任务时由任务交互模块给予提交者的物品及数量；为空时不发放物品。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", DisplayName="奖励物品列表")
	TArray<FLxItemQuote> RewardItemList;

	/** 角色达成目标后仍需回到任务发布人领取奖励。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="目标类型")
	ELxQuestGoal Goal = ELxQuestGoal::Dialogue;

	/** 所需击杀、持有、穿戴或使用次数。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="目标数量", meta=(ClampMin="1", EditCondition="Goal != ELxQuestGoal::Dialogue", EditConditionHides))
	int32 GoalCount = 1;

	/** 只统计指定难度区域的击杀。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="区域档位", meta=(ClampMin="1", EditCondition="Goal == ELxQuestGoal::FieldKill || Goal == ELxQuestGoal::EliteKill", EditConditionHides))
	int32 FieldTier = 1;

	/** 可计入目标的物品，同一档的不同装备可以合计。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="目标物品", meta=(Categories="物品", EditCondition="Goal == ELxQuestGoal::Collect || Goal == ELxQuestGoal::Equip || Goal == ELxQuestGoal::Use || Goal == ELxQuestGoal::Deliver || Goal == ELxQuestGoal::Craft", EditConditionHides))
	TArray<FGameplayTag> GoalItems;

	/** 使用目标的技能实例必须与本系列指定阶段登记的实例相同。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="匹配前序技能实例", meta=(Categories="任务", EditCondition="Goal == ELxQuestGoal::Use", EditConditionHides))
	FGameplayTag SourceInstanceQuestId;

	/** 接受任一所选种类，也接受它的下级种类。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|目标", DisplayName="目标怪物", meta=(Categories="角色.怪物", EditCondition="Goal == ELxQuestGoal::MonsterKill", EditConditionHides))
	TArray<FGameplayTag> GoalMonsters;

	/** 检查物品标识是否属于任一目标，多个标签重合也只计一次。 */
	bool MatchesItem(FGameplayTag Item) const;

	/** 按角色的实际怪物种类匹配任一具体目标或父类目标。 */
	bool MatchesMonster(FGameplayTag Kind) const;

	/** 获取面向玩家的目标动作与对象名称。 */
	FText GetGoalLabel() const;

	/** 获取任务当前计数与目标总数。 */
	FText GetGoalCounter(int32 Progress) const;

	/** 为日志和追踪摘要生成同一条带目标名称的进度。 */
	FText FormatGoalProgress(int32 Progress) const;

	/** 首次提交时可授予一个可升级职业。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", DisplayName="授予职业", meta=(Categories="职业"))
	FGameplayTag RewardProfession;

	/** 授予职业后通过统一战斗经验渠道结算。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|奖励", DisplayName="战斗经验", meta=(ClampMin="0"))
	int32 CombatExperience = 0;

	/** 用于任务类型筛选、交互条件和运行时查询的标签集合。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|标识", DisplayName="任务标签")
	FGameplayTagContainer QuestTags;
};

/** 两个任务节点之间从上级到下级的有向依赖关系。 */
USTRUCT(BlueprintType, DisplayName="任务节点关系")
struct LXARPG_API FLxQuestNodeLink
{
	GENERATED_BODY()

	/** 上级任务ID，对应关系图中的输出端。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="任务|关系", DisplayName="上级任务ID")
	FGameplayTag FromQuestId;

	/** 下级任务ID，对应关系图中的输入端。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="任务|关系", DisplayName="下级任务ID")
	FGameplayTag ToQuestId;

	/** 判断两条任务关系是否完全相同。 */
	bool operator==(const FLxQuestNodeLink& Other) const
	{
		return FromQuestId == Other.FromQuestId && ToQuestId == Other.ToQuestId;
	}
};

/** 全局任务系列索引表使用的行数据。 */
USTRUCT(BlueprintType, DisplayName="任务系列索引")
struct LXARPG_API FLxQuestSeriesRegistryRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 对外查询任务系列资产时使用的标签ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|系列", DisplayName="任务系列ID", meta=(Categories="任务"))
	FGameplayTag QuestSeriesId;

	/** 对应的完整任务系列资产，管理器可按需异步加载。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="任务|系列", DisplayName="任务系列资产")
	TSoftObjectPtr<ULxQuestSeriesAsset> QuestSeriesAsset;
};

/** 将同一系列的任务节点、关系和编辑器图作为整体保存的资产。 */
UCLASS(BlueprintType, meta=(DisplayName="任务系列资产"))
class LXARPG_API ULxQuestSeriesAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 使用任务系列标签作为资产管理器中的稳定资产名称。 */
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/** 根据任务ID标签复制取得任务节点静态配置。 */
	UFUNCTION(BlueprintPure, Category="任务|系列", DisplayName="获取任务节点")
	bool GetQuestNode(const FGameplayTag& QuestId, FLxQuestNodeDefinition& OutQuestNode) const;

	/** 判断当前任务系列是否包含指定任务ID。 */
	UFUNCTION(BlueprintPure, Category="任务|系列", DisplayName="是否包含任务节点")
	bool ContainsQuestNode(const FGameplayTag& QuestId) const;

	/** 判断指定任务ID是否为当前任务系列ID的严格子标签。 */
	UFUNCTION(BlueprintPure, Category="任务|系列", DisplayName="任务ID是否属于当前系列")
	bool IsQuestIdInSeries(const FGameplayTag& QuestId) const;

	/** 获取指定任务节点直接连接的全部下级任务ID。 */
	UFUNCTION(BlueprintPure, Category="任务|系列", DisplayName="获取直接下级任务节点")
	TArray<FGameplayTag> GetDirectSuccessorQuestIds(const FGameplayTag& QuestId) const;

	/** 获取指定任务节点直接依赖的全部上级任务ID。 */
	UFUNCTION(BlueprintPure, Category="任务|系列", DisplayName="获取直接上级任务节点")
	TArray<FGameplayTag> GetDirectPredecessorQuestIds(const FGameplayTag& QuestId) const;

	/** 返回任务节点的只读地址，仅允许在任务系列资产保持加载时短期使用。 */
	const FLxQuestNodeDefinition* FindQuestNode(const FGameplayTag& QuestId) const;

	/** 获取任务系列ID。 */
	const FGameplayTag& GetQuestSeriesId() const { return QuestSeriesId; }

	/** 获取当前系列包含的全部任务节点。 */
	const TArray<FLxQuestNodeDefinition>& GetQuestNodes() const { return QuestNodes; }

	/** 获取当前系列编译后的全部节点关系。 */
	const TArray<FLxQuestNodeLink>& GetQuestLinks() const { return QuestLinks; }

#if WITH_EDITOR
	/** 修复旧资产或复制节点产生的内部ID，返回是否修改了资产。 */
	bool RepairEditorData();

	/** 根据编辑器内部ID查找节点，保证修改任务标签时画布节点仍能稳定关联。 */
	const FLxQuestNodeDefinition* FindQuestNodeByEditorId(const FGuid& EditorNodeId) const;

	/** 判断当前任务系列是否包含指定编辑器内部节点ID。 */
	bool ContainsEditorNode(const FGuid& EditorNodeId) const;

	/** 设置任务系列ID，供专用资产编辑器在事务中修改。 */
	void SetQuestSeriesId(const FGameplayTag& InQuestSeriesId);

	/** 获取仅用于编辑器显示的任务关系图。 */
	UEdGraph* GetEditorGraph() const;

	/** 设置仅用于编辑器显示的任务关系图。 */
	void SetEditorGraph(UEdGraph* InEditorGraph);

	/** 编辑器属性变化后修复内部节点ID、重复任务标签和失效关系。 */
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** 编辑器工具可修改任务节点和关系，以保持表格与关系图同步。 */
	TArray<FLxQuestNodeDefinition>& EditQuestNodes() { return QuestNodes; }

	/** 编辑器工具可修改编译后的任务节点关系。 */
	TArray<FLxQuestNodeLink>& EditQuestLinks() { return QuestLinks; }

private:
	/** 对外索引整个任务系列数据资产时使用的标签ID。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="任务|系列", DisplayName="任务系列ID", meta=(AllowPrivateAccess="true", Categories="任务"))
	FGameplayTag QuestSeriesId;

	/** 当前系列包含的全部任务节点静态配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="任务|节点", DisplayName="任务节点列表", meta=(AllowPrivateAccess="true"))
	TArray<FLxQuestNodeDefinition> QuestNodes;

	/** 由编辑器关系图生成的运行时节点依赖关系。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="任务|关系", DisplayName="任务节点关系", meta=(AllowPrivateAccess="true"))
	TArray<FLxQuestNodeLink> QuestLinks;

#if WITH_EDITORONLY_DATA
	/** 仅用于保存节点位置和可视化连线，打包后不参与运行时查询。 */
	UPROPERTY()
	TObjectPtr<UEdGraph> EditorGraph;
#endif
};
