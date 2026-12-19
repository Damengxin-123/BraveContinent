#pragma once

#include "CoreMinimal.h"
#include "LxInteractionEnum.generated.h"

/** 必要条件必须全部满足；配置可选条件时，还必须至少满足其中一项。 */
UENUM(BlueprintType, meta=(DisplayName="交互限制生效方式"))
enum class ELxInteractionRequirementMode : uint8
{
	Required UMETA(DisplayName="必要"),
	Optional UMETA(DisplayName="可选"),
};

/** 交互行为的分类，用于节点、功能组件和UI之间做类型分发。 */
UENUM(BlueprintType)
enum class ELxInteractionActionType : uint8
{
	Entrance UMETA(DisplayName="交互入口"),
	Dialogue UMETA(DisplayName="对话交互"),
	TriggerMechanism UMETA(DisplayName="触发机关"),
	ItemTransfer UMETA(DisplayName="物品传递"),
	TreasureChest UMETA(DisplayName="宝箱"),
	Warehouse UMETA(DisplayName="仓库"),
	TradeContainer UMETA(DisplayName="交易容器"),
	FunctionPage UMETA(DisplayName="功能界面"),
	/** 交互出口节点，选择后关闭当前交互流程。 */
	InteractionExit UMETA(DisplayName="交互出口"),
	/** 根据玩家任务状态自动执行接取或提交的即时任务节点。 */
	Quest UMETA(DisplayName="任务交互"),
	/** 由当前 NPC 教授节点配置的职业。 */
	LearnProfession UMETA(DisplayName="学习职业"),
	/** 启动座位的独立休息会话。 */
	Rest UMETA(DisplayName="休息"),
};

/** 交互选项语义强调，自动模式按功能类型选择颜色与内容。 */
UENUM(BlueprintType, DisplayName="交互选项强调类型")
enum class ELxInteractionEmphasis : uint8
{
	Automatic UMETA(DisplayName="自动"),
	None UMETA(DisplayName="普通"),
	Item UMETA(DisplayName="物品"),
	Event UMETA(DisplayName="事件"),
	Profession UMETA(DisplayName="职业"),
};

/** 物品传递方向，表示对玩家角色背包增加或移除物品。 */
UENUM(BlueprintType)
enum class ELxItemTransferDirection : uint8
{
	AddToPlayer UMETA(DisplayName="增加到玩家"),
	RemoveFromPlayer UMETA(DisplayName="从玩家移除"),
};

/** 单个交互行为当前是否可用，不表示玩家交互流程生命周期。 */
UENUM(BlueprintType)
enum class ELxInteractionDataState : uint8
{
	Interactable UMETA(DisplayName="可交互"),
	Interacting UMETA(DisplayName="交互中"),
	Occupied UMETA(DisplayName="被占用"),
	Finished UMETA(DisplayName="交互结束"),
	NotInteractable UMETA(DisplayName="不可交互"),
};

/** 交互发起方当前所处的流程阶段，只描述导航和界面路由，不保存具体功能数据。 */
UENUM(BlueprintType)
enum class ELxPlayerInteractionPhase : uint8
{
	None UMETA(DisplayName="无交互"),
	Navigation UMETA(DisplayName="普通交互导航"),
	Function UMETA(DisplayName="功能交互"),
};

/** 简单机关的运行状态。 */
UENUM(BlueprintType)
enum class ELxMechanismState : uint8
{
	Closed UMETA(DisplayName="关闭"),
	Opened UMETA(DisplayName="开启"),
	CannotOpen UMETA(DisplayName="不可开启"),
};

/** 功能类交互打开的页面类型。 */
UENUM(BlueprintType)
enum class ELxFunctionPageID : uint8
{
	EquipmentEnhancement UMETA(DisplayName="装备打造（强化与锻造）"),
	ItemCrafting UMETA(DisplayName="物品制作"),
	/** 使用角色现有的技能组装与封装界面。 */
	RuneAssembly UMETA(DisplayName="符文技能组装"),
};
