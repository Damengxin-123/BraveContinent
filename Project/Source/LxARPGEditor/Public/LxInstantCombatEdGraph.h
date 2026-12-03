#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphSchema.h"
#include "LxARPG/LxSource/Model/AI/DataType/LxInstantCombatTree.h"
#include "LxInstantCombatEdGraph.generated.h"

/** 即时战斗图的四种配置分区。 */
UENUM()
enum class ELxInstantGraphSection : uint8 { Event, State, Decision, Behavior };

class ULxInstantCombatEdNode;

/** 从运行资产投影可编辑连线并保存布局。 */
UCLASS()
class ULxInstantCombatEdGraph : public UEdGraph
{
	GENERATED_BODY()
public:
	/** 获取此编辑图所属的运行配置。 */
	ULxEventBehaviorTree* GetAsset() const;
	/** 仅在资产内容有变化时从配置重建节点和连线。 */
	void RefreshFromAsset(bool bResetLayout = false);
	/** 把图中改变的连线写回现有运行配置。 */
	void SynchronizeLinks();
	/** 按分区和稳定标识获取节点。 */
	ULxInstantCombatEdNode* FindNode(ELxInstantGraphSection Section, FName Key) const;
	/** 新增与所选类型对应的一条配置。 */
	ULxInstantCombatEdNode* AddConfigNode(ELxInstantGraphSection Section, uint8 Type, const FVector2f& Location);
	/** 移除节点及指向该节点的配置引用。 */
	void DeleteConfigNodes(const TArray<ULxInstantCombatEdNode*>& Selected);
};

/** 不复制运行配置的编辑节点，通过稳定名称访问资产。 */
UCLASS()
class ULxInstantCombatEdNode : public UEdGraphNode
{
	GENERATED_BODY()
public:
	/** 此节点所属分区。 */
	UPROPERTY()
	ELxInstantGraphSection Section = ELxInstantGraphSection::Event;
	/** 事件枚举名称或运行节点的唯一标识。 */
	UPROPERTY()
	FName Key;

	/** 获取本节点对应的事件配置。 */
	FLxInstantEventRoute* GetEvent() const;
	/** 获取本节点对应的状态配置。 */
	FLxInstantStateNode* GetState() const;
	/** 获取本节点对应的决策或执行配置。 */
	FLxInstantFlowNode* GetFlow() const;
	/** 获取引脚对应的运行配置引用。 */
	FName* GetLinkValue(FName PinName) const;
	/** 获取模型定义的输出引脚及目标分区。 */
	void GetOutputPins(TArray<TPair<FName, ELxInstantGraphSection>>& OutPins) const;
	/** 从当前配置创建引脚。 */
	virtual void AllocateDefaultPins() override;
	/** 输出中文节点名称与执行方式。 */
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	/** 用颜色区分不同分区。 */
	virtual FLinearColor GetNodeTitleColor() const override;
	/** 解释事件顺序、循环回边或打断恢复行为。 */
	virtual FText GetTooltipText() const override;
	/** 新节点通过菜单创建稳定标识。 */
	virtual bool CanDuplicateNode() const override { return false; }
};

/** 管理原生拖线、创建菜单和事务。 */
UCLASS()
class ULxInstantCombatEdSchema : public UEdGraphSchema
{
	GENERATED_BODY()
public:
	/** 仅允许连接到流程规定的目标分区。 */
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	/** 拖线成功后更新资产中的目标引用。 */
	virtual bool TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const override;
	/** 断开全部引脚连线并同步运行配置。 */
	virtual void BreakPinLinks(UEdGraphPin& Pin, bool bNotify) const override;
	/** 断开两个节点之间的单条连线。 */
	virtual void BreakSinglePinLink(UEdGraphPin* A, UEdGraphPin* B) const override;
	/** 断开节点上的连线。 */
	virtual void BreakNodeLinks(UEdGraphNode& Node) const override;
	/** 按分区列出可创建的配置节点。 */
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& Builder) const override;
	/** 流程端口不展示默认值输入框。 */
	virtual bool ShouldHidePinDefaultValue(UEdGraphPin* Pin) const override { return true; }
	/** 连线颜色表示目标分区。 */
	virtual FLinearColor GetPinTypeColor(const FEdGraphPinType& Type) const override;
};
