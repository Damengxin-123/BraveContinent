#include "LxInstantCombatAssetEditor.h"

#include "EdGraph/EdGraphPin.h"
#include "Editor.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandList.h"
#include "Framework/Docking/TabManager.h"
#include "GraphEditor.h"
#include "IDetailsView.h"
#include "IStructureDetailsView.h"
#include "LxInstantCombatEdGraph.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** 图主标签页的稳定标识。 */
	const FName GraphTab(TEXT("LxInstantCombat_Graph"));
}

UClass* FLxInstantCombatAssetTypeActions::GetSupportedClass() const
{
	return ULxInstantCombatTree::StaticClass();
}

UClass* FLxPerformanceAssetTypeActions::GetSupportedClass() const
{
	return ULxPerformanceTree::StaticClass();
}

UClass* FLxNpcBehaviorAssetTypeActions::GetSupportedClass() const
{
	return ULxNpcBehaviorTree::StaticClass();
}

UClass* FLxTeammateAssetTypeActions::GetSupportedClass() const
{
	return ULxTeammateBehaviorTree::StaticClass();
}

UClass* FLxSummonAssetTypeActions::GetSupportedClass() const
{
	return ULxSummonBehaviorTree::StaticClass();
}

FText FLxInstantCombatAssetEditor::GetBaseToolkitName() const
{
	return EditingAsset.IsValid() ? EditingAsset->GetClass()->GetDisplayNameText() : FText::FromString(TEXT("角色事件行为树"));
}

void FLxInstantCombatAssetTypeActions::OpenAssetEditor(const TArray<UObject*>& Objects, TSharedPtr<IToolkitHost> Host)
{
	for (UObject* Object : Objects)
		if (auto* Asset = Cast<ULxEventBehaviorTree>(Object))
			MakeShared<FLxInstantCombatAssetEditor>()->Init(
				Host.IsValid() ? EToolkitMode::WorldCentric : EToolkitMode::Standalone, Host, Asset);
}

void FLxInstantCombatAssetEditor::Init(EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, ULxEventBehaviorTree* Asset)
{
	EditingAsset = Asset;
	Asset->SetFlags(RF_Transactional);
	auto* Graph = Cast<ULxInstantCombatEdGraph>(Asset->EditorGraph);
	if (!Graph)
	{
		Asset->Modify();
		Graph = NewObject<ULxInstantCombatEdGraph>(Asset, NAME_None, RF_Transactional);
		Graph->Schema = ULxInstantCombatEdSchema::StaticClass();
		Asset->EditorGraph = Graph;
	}
	EditingGraph = Graph;
	Graph->RefreshFromAsset();
	Commands = MakeShared<FUICommandList>();
	Commands->MapAction(FGenericCommands::Get().Delete, FExecuteAction::CreateSP(this, &FLxInstantCombatAssetEditor::DeleteSelectedNodes));
	const auto Layout = FTabManager::NewLayout("LxInstantCombatEditorLayout_v1")
		->AddArea(FTabManager::NewPrimaryArea()->SetOrientation(Orient_Vertical)
			->Split(FTabManager::NewStack()->AddTab(GraphTab, ETabState::OpenedTab)));
	InitAssetEditor(Mode, Host, TEXT("LxInstantCombatEditor"), Layout, true, true, Asset);
	if (GraphEditor) GraphEditor->ZoomToFit(false);
	if (GEditor) GEditor->RegisterForUndo(this);
}

FLxInstantCombatAssetEditor::~FLxInstantCombatAssetEditor()
{
	if (GEditor) GEditor->UnregisterForUndo(this);
}

void FLxInstantCombatAssetEditor::RegisterTabSpawners(const TSharedRef<FTabManager>& Manager)
{
	FAssetEditorToolkit::RegisterTabSpawners(Manager);
	Manager->RegisterTabSpawner(GraphTab, FOnSpawnTab::CreateSP(this, &FLxInstantCombatAssetEditor::SpawnGraphTab))
		.SetDisplayName(GetBaseToolkitName());
}

void FLxInstantCombatAssetEditor::UnregisterTabSpawners(const TSharedRef<FTabManager>& Manager)
{
	Manager->UnregisterTabSpawner(GraphTab);
	FAssetEditorToolkit::UnregisterTabSpawners(Manager);
}

TSharedRef<SDockTab> FLxInstantCombatAssetEditor::SpawnGraphTab(const FSpawnTabArgs& Args)
{
	auto& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DetailsArgs;
	DetailsArgs.bHideSelectionTip = true;
	DetailsArgs.bUpdatesFromSelection = false;
	DetailsArgs.bLockable = false;
	AssetDetails = Properties.CreateDetailView(DetailsArgs);
	AssetDetails->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([](const FPropertyAndParent& Property)
	{
		/** 连线与节点组由图管理，详情只保留通用配置。 */
		const auto IsNodeArray = [](const FProperty& Field)
		{
			const FName Name = Field.GetFName();
			return Name == TEXT("Events") || Name == TEXT("StateNodes") ||
				Name == TEXT("DecisionNodes") || Name == TEXT("BehaviorNodes");
		};
		if (IsNodeArray(Property.Property)) return false;
		for (const auto* Parent : Property.ParentProperties)
			if (Parent && IsNodeArray(*Parent)) return false;
		return true;
	}));
	AssetDetails->SetObject(EditingAsset.Get());
	NodeDetails = Properties.CreateStructureDetailView(DetailsArgs, FStructureDetailsViewArgs(), nullptr);
	NodeDetails->GetDetailsView()->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([this](const FPropertyAndParent& Property)
	{
		const FName Name = Property.Property.GetFName();
		// 伙伴专用节点只展示有实际作用的参数。
		const auto* Flow = SelectedNode.IsValid() ? SelectedNode->GetFlow() : nullptr;
		if (Flow && Flow->Kind == ELxInstantNodeKind::Command && Flow->Command >= ELxInstantCommand::FollowLeader)
		{
			if (Name == TEXT("Tag") && Flow->Command != ELxInstantCommand::CompanionAttack) return false;
			if (Name == TEXT("DurationSeconds") && (Flow->Command == ELxInstantCommand::HoldPosition ||
				Flow->Command == ELxInstantCommand::FollowLeader)) return false;
			if (Name == TEXT("DistanceMeters") && Flow->Command == ELxInstantCommand::HoldPosition) return false;
		}
		return Name != TEXT("StateEntry") && Name != TEXT("DecisionEntry") && Name != TEXT("Next") &&
			Name != TEXT("Otherwise") && Name != TEXT("Far");
	}));
	NodeDetails->GetDetailsView()->SetIsPropertyReadOnlyDelegate(FIsPropertyReadOnly::CreateLambda([](const FPropertyAndParent& Property)
	{
		const FName Name = Property.Property.GetFName();
		return Name == TEXT("Kind") || Name == TEXT("Event");
	}));
	NodeDetails->GetOnFinishedChangingPropertiesDelegate().AddSP(this, &FLxInstantCombatAssetEditor::CommitDetails);
	SGraphEditor::FGraphEditorEvents Events;
	Events.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(this, &FLxInstantCombatAssetEditor::OnSelectionChanged);
	GraphEditor = SNew(SGraphEditor).GraphToEdit(EditingGraph.Get()).GraphEvents(Events)
		.AdditionalCommands(Commands).IsEditable(true).ShowGraphStateOverlay(false);

	return SNew(SDockTab)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 5)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[SNew(SButton).Text(FText::FromString(TEXT("聚焦攻击与侧闪")))
				.Visibility(Cast<ULxInstantCombatTree>(EditingAsset.Get()) ? EVisibility::Visible : EVisibility::Collapsed)
				.OnClicked(this, &FLxInstantCombatAssetEditor::FocusCombat)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[SNew(SButton).Text(FText::FromString(TEXT("查看全图"))).OnClicked(this, &FLxInstantCombatAssetEditor::ShowAll)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)
			[SNew(SButton).Text(FText::FromString(TEXT("整理布局"))).OnClicked(this, &FLxInstantCombatAssetEditor::ArrangeGraph)]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[SNew(STextBlock).Text(this, &FLxInstantCombatAssetEditor::GetValidationText).AutoWrapText(true)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 5)
		[SNew(STextBlock).Text(FText::FromString(Cast<ULxCompanionBehaviorTree>(EditingAsset.Get())
			? TEXT("伙伴攻击可指定技能及释放距离。留空时优先使用驯服或复活前的攻击技能，其次使用普攻。主人改令会中断旧任务，死战不受离队距离限制。")
			: TEXT("事件先走状态决策，再选行为。打断流程结束后，执行层自动从原循环入口重启。"))).AutoWrapText(true)]
		+ SVerticalBox::Slot().FillHeight(1)
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.78f)[GraphEditor.ToSharedRef()]
			+ SSplitter::Slot().Value(0.22f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return SelectedNode.IsValid() ? EVisibility::Collapsed : EVisibility::Visible; })
					+ SVerticalBox::Slot().FillHeight(1)[AssetDetails.ToSharedRef()]
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return SelectedNode.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().FillHeight(1)[NodeDetails->GetWidget().ToSharedRef()]
				]
			]
		]
	];
}

void FLxInstantCombatAssetEditor::OnSelectionChanged(const TSet<UObject*>& Selection)
{
	SelectedNode.Reset();
	Draft.Reset();
	if (Selection.Num() == 1) SelectedNode = Cast<ULxInstantCombatEdNode>(*Selection.CreateConstIterator());
	if (const auto* Node = SelectedNode.Get())
	{
		/** 从实际运行结构复制节点的属性供详情编辑。 */
		const auto Copy = [this](const auto* Source)
		{
			using ConfigType = std::remove_cv_t<std::remove_pointer_t<decltype(Source)>>;
			if (!Source) return;
			Draft = MakeShared<FStructOnScope>(ConfigType::StaticStruct());
			*reinterpret_cast<ConfigType*>(Draft->GetStructMemory()) = *Source;
		};
		if (auto* State = Node->GetState()) Copy(State);
		else if (auto* Flow = Node->GetFlow()) Copy(Flow);
		else if (auto* Event = Node->GetEvent()) Copy(Event);
		NodeDetails->SetCustomName(Node->GetNodeTitle(ENodeTitleType::ListView));
	}
	NodeDetails->SetStructureData(Draft);
}

void FLxInstantCombatAssetEditor::CommitDetails(const FPropertyChangedEvent& Event)
{
	auto* Asset = EditingAsset.Get();
	auto* Graph = EditingGraph.Get();
	auto* Node = SelectedNode.Get();
	if (!Asset || !Graph || !Node || !Draft || Node->GetEvent()) return;
	const FScopedTransaction Transaction(FText::FromString(TEXT("编辑即时战斗节点参数")));
	/** 改名时同步所有指向节点的已有连线。 */
	const auto Write = [this, Asset, Graph, Node, &Event](auto* Destination)
	{
		using ConfigType = std::remove_pointer_t<decltype(Destination)>;
		auto& Value = *reinterpret_cast<ConfigType*>(Draft->GetStructMemory());
		const FName Previous = Node->Key;
		if (Value.Id.IsNone() || (Value.Id != Previous && Graph->FindNode(Node->Section, Value.Id)))
			Value.Id = Previous;
		// 连线可能在详情打开后变更，写参数时以资产当前引用为准。
		Value.Next = Destination->Next;
		if constexpr (std::is_same_v<ConfigType, FLxInstantFlowNode>)
		{
			Value.Otherwise = Destination->Otherwise;
			Value.Far = Destination->Far;
			const int32 ChangedIndex = Event.GetArrayIndex(TEXT("Branches"));
			const bool bRemoved = Value.Branches.Num() < Destination->Branches.Num() && ChangedIndex >= 0;
			const bool bInserted = Value.Branches.Num() > Destination->Branches.Num() && ChangedIndex >= 0;
			for (int32 Index = 0; Index < Value.Branches.Num(); ++Index)
			{
				const int32 OldIndex = bRemoved && Index >= ChangedIndex ? Index + 1
					: bInserted && Index >= ChangedIndex ? Index - 1 : Index;
				Value.Branches[Index].Next = (bInserted && Index == ChangedIndex) || !Destination->Branches.IsValidIndex(OldIndex)
					? NAME_None : Destination->Branches[OldIndex].Next;
			}
		}
		Asset->Modify();
		*Destination = Value;
		if (Value.Id != Previous)
		{
			Node->Modify();
			Node->Key = Value.Id;
			Graph->SynchronizeLinks();
		}
	};
	const auto Section = Node->Section;
	if (auto* State = Node->GetState()) Write(State);
	else if (auto* Flow = Node->GetFlow()) Write(Flow);
	const FName Key = Node->Key;
	Asset->MarkPackageDirty();
	Graph->RefreshFromAsset();
	GraphEditor->NotifyGraphChanged();
	// 重建引脚后保留选择，并避免复用已移出图的对象。
	if (auto* Current = Graph->FindNode(Section, Key); Current && Current != Node)
		GraphEditor->SetNodeSelection(Current, true);
}

void FLxInstantCombatAssetEditor::DeleteSelectedNodes()
{
	auto* Graph = EditingGraph.Get();
	if (!Graph || !GraphEditor) return;
	TArray<ULxInstantCombatEdNode*> Nodes;
	for (auto* Object : GraphEditor->GetSelectedNodes())
		if (auto* Node = Cast<ULxInstantCombatEdNode>(Object)) Nodes.Add(Node);
	if (Nodes.IsEmpty()) return;
	const FScopedTransaction Transaction(FText::FromString(TEXT("删除即时战斗节点")));
	GraphEditor->ClearSelectionSet();
	Graph->DeleteConfigNodes(Nodes);
}

void FLxInstantCombatAssetEditor::PostUndo(bool bSuccess)
{
	if (!bSuccess || !GraphEditor || !EditingGraph.IsValid()) return;
	GraphEditor->ClearSelectionSet();
	OnSelectionChanged({});
	EditingGraph->RefreshFromAsset();
	GraphEditor->NotifyGraphChanged();
	if (AssetDetails) AssetDetails->ForceRefresh();
}

FReply FLxInstantCombatAssetEditor::FocusCombat()
{
	auto* Graph = EditingGraph.Get();
	if (!GraphEditor || !Graph) return FReply::Handled();
	TArray<UEdGraphNode*> Stack;
	for (const FName Name : {FName(TEXT("EnemyFound")), FName(TEXT("SkillEffectObserved"))})
		if (auto* Node = Graph->FindNode(ELxInstantGraphSection::Event, Name)) Stack.Add(Node);
	if (Stack.IsEmpty()) return ShowAll();
	GraphEditor->ClearSelectionSet();
	TSet<UEdGraphNode*> Visited;
	while (!Stack.IsEmpty())
	{
		auto* Node = Stack.Pop();
		if (Visited.Contains(Node)) continue;
		Visited.Add(Node);
		GraphEditor->SetNodeSelection(Node, true);
		for (const auto* Pin : Node->Pins)
			if (Pin->Direction == EGPD_Output)
				for (const auto* Link : Pin->LinkedTo) Stack.Add(Link->GetOwningNode());
	}
	GraphEditor->ZoomToFit(true);
	return FReply::Handled();
}

FReply FLxInstantCombatAssetEditor::ShowAll()
{
	if (GraphEditor)
	{
		GraphEditor->ClearSelectionSet();
		GraphEditor->ZoomToFit(false);
	}
	return FReply::Handled();
}

FReply FLxInstantCombatAssetEditor::ArrangeGraph()
{
	if (EditingGraph.IsValid() && GraphEditor)
	{
		const FScopedTransaction Transaction(FText::FromString(TEXT("整理即时战斗节点布局")));
		GraphEditor->ClearSelectionSet();
		EditingGraph->RefreshFromAsset(true);
		GraphEditor->ZoomToFit(false);
	}
	return FReply::Handled();
}

FText FLxInstantCombatAssetEditor::GetValidationText() const
{
	FText Error;
	if (EditingAsset.IsValid() && !EditingAsset->ValidateConfiguration(Error))
		return FText::Format(FText::FromString(TEXT("待修正 · {0}")), Error);
	return FText::FromString(TEXT("配置有效"));
}
