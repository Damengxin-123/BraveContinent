#include "LxQuestSeriesAssetFactory.h"
#include "LxQuestSeriesEdGraph.h"
#include "LxInteractionTreeEdGraph.h"
#include "Engine/CompositeDataTable.h"

#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestSeriesAsset.h"

ULxQuestSeriesAssetFactory::ULxQuestSeriesAssetFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = ULxQuestSeriesAsset::StaticClass();
}

UObject* ULxQuestSeriesAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name,
	EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return NewObject<ULxQuestSeriesAsset>(InParent, Class, Name, Flags | RF_Transactional);
}

bool ULxQuestSeriesAssetFactory::ConfigureSeries(ULxQuestSeriesAsset* Series, UDataTable* Registry, FGameplayTag Id,
	const TArray<FLxQuestNodeDefinition>& Quests, const TArray<FLxQuestNodeLink>& Links)
{
	if (!Series || !Registry || Registry->IsA<UCompositeDataTable>() || Registry->GetRowStruct() != FLxQuestSeriesRegistryRow::StaticStruct()
		|| !Series->GetQuestNodes().IsEmpty() || Series->GetEditorGraph() || !Id.IsValid() || Quests.IsEmpty()
		|| Registry->GetRowMap().Contains(Id.GetTagName())) return false;
	TArray<FLxQuestSeriesRegistryRow*> Rows;
	Registry->GetAllRows(TEXT("任务索引"), Rows);
	for (const auto* Row : Rows) if (Row->QuestSeriesId == Id) return false;
	TMap<FGameplayTag, int32> Order;
	for (const auto& Def : Quests)
	{
		if (!Def.QuestId.MatchesTag(Id) || Def.QuestId == Id || Order.Contains(Def.QuestId)
			|| Def.GoalCount < 1 || Def.DisplayName.IsEmpty()) return false;
		Order.Add(Def.QuestId, Order.Num());
	}
	for (const auto& Link : Links)
		if (!Order.Contains(Link.FromQuestId) || !Order.Contains(Link.ToQuestId)
			|| Order[Link.FromQuestId] >= Order[Link.ToQuestId]) return false;

	Series->Modify();
	Series->SetQuestSeriesId(Id);
	Series->EditQuestNodes() = Quests;
	Series->RepairEditorData();
	auto* Graph = NewObject<ULxQuestSeriesEdGraph>(Series, TEXT("任务关系图"), RF_Transactional);
	Graph->Schema = ULxQuestSeriesEdGraphSchema::StaticClass();
	Series->SetEditorGraph(Graph);
	TMap<FGameplayTag, ULxQuestSeriesEdGraphNode*> Visuals;
	TMap<int32, int32> Lane;
	for (const auto& Def : Series->GetQuestNodes())
	{
		FGraphNodeCreator<ULxQuestSeriesEdGraphNode> Creator(*Graph);
		auto* Node = Creator.CreateNode();
		Node->SetQuestEditorNodeId(Def.EditorNodeId);
		Creator.Finalize();
		Visuals.Add(Def.QuestId, Node);
		for (const auto& Link : Links)
		{
			if (Link.ToQuestId != Def.QuestId) continue;
			auto* Previous = Visuals[Link.FromQuestId];
			Node->NodePosX = FMath::Max(Node->NodePosX, Previous->NodePosX + 350);
			Previous->FindPin(TEXT("后续"))->MakeLinkTo(Node->FindPin(TEXT("前置")));
		}
		Node->NodePosY = Lane.FindOrAdd(Node->NodePosX)++ * 160;
	}
	Graph->SynchronizeLinksToAsset();
	Registry->Modify();
	FLxQuestSeriesRegistryRow Row;
	Row.QuestSeriesId = Id;
	Row.QuestSeriesAsset = Series;
	Registry->AddRow(Id.GetTagName(), Row);
	return Series->GetQuestLinks().Num() == Links.Num();
}

bool ULxQuestSeriesAssetFactory::AppendSequentialQuests(ULxQuestSeriesAsset* Series, FGameplayTag PreviousId,
	const TArray<FLxQuestNodeDefinition>& Quests)
{
	auto* Graph = Series ? Cast<ULxQuestSeriesEdGraph>(Series->GetEditorGraph()) : nullptr;
	const auto* Previous = Series ? Series->FindQuestNode(PreviousId) : nullptr;
	if (!Graph || (PreviousId.IsValid() && !Previous) || Quests.IsEmpty()) return false;
	TSet<FGameplayTag> NewIds;
	for (const FLxQuestNodeDefinition& Def : Quests)
	{
		if (!Series->IsQuestIdInSeries(Def.QuestId) || Series->ContainsQuestNode(Def.QuestId)
			|| NewIds.Contains(Def.QuestId) || Def.GoalCount < 1 || Def.DisplayName.IsEmpty()) return false;
		NewIds.Add(Def.QuestId);
	}
	ULxQuestSeriesEdGraphNode* Parent = nullptr;
	int32 NewRootY = 0;
	for (UEdGraphNode* Visual : Graph->Nodes)
	{
		NewRootY = FMath::Max(NewRootY, Visual->NodePosY + 160);
		auto* Node = Cast<ULxQuestSeriesEdGraphNode>(Visual);
		if (Node && Previous && Node->GetQuestEditorNodeId() == Previous->EditorNodeId) Parent = Node;
	}
	if (Previous && (!Parent || !Parent->FindPin(TEXT("后续")))) return false;
	Series->Modify();
	Graph->Modify();
	const int32 Start = Series->GetQuestNodes().Num();
	Series->EditQuestNodes().Append(Quests);
	Series->RepairEditorData();
	for (int32 Index = Start; Index < Series->GetQuestNodes().Num(); ++Index)
	{
		if (Parent) Parent->Modify();
		FGraphNodeCreator<ULxQuestSeriesEdGraphNode> Creator(*Graph);
		auto* Node = Creator.CreateNode();
		Node->SetQuestEditorNodeId(Series->GetQuestNodes()[Index].EditorNodeId);
		Node->NodePosX = Parent ? Parent->NodePosX + 350 : 0;
		Node->NodePosY = Parent ? Parent->NodePosY : NewRootY;
		Creator.Finalize();
		if (Parent) Parent->FindPin(TEXT("后续"))->MakeLinkTo(Node->FindPin(TEXT("前置")));
		Parent = Node;
	}
	Graph->SynchronizeLinksToAsset();
	return true;
}

bool ULxQuestSeriesAssetFactory::AppendCommissions(ULxInteractionTreeAsset* Tree, ULxQuestSeriesAsset* Series,
	const TArray<FGameplayTag>& QuestIds, const TArray<FText>& Replies, const TArray<FGameplayTag>& Professions)
{
	if (!Series || !Tree || Tree->Roots.Num() != 1 || QuestIds.Num() != Replies.Num()) return false;
	FText Error;
	if (!Tree->ValidateTree(Error)) return false;
	auto* Root = Tree->FindNode(Tree->Roots[0]);
	auto* Graph = Cast<ULxInteractionTreeEdGraph>(Tree->EditorGraph);
	if (!Graph || !Root) return false;
	ULxInteractionTreeEdGraphNode* Parent = nullptr;
	int32 NextY = 0;
	for (UEdGraphNode* Base : Graph->Nodes)
	{
		auto* Visual = Cast<ULxInteractionTreeEdGraphNode>(Base);
		if (!Visual) continue;
		if (Visual->Data == Root) Parent = Visual;
		NextY = FMath::Max(NextY, Visual->NodePosY + 160);
	}
	if (!Parent || !Parent->FindPin(TEXT("子项"))) return false;
	for (const auto& Tag : QuestIds) if (!Series->ContainsQuestNode(Tag)) return false;
	for (const auto& Tag : Professions) if (!Tag.IsValid()) return false;
	Tree->Modify();
	Root->Modify();
	Graph->Modify();
	Parent->Modify();
	// 新节点排列在原画布下方，玩家只能看到当前符合条件的选项。
	const auto Append = [&](ELxInteractionActionType Type)
	{
		auto* Data = NewObject<ULxInteractionTreeNodeData>(Tree, NAME_None, RF_Transactional);
		Data->NodeId = FGuid::NewGuid();
		Data->Type = Type;
		Data->OptionOrder = Tree->Nodes.Num();
		Tree->Features.MultipleNodeTypes.Add(Type);
		Tree->Nodes.Add(Data);
		Root->Children.Add(Data->NodeId);
		FGraphNodeCreator<ULxInteractionTreeEdGraphNode> Creator(*Graph);
		auto* Visual = Creator.CreateNode();
		Visual->Data = Data;
		Creator.Finalize();
		Visual->NodePosX = Parent->NodePosX + 350;
		Visual->NodePosY = NextY;
		NextY += 160;
		Parent->FindPin(TEXT("子项"))->MakeLinkTo(Visual->FindPin(TEXT("父项")));
		return Data;
	};
	for (int32 Index = 0; Index < QuestIds.Num(); ++Index)
	{
		const auto Id = QuestIds[Index];
		if (Tree->Nodes.ContainsByPredicate([Id](const auto& N) { return N->QuestConfig.QuestId == Id; })) continue;
		Tree->Features.bEnableQuest = true;
		auto* Node = Append(ELxInteractionActionType::Quest);
		Node->PromptText = Series->FindQuestNode(Id)->DisplayName;
		Node->NpcDialogueText = Replies[Index];
		Node->QuestConfig.QuestSeriesId = Series->GetQuestSeriesId();
		Node->QuestConfig.QuestId = Id;
		Node->QuestConfig.bKeepQuestList = true;
		Node->OptionOrder = Index - QuestIds.Num();
	}
	for (const auto& Job : Professions)
	{
		if (Tree->Nodes.ContainsByPredicate([Job](const auto& N) { return N->TaughtProfession == Job; })) continue;
		Tree->Features.bEnableProfessionLearning = true;
		auto* Node = Append(ELxInteractionActionType::LearnProfession);
		Node->TaughtProfession = Job;
		Node->bCloseInteractionDialogue = true;
	}
	return Tree->ValidateTree(Error);
}
