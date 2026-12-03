#include "LxSkillFlowAssetFactory.h"
#include "LxSkillFlowEdGraph.h"
#include "ScopedTransaction.h"

ULxSkillFlowAssetFactory::ULxSkillFlowAssetFactory()
{
	SupportedClass = ULxSkillFlowAsset::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* ULxSkillFlowAssetFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	ULxSkillFlowAsset* Asset = NewObject<ULxSkillFlowAsset>(Parent, Class, Name, Flags | RF_Transactional);
	ULxSkillFlowEdGraph* Graph = NewObject<ULxSkillFlowEdGraph>(Asset, TEXT("技能流程图"), RF_Transactional);
	Graph->Schema = ULxSkillFlowEdGraphSchema::StaticClass();
	Asset->EditorGraph = Graph;
	Graph->EnsureEntry();
	return Asset;
}

bool ULxSkillFlowAssetFactory::ConvertAreaToWeaponWindow(ULxSkillFlowAsset* Flow, ULxSkillFlowNode* Stage)
{
	auto* Graph = Flow ? Cast<ULxSkillFlowEdGraph>(Flow->EditorGraph) : nullptr;
	if (!Graph || !Stage || Stage->Kind != ELxSkillFlowNodeKind::Area) return false;
	for (UEdGraphNode* Raw : Graph->Nodes)
	{
		auto* Node = Cast<ULxSkillFlowEdGraphNode>(Raw);
		if (!Node || Node->Data != Stage) continue;
		const FScopedTransaction Transaction(NSLOCTEXT("技能流程", "范围转武器", "将范围判定转为武器窗口"));
		Graph->Modify();
		Stage->Modify();
		Stage->Kind = ELxSkillFlowNodeKind::WeaponWindow;
		Stage->Lifetime = ELxSkillFlowLifetime::Independent;
		Stage->bOverrideTargetRules = false;
		Graph->SynchronizeAsset();
		Graph->NotifyGraphChanged();
		return true;
	}
	return false;
}

ULxSkillFlowNode* ULxSkillFlowAssetFactory::AppendEnergyBeamStage(ULxSkillFlowAsset* Flow, ULxSkillFlowNode* Previous)
{
    return AppendSkillStage(Flow, Previous, ELxSkillFlowNodeKind::EnergyBeam, false);
}

ULxSkillFlowNode* ULxSkillFlowAssetFactory::AppendSkillStage(ULxSkillFlowAsset* Flow, ULxSkillFlowNode* Previous, ELxSkillFlowNodeKind Kind, bool bFromHit)
{
    auto* Graph = Flow ? Cast<ULxSkillFlowEdGraph>(Flow->EditorGraph) : nullptr;
    if (!Graph || !Previous || Kind == ELxSkillFlowNodeKind::Event || !StaticEnum<ELxSkillFlowNodeKind>()->IsValidEnumValue(static_cast<int64>(Kind))
        || (Kind >= ELxSkillFlowNodeKind::RuneFlight && Kind <= ELxSkillFlowNodeKind::RuneHeal) || Kind > ELxSkillFlowNodeKind::RaiseMonster
        || (Kind == ELxSkillFlowNodeKind::ElementAbnormalAttach && !bFromHit)) return nullptr;
    for (UEdGraphNode* Raw : Graph->Nodes)
    {
        auto* Parent = Cast<ULxSkillFlowEdGraphNode>(Raw);
        if (!Parent || Parent->Data != Previous) continue;
        UEdGraphPin* Output = Parent->FindPin(bFromHit ? TEXT("命中") : (Previous->Kind == ELxSkillFlowNodeKind::Event ? TEXT("执行") : TEXT("结束")), EGPD_Output);
        if (!Output) return nullptr;
        FLxSkillFlowNewNodeAction Action;
        Action.Kind = Kind;
        const FVector2f Position(Parent->NodePosX + 320.0f, Parent->NodePosY + 150.0f * Output->LinkedTo.Num());
        auto* Stage = Cast<ULxSkillFlowEdGraphNode>(Action.PerformAction(Graph, Output, Position, false));
        return Stage ? Stage->Data.Get() : nullptr;
    }
    return nullptr;
}
