#pragma once
#include "CoreMinimal.h"
#include "AnimGraphNode_Base.h"
#include "LxARPG/LxSource/Model/Animation/Nodes/LxAnimNode_EquipmentGrip.h"
#include "LxAnimGraphNode_EquipmentGrip.generated.h"

/** 动画蓝图中配置持械待势及持续握持手型的编辑节点。 */
UCLASS(DisplayName="装备握持修正")
class LXARPGANIMGRAPH_API ULxAnimGraphNode_EquipmentGrip : public UAnimGraphNode_Base
{
    GENERATED_BODY()
public:
    /** 实例化到动画运行时的握持配置。 */
    UPROPERTY(EditAnywhere, Category="持械", DisplayName="握持修正") FLxAnimNode_EquipmentGrip Node;
    /** 在图中显示中文节点名。 */
    virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override { return FText::FromString(TEXT("装备握持修正")); }
    /** 在动作分类下检索节点。 */
    virtual FString GetNodeCategory() const override { return TEXT("角色动作"); }
};
