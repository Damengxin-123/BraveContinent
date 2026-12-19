#include "LxInteractionTreeAssetFactory.h"
#include "LxInteractionTreeEdGraph.h"
#include "EdGraph/EdGraphPin.h"

ULxInteractionTreeAssetFactory::ULxInteractionTreeAssetFactory()
{
	SupportedClass = ULxInteractionTreeAsset::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* ULxInteractionTreeAssetFactory::FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	ULxInteractionTreeAsset* Asset = NewObject<ULxInteractionTreeAsset>(Parent, Class, Name, Flags | RF_Transactional);
	ULxInteractionTreeEdGraph* Graph = NewObject<ULxInteractionTreeEdGraph>(Asset, TEXT("交互树图"), RF_Transactional);
	Graph->Schema = ULxInteractionTreeEdGraphSchema::StaticClass();
	Asset->EditorGraph = Graph;
	Graph->EnsureStartNode();
	return Asset;
}

bool ULxInteractionTreeAssetFactory::ConfigureExchangeTree(ULxInteractionTreeAsset* Asset, const FText& Entrance,
	const FText& Greeting, const TArray<FLxItemExchangeRecipe>& Recipes, const TArray<FText>& RecipeLabels,
	const TArray<FName>& Sections)
{
	if (!Asset || !Asset->Nodes.IsEmpty() || !Asset->Roots.IsEmpty()
		|| Recipes.Num() != RecipeLabels.Num() || Recipes.Num() != Sections.Num()) return false;
	auto* Graph = Cast<ULxInteractionTreeEdGraph>(Asset->EditorGraph);
	if (!Graph) return false;

	Asset->Modify();
	const FLxInteractionTreeFeatures PreviousFeatures = Asset->Features;
	// 纯委托或路线说明也可用空配方初始化普通对话入口。
	if (!Recipes.IsEmpty())
	{
		Asset->Features.bEnableItemTransfer = true;
		Asset->Features.MultipleNodeTypes.Add(ELxInteractionActionType::ItemTransfer);
	}

	// 创建资产节点并按数组顺序连接，再用同一份数据建立可视编辑图。
	const auto AddNode = [Asset](ELxInteractionActionType Type, const FText& Prompt, ULxInteractionTreeNodeData* Parent)
	{
		auto* Node = NewObject<ULxInteractionTreeNodeData>(Asset, NAME_None, RF_Transactional);
		Node->NodeId = FGuid::NewGuid();
		Node->Type = Type;
		Node->PromptText = Prompt;
		Node->OptionOrder = Asset->Nodes.Num();
		Asset->Nodes.Add(Node);
		TArray<FGuid>& Links = Parent ? Parent->Children : Asset->Roots;
		Links.Add(Node->NodeId);
		return Node;
	};

	auto* Root = AddNode(ELxInteractionActionType::Entrance, Entrance, nullptr);
	Root->NpcDialogueText = Greeting;
	TMap<FName, ULxInteractionTreeNodeData*> SectionNodes;
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		ULxInteractionTreeNodeData* Parent = Root;
		const FName Section = Sections[Index];
		if (!Section.IsNone())
		{
			auto*& SectionNode = SectionNodes.FindOrAdd(Section);
			if (!SectionNode)
			{
				SectionNode = AddNode(ELxInteractionActionType::Dialogue, FText::FromName(Section), Root);
				SectionNode->NpcDialogueText = Greeting;
			}
			Parent = SectionNode;
		}
		auto* Node = AddNode(ELxInteractionActionType::ItemTransfer, RecipeLabels[Index], Parent);
		Node->ItemExchangeRecipe = Recipes[Index];
		Node->Emphasis = ELxInteractionEmphasis::None;
		Node->bCloseInteractionDialogue = true;
	}
	AddNode(ELxInteractionActionType::InteractionExit, NSLOCTEXT("ItemExchange", "Leave", "离开"), Root);

	FText Error;
	if (!Asset->ValidateTree(Error))
	{
		Asset->Nodes.Reset();
		Asset->Roots.Reset();
		Asset->Features = PreviousFeatures;
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Error.ToString());
		return false;
	}
	Graph->Modify();
	Graph->RebuildFromAsset();
	Asset->MarkPackageDirty();
	return true;
}

bool ULxInteractionTreeAssetFactory::AppendExchangeRecipes(ULxInteractionTreeAsset* Asset,
	const TArray<FLxItemExchangeRecipe>& Recipes, const TArray<FText>& RecipeLabels)
{
	FText Error;
	if (!Asset || Asset->Roots.Num() != 1 || !Asset->Features.bEnableItemTransfer
		|| Recipes.IsEmpty() || Recipes.Num() != RecipeLabels.Num() || !Asset->ValidateTree(Error)) return false;
	auto* Root = Asset->FindNode(Asset->Roots[0]);
	auto* Graph = Cast<ULxInteractionTreeEdGraph>(Asset->EditorGraph);
	if (!Root || Root->Type != ELxInteractionActionType::Entrance || !Graph) return false;

	ULxInteractionTreeEdGraphNode* RootGraphNode = nullptr;
	int32 LastY = 0;
	for (UEdGraphNode* GraphNode : Graph->Nodes)
	{
		if (auto* TreeNode = Cast<ULxInteractionTreeEdGraphNode>(GraphNode))
		{
			LastY = FMath::Max(LastY, TreeNode->NodePosY);
			if (TreeNode->Data == Root) RootGraphNode = TreeNode;
		}
	}
	if (!RootGraphNode || !RootGraphNode->FindPin(TEXT("子项"))) return false;
	int32 LastOrder = 0;
	TSet<FGameplayTag> Products;
	for (const ULxInteractionTreeNodeData* Node : Asset->Nodes)
	{
		LastOrder = FMath::Max(LastOrder, Node->OptionOrder);
		if (Node->Type == ELxInteractionActionType::ItemTransfer) Products.Add(Node->ItemExchangeRecipe.Reward.ItemIDTag);
	}
	for (const auto& Recipe : Recipes)
	{
		if (!Recipe.Reward.ItemIDTag.IsValid() || Products.Contains(Recipe.Reward.ItemIDTag)) return false;
		Products.Add(Recipe.Reward.ItemIDTag);
	}
	if (LastOrder > MAX_int32 - Recipes.Num()) return false;
	Asset->Modify();
	Root->Modify();
	const int32 FirstNewIndex = Asset->Nodes.Num();
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		auto* Node = NewObject<ULxInteractionTreeNodeData>(Asset, NAME_None, RF_Transactional);
		Node->NodeId = FGuid::NewGuid();
		Node->Type = ELxInteractionActionType::ItemTransfer;
		Node->OptionOrder = ++LastOrder;
		Node->PromptText = RecipeLabels[Index];
		Node->ItemExchangeRecipe = Recipes[Index];
		Node->Emphasis = ELxInteractionEmphasis::None;
		Node->bCloseInteractionDialogue = true;
		Asset->Nodes.Add(Node);
		Root->Children.Add(Node->NodeId);
	}
	if (!Asset->ValidateTree(Error))
	{
		Root->Children.SetNum(Root->Children.Num() - Recipes.Num());
		Asset->Nodes.SetNum(FirstNewIndex);
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Error.ToString());
		return false;
	}

	// 只绘制追加的节点，旧编辑图及已序列化的节点标识继续使用。
	Graph->Modify();
	RootGraphNode->Modify();
	for (int32 Index = FirstNewIndex; Index < Asset->Nodes.Num(); ++Index)
	{
		FGraphNodeCreator<ULxInteractionTreeEdGraphNode> Creator(*Graph);
		auto* TreeNode = Creator.CreateNode();
		TreeNode->Data = Asset->Nodes[Index];
		TreeNode->NodePosX = RootGraphNode->NodePosX + 320;
		LastY += 160;
		TreeNode->NodePosY = LastY;
		Creator.Finalize();
		RootGraphNode->FindPin(TEXT("子项"))->MakeLinkTo(TreeNode->FindPin(TEXT("父项")));
	}
	Graph->NotifyGraphChanged();
	Asset->MarkPackageDirty();
	return true;
}

bool ULxInteractionTreeAssetFactory::AppendService(ULxInteractionTreeAsset* Asset, const FText& Label,
	ELxInteractionActionType Type, FGameplayTag TaughtProfession)
{
	const bool bProfession = Type == ELxInteractionActionType::LearnProfession;
	const bool bTrade = Type == ELxInteractionActionType::TradeContainer;
	if (bProfession ? !TaughtProfession.IsValid() : (!bTrade && Type != ELxInteractionActionType::FunctionPage)) return false;
	FText Error;
	if (!Asset || Asset->Roots.Num() != 1 || Label.IsEmpty() || !Asset->ValidateTree(Error)) return false;
	auto* Root = Asset->FindNode(Asset->Roots[0]);
	auto* Graph = Cast<ULxInteractionTreeEdGraph>(Asset->EditorGraph);
	if (!Root || Root->Type != ELxInteractionActionType::Entrance || !Graph) return false;
	UEdGraphPin* ParentPin = nullptr;
	int32 Column = 0;
	int32 Bottom = 0;
	int32 LastOrder = 0;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		auto* Entry = Cast<ULxInteractionTreeEdGraphNode>(Node);
		if (!Entry || !Entry->Data) continue;
		if (Entry->Data->Type == Type && (!bProfession || Entry->Data->TaughtProfession == TaughtProfession)) return false;
		LastOrder = FMath::Max(LastOrder, Entry->Data->OptionOrder);
		Bottom = FMath::Max(Bottom, Entry->NodePosY);
		if (Entry->Data == Root)
		{
			Column = Entry->NodePosX;
			ParentPin = Entry->FindPin(TEXT("子项"));
		}
	}
	if (!ParentPin || LastOrder == MAX_int32) return false;
	Asset->Modify();
	Root->Modify();
	const FLxInteractionTreeFeatures PreviousFeatures = Asset->Features;
	if (bProfession)
	{
		Asset->Features.bEnableProfessionLearning = true;
		Asset->Features.MultipleNodeTypes.Add(Type);
	}
	else if (bTrade) Asset->Features.bEnableTradeContainer = true;
	else Asset->Features.bEnableFunctionPage = true;
	auto* Page = NewObject<ULxInteractionTreeNodeData>(Asset, NAME_None, RF_Transactional);
	Page->NodeId = FGuid::NewGuid();
	Page->Type = Type;
	Page->TaughtProfession = TaughtProfession;
	Page->PromptText = Label;
	Page->OptionOrder = LastOrder + 1;
	Asset->Nodes.Add(Page);
	Root->Children.Add(Page->NodeId);
	if (!Asset->ValidateTree(Error))
	{
		Asset->Features = PreviousFeatures;
		Asset->Nodes.Pop();
		Root->Children.Pop();
		return false;
	}
	Graph->Modify();
	ParentPin->GetOwningNode()->Modify();
	FGraphNodeCreator<ULxInteractionTreeEdGraphNode> Creator(*Graph);
	auto* GraphNode = Creator.CreateNode();
	GraphNode->Data = Page;
	GraphNode->NodePosX = Column + 320;
	GraphNode->NodePosY = Bottom + 160;
	Creator.Finalize();
	ParentPin->MakeLinkTo(GraphNode->FindPin(TEXT("父项")));
	Graph->NotifyGraphChanged();
	Asset->MarkPackageDirty();
	return true;
}
