#include "LxInstantCombatEdGraph.h"

#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "ScopedTransaction.h"

namespace
{
	using Section = ELxInstantGraphSection;
	using Node = ULxInstantCombatEdNode;
	/** 原生输入引脚的固定标识。 */
	const FName InputPin(TEXT("进入"));
	/** 各区的中文标题。 */
	const TCHAR* SectionNames[] = { TEXT("事件入口"), TEXT("状态决策"), TEXT("行为决策"), TEXT("行为执行") };
	/** 连线与标题共享的分区颜色。 */
	const FLinearColor SectionColors[] = {
		FLinearColor(0.43, 0.18, 0.12), FLinearColor(0.18, 0.28, 0.55),
		FLinearColor(0.35, 0.19, 0.51), FLinearColor(0.10, 0.40, 0.28)
	};

	/** 返回分区使用的引脚类型。 */
	FName PinType(Section Value) { return FName(SectionNames[static_cast<uint8>(Value)]); }

	/** 返回单个随机分支对应的引脚标识。 */
	FName BranchPin(int32 Index) { return FName(*FString::Printf(TEXT("分支 %d"), Index + 1)); }

	/** 随机出口按当前参数显示分支概率。 */
	FText BranchLabel(FName Name, float Probability)
	{
		return FText::FromString(FString::Printf(TEXT("%s · %.2f"), *Name.ToString(), Probability));
	}

	/** 将反射枚举转为在图中使用的稳定标识。 */
	FName EventKey(ELxInstantEvent Event)
	{
		return FName(*StaticEnum<ELxInstantEvent>()->GetNameStringByValue(static_cast<int64>(Event)));
	}

	/** 构造不受数组重排影响的分区布局键。 */
	FString LayoutKey(Section Area, FName Key)
	{
		return FString::Printf(TEXT("%d/%s"), static_cast<int32>(Area), *Key.ToString());
	}

	/** 判定新增边是否形成绕开循环节点的回路。 */
	bool Reaches(const UEdGraphNode* From, const UEdGraphNode* To)
	{
		TArray<const UEdGraphNode*> Stack{From};
		TSet<const UEdGraphNode*> Visited;
		while (!Stack.IsEmpty())
		{
			const UEdGraphNode* Current = Stack.Pop();
			if (Current == To) return true;
			if (Visited.Contains(Current)) continue;
			Visited.Add(Current);
			for (const auto* Pin : Current->Pins)
				if (Pin->Direction == EGPD_Output)
					for (const auto* Link : Pin->LinkedTo) Stack.Add(Link->GetOwningNode());
		}
		return false;
	}

	/** 执行从菜单创建节点的交互。 */
	struct FAddInstantNode : FEdGraphSchemaAction
	{
		/** 节点的配置分区。 */
		Section Area;
		/** 事件、状态操作或流程类型的枚举值。 */
		uint8 Type;

		/** 构造原生图菜单项。 */
		FAddInstantNode(Section InArea, uint8 InType, const FText& Title)
			: FEdGraphSchemaAction(FText::FromString(SectionNames[static_cast<uint8>(InArea)]), Title, Title, 0)
			, Area(InArea), Type(InType) {}

		/** 创建配置并从来源引脚补上合法连线。 */
		virtual UEdGraphNode* PerformAction(UEdGraph* Parent, UEdGraphPin* From, const FVector2f& Location, bool bSelect) override
		{
			auto* Graph = Cast<ULxInstantCombatEdGraph>(Parent);
			if (!Graph) return nullptr;
			const FScopedTransaction Transaction(FText::FromString(TEXT("添加即时战斗节点")));
			const auto* FromNode = From ? Cast<Node>(From->GetOwningNode()) : nullptr;
			const Section FromArea = FromNode ? FromNode->Section : Section::Event;
			const FName FromKey = FromNode ? FromNode->Key : NAME_None;
			const FName FromPinName = From ? From->PinName : NAME_None;
			Node* NewNode = Graph->AddConfigNode(Area, Type, Location);
			if (NewNode && !FromKey.IsNone())
				if (auto* NewFrom = Graph->FindNode(FromArea, FromKey))
					if (auto* Pin = NewFrom->FindPin(FromPinName, EGPD_Output))
						if (auto* Input = NewNode->FindPin(InputPin, EGPD_Input)) Graph->GetSchema()->TryCreateConnection(Pin, Input);
			return NewNode;
		}
	};
}

ULxEventBehaviorTree* ULxInstantCombatEdGraph::GetAsset() const
{
	return GetTypedOuter<ULxEventBehaviorTree>();
}

ULxInstantCombatEdNode* ULxInstantCombatEdGraph::FindNode(Section Area, FName Key) const
{
	for (UEdGraphNode* Raw : Nodes)
		if (auto* Item = Cast<Node>(Raw); Item && Item->Section == Area && Item->Key == Key) return Item;
	return nullptr;
}

FLxInstantEventRoute* ULxInstantCombatEdNode::GetEvent() const
{
	auto* Asset = GetTypedOuter<ULxEventBehaviorTree>();
	return Section == ELxInstantGraphSection::Event && Asset
		? Asset->Events.FindByPredicate([this](const auto& Route) { return EventKey(Route.Event) == Key; }) : nullptr;
}

FLxInstantStateNode* ULxInstantCombatEdNode::GetState() const
{
	auto* Asset = GetTypedOuter<ULxEventBehaviorTree>();
	return Section == ELxInstantGraphSection::State && Asset
		? Asset->StateNodes.FindByPredicate([this](const auto& Item) { return Item.Id == Key; }) : nullptr;
}

FLxInstantFlowNode* ULxInstantCombatEdNode::GetFlow() const
{
	auto* Asset = GetTypedOuter<ULxEventBehaviorTree>();
	if (!Asset || (Section != ELxInstantGraphSection::Decision && Section != ELxInstantGraphSection::Behavior)) return nullptr;
	auto& Items = Section == ELxInstantGraphSection::Decision ? Asset->DecisionNodes : Asset->BehaviorNodes;
	return Items.FindByPredicate([this](const auto& Item) { return Item.Id == Key; });
}

void ULxInstantCombatEdNode::GetOutputPins(TArray<TPair<FName, ELxInstantGraphSection>>& Out) const
{
	using Area = ELxInstantGraphSection;
	if (GetEvent())
	{
		Out.Emplace(TEXT("状态决策"), Area::State);
		Out.Emplace(TEXT("行为决策"), Area::Decision);
	}
	else if (GetState()) Out.Emplace(TEXT("下一状态操作"), Area::State);
	else if (const auto* Flow = GetFlow())
	{
		switch (Flow->Kind)
		{
		case ELxInstantNodeKind::Loop:
		case ELxInstantNodeKind::Interrupt:
			Out.Emplace(TEXT("执行入口"), Area::Behavior);
			break;
		case ELxInstantNodeKind::Command:
			Out.Emplace(TEXT("完成"), Section);
			Out.Emplace(TEXT("失败"), Section);
			break;
		case ELxInstantNodeKind::Distance:
			Out.Emplace(TEXT("近"), Section);
			Out.Emplace(TEXT("中"), Section);
			Out.Emplace(TEXT("远"), Section);
			break;
		case ELxInstantNodeKind::Random:
			for (int32 Index = 0; Index < Flow->Branches.Num(); ++Index) Out.Emplace(BranchPin(Index), Section);
			break;
		default:
			Out.Emplace(TEXT("是"), Section);
			Out.Emplace(TEXT("否"), Section);
			break;
		}
	}
}

FName* ULxInstantCombatEdNode::GetLinkValue(FName PinName) const
{
	if (auto* Event = GetEvent()) return PinName == TEXT("状态决策") ? &Event->StateEntry : &Event->DecisionEntry;
	if (auto* State = GetState()) return &State->Next;
	if (auto* Flow = GetFlow())
	{
		if (Flow->Kind == ELxInstantNodeKind::Random)
		{
			for (int32 Index = 0; Index < Flow->Branches.Num(); ++Index)
				if (PinName == BranchPin(Index)) return &Flow->Branches[Index].Next;
			return nullptr;
		}
		if (PinName == TEXT("远")) return &Flow->Far;
		if (PinName == TEXT("否") || PinName == TEXT("中") || PinName == TEXT("失败")) return &Flow->Otherwise;
		return &Flow->Next;
	}
	return nullptr;
}

void ULxInstantCombatEdNode::AllocateDefaultPins()
{
	if (Section != ELxInstantGraphSection::Event) CreatePin(EGPD_Input, PinType(Section), InputPin);
	TArray<TPair<FName, ELxInstantGraphSection>> Outputs;
	GetOutputPins(Outputs);
	for (const auto& Output : Outputs)
	{
		auto* Pin = CreatePin(EGPD_Output, PinType(Output.Value), Output.Key);
		if (const auto* Flow = GetFlow(); Flow && Flow->Kind == ELxInstantNodeKind::Random)
			for (int32 Index = 0; Index < Flow->Branches.Num(); ++Index)
				if (Output.Key == BranchPin(Index))
					Pin->PinFriendlyName = BranchLabel(Output.Key, Flow->Branches[Index].Probability);
	}
}

FText ULxInstantCombatEdNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (const auto* Event = GetEvent())
		return StaticEnum<ELxInstantEvent>()->GetDisplayNameTextByValue(static_cast<int64>(Event->Event));
	FString Title = Key.ToString();
	if (const auto* State = GetState())
		Title += FString::Printf(TEXT("\n%s · %s"), State->bEnter ? TEXT("进入状态") : TEXT("退出状态"),
			*StaticEnum<ELxInstantState>()->GetDisplayNameTextByValue(static_cast<int64>(State->State)).ToString());
	if (const auto* Flow = GetFlow())
	{
		if (Flow->Kind == ELxInstantNodeKind::Loop) Title += TEXT("\n循环 · 一轮结束后重入");
		else if (Flow->Kind == ELxInstantNodeKind::Interrupt) Title += TEXT("\n打断 · 结束后恢复原循环");
		else if (Flow->Kind == ELxInstantNodeKind::CurrentInstruction)
			Title += FString::Printf(TEXT("\n当前指令 · %s"),
				*StaticEnum<ELxInstantCommand>()->GetDisplayNameTextByValue(static_cast<int64>(Flow->Command)).ToString());
		else if (Flow->Kind == ELxInstantNodeKind::Command)
			Title += FString::Printf(TEXT("\n%s · %s"),
				*StaticEnum<ELxInstantCommand>()->GetDisplayNameTextByValue(static_cast<int64>(Flow->Command)).ToString(),
				Flow->bCanInterrupt ? TEXT("可打断") : TEXT("不可打断"));
		else Title += TEXT("\n") + StaticEnum<ELxInstantNodeKind>()->GetDisplayNameTextByValue(static_cast<int64>(Flow->Kind)).ToString();
	}
	return FText::FromString(Title);
}

FLinearColor ULxInstantCombatEdNode::GetNodeTitleColor() const { return SectionColors[static_cast<uint8>(Section)]; }

FText ULxInstantCombatEdNode::GetTooltipText() const
{
	if (GetEvent()) return FText::FromString(TEXT("收到事件后先处理状态连线，再从行为决策连线选取流程。"));
	if (const auto* Flow = GetFlow())
	{
		if (Flow->Kind == ELxInstantNodeKind::Loop)
			return FText::FromString(TEXT("每轮结束后重新从执行入口开始，直到另一条循环覆盖。"));
		if (Flow->Kind == ELxInstantNodeKind::Interrupt)
			return FText::FromString(TEXT("当前指令允许打断时执行一次。结束后从原循环入口重新开始。"));
	}
	return GetNodeTitle(ENodeTitleType::FullTitle);
}

void ULxInstantCombatEdGraph::SynchronizeLinks()
{
	auto* Asset = GetAsset();
	if (!Asset) return;
	bool bChanged = false;
	for (UEdGraphNode* Raw : Nodes)
	{
		auto* Item = Cast<Node>(Raw);
		if (!Item) continue;
		for (const auto* Pin : Item->Pins)
		{
			if (Pin->Direction != EGPD_Output) continue;
			FName* Value = Item->GetLinkValue(Pin->PinName);
			if (!Value) continue;
			const auto* Target = Pin->LinkedTo.IsEmpty() ? nullptr : Cast<Node>(Pin->LinkedTo[0]->GetOwningNode());
			const FName Name = Target ? Target->Key : NAME_None;
			if (Name != *Value)
			{
				if (!bChanged) Asset->Modify();
				*Value = Name;
				bChanged = true;
			}
		}
	}
	if (bChanged) Asset->MarkPackageDirty();
}

const FPinConnectionResponse ULxInstantCombatEdSchema::CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const
{
	if (!A || !B || A->Direction == B->Direction || A->GetOwningNode() == B->GetOwningNode() ||
		A->GetOwningNode()->GetGraph() != B->GetOwningNode()->GetGraph())
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, FText::FromString(TEXT("请选择不同节点的输入与输出。")));
	if (A->PinType.PinCategory != B->PinType.PinCategory)
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, FText::FromString(TEXT("此出口需要连接到对应的配置分区。")));
	const UEdGraphPin* Output = A->Direction == EGPD_Output ? A : B;
	const UEdGraphPin* Input = A->Direction == EGPD_Input ? A : B;
	if (Reaches(Input->GetOwningNode(), Output->GetOwningNode()))
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, FText::FromString(TEXT("重复流程由循环节点控制。")));
	if (!Output->LinkedTo.IsEmpty())
		return FPinConnectionResponse(Output == A ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B,
			FText::FromString(TEXT("替换出口原有连线")));
	return FPinConnectionResponse(CONNECT_RESPONSE_MAKE, FText::GetEmpty());
}

bool ULxInstantCombatEdSchema::TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const
{
	if (!A || !B || CanCreateConnection(A, B).Response == CONNECT_RESPONSE_DISALLOW || A->LinkedTo.Contains(B)) return false;
	const FScopedTransaction Transaction(FText::FromString(TEXT("连接即时战斗节点")));
	auto* Graph = Cast<ULxInstantCombatEdGraph>(A->GetOwningNode()->GetGraph());
	if (!Graph || !Super::TryCreateConnection(A, B)) return false;
	Graph->SynchronizeLinks();
	return true;
}

void ULxInstantCombatEdSchema::BreakPinLinks(UEdGraphPin& Pin, bool bNotify) const
{
	if (Pin.LinkedTo.IsEmpty()) return;
	const FScopedTransaction Transaction(FText::FromString(TEXT("断开即时战斗引脚")));
	auto* Graph = Cast<ULxInstantCombatEdGraph>(Pin.GetOwningNode()->GetGraph());
	Super::BreakPinLinks(Pin, bNotify);
	if (Graph) Graph->SynchronizeLinks();
}

void ULxInstantCombatEdSchema::BreakSinglePinLink(UEdGraphPin* A, UEdGraphPin* B) const
{
	if (!A || !B || !A->LinkedTo.Contains(B)) return;
	const FScopedTransaction Transaction(FText::FromString(TEXT("断开即时战斗连线")));
	auto* Graph = Cast<ULxInstantCombatEdGraph>(A->GetOwningNode()->GetGraph());
	Super::BreakSinglePinLink(A, B);
	if (Graph) Graph->SynchronizeLinks();
}

void ULxInstantCombatEdSchema::BreakNodeLinks(UEdGraphNode& Item) const
{
	const FScopedTransaction Transaction(FText::FromString(TEXT("断开即时战斗节点")));
	Super::BreakNodeLinks(Item);
	if (auto* Graph = Cast<ULxInstantCombatEdGraph>(Item.GetGraph())) Graph->SynchronizeLinks();
}

FLinearColor ULxInstantCombatEdSchema::GetPinTypeColor(const FEdGraphPinType& Type) const
{
	for (uint8 Index = 0; Index < UE_ARRAY_COUNT(SectionNames); ++Index)
		if (Type.PinCategory == SectionNames[Index]) return FMath::Lerp(SectionColors[Index], FLinearColor::White, 0.50f);
	return FLinearColor::White;
}

void ULxInstantCombatEdGraph::RefreshFromAsset(bool bResetLayout)
{
	auto* Asset = GetAsset();
	if (!Asset) return;
	TArray<TPair<Section, FName>> Model;
	// 先排战斗和威胁入口，使接近、攻击、侧闪在图的第一屏。
	for (const ELxInstantEvent Event : {ELxInstantEvent::EnemyFound, ELxInstantEvent::SkillEffectObserved})
		if (Asset->Events.ContainsByPredicate([Event](const auto& Route) { return Route.Event == Event; }))
			Model.Emplace(Section::Event, EventKey(Event));
	for (const auto& Route : Asset->Events)
		if (Route.Event != ELxInstantEvent::EnemyFound && Route.Event != ELxInstantEvent::SkillEffectObserved)
			Model.Emplace(Section::Event, EventKey(Route.Event));
	for (const auto& Item : Asset->StateNodes) Model.Emplace(Section::State, Item.Id);
	for (const auto& Item : Asset->DecisionNodes) Model.Emplace(Section::Decision, Item.Id);
	for (const auto& Item : Asset->BehaviorNodes) Model.Emplace(Section::Behavior, Item.Id);

	bool bMatches = !bResetLayout && Nodes.Num() == Model.Num() + UE_ARRAY_COUNT(SectionNames);
	if (bMatches)
	{
		for (const auto& Entry : Model)
		{
			const auto* Item = FindNode(Entry.Key, Entry.Value);
			if (!Item) { bMatches = false; break; }
			TArray<TPair<FName, Section>> Outputs;
			Item->GetOutputPins(Outputs);
			if (Item->Pins.Num() != Outputs.Num() + (Item->Section == Section::Event ? 0 : 1)) { bMatches = false; break; }
			for (const auto& Output : Outputs)
			{
				const auto* Pin = Item->FindPin(Output.Key, EGPD_Output);
				const auto* Key = Item->GetLinkValue(Output.Key);
				const auto* Expected = Key && !Key->IsNone() ? FindNode(Output.Value, *Key) : nullptr;
				const auto* Actual = Pin && !Pin->LinkedTo.IsEmpty() ? Pin->LinkedTo[0]->GetOwningNode() : nullptr;
				if (!Pin || Pin->PinType.PinCategory != PinType(Output.Value) || Expected != Actual)
				{
					bMatches = false;
					break;
				}
			}
			if (const auto* Flow = Item->GetFlow(); bMatches && Flow && Flow->Kind == ELxInstantNodeKind::Random)
			{
				for (int32 Index = 0; Index < Flow->Branches.Num(); ++Index)
				{
					const FName Name = BranchPin(Index);
					const auto* Pin = Item->FindPin(Name, EGPD_Output);
					if (!Pin || !Pin->PinFriendlyName.EqualTo(BranchLabel(Name, Flow->Branches[Index].Probability)))
					{
						bMatches = false;
						break;
					}
				}
			}
			if (!bMatches) break;
		}
	}
	if (bMatches) return;

	TMap<FString, FIntPoint> OldPositions;
	if (!bResetLayout)
		for (const UEdGraphNode* Raw : Nodes)
			if (const auto* Item = Cast<Node>(Raw))
				OldPositions.Add(LayoutKey(Item->Section, Item->Key), FIntPoint(Item->NodePosX, Item->NodePosY));

	Modify();
	Nodes.Reset();
	TArray<Node*> Items;
	for (const auto& Entry : Model)
	{
		auto* Item = NewObject<Node>(this, NAME_None, RF_Transactional);
		Item->Section = Entry.Key;
		Item->Key = Entry.Value;
		Item->CreateNewGuid();
		Item->AllocateDefaultPins();
		Nodes.Add(Item);
		Items.Add(Item);
	}
	for (auto* Item : Items)
	{
		TArray<TPair<FName, Section>> Outputs;
		Item->GetOutputPins(Outputs);
		for (const auto& Output : Outputs)
			if (const auto* Key = Item->GetLinkValue(Output.Key); Key && !Key->IsNone())
				if (const auto* Target = FindNode(Output.Value, *Key))
					if (auto* Input = Target->FindPin(InputPin, EGPD_Input))
						Item->FindPin(Output.Key, EGPD_Output)->MakeLinkTo(Input);
	}

	TMap<const Node*, int32> Rows, Columns;
	int32 NextRow = 0;
	for (auto* Event : Items)
	{
		if (Event->Section != Section::Event) break;
		TArray<const Node*> Stack{Event};
		while (!Stack.IsEmpty())
		{
			const Node* Current = Stack.Pop();
			if (Rows.Contains(Current)) continue;
			Rows.Add(Current, NextRow);
			for (const auto* Pin : Current->Pins)
				if (Pin->Direction == EGPD_Output)
					for (const auto* Link : Pin->LinkedTo)
						if (const auto* Child = Cast<Node>(Link->GetOwningNode())) Stack.Add(Child);
		}
		++NextRow;
	}
	// 同一区内按前驱层级排成横向序列，有回路的旧配置也限制列数。
	for (int32 Pass = 0; Pass < 6; ++Pass)
		for (const auto* Item : Items)
			if (const auto* Input = Item->FindPin(InputPin, EGPD_Input))
				for (const auto* Link : Input->LinkedTo)
					if (const auto* Parent = Cast<Node>(Link->GetOwningNode()); Parent && Parent->Section == Item->Section)
						Columns.FindOrAdd(Item) = FMath::Min(5, FMath::Max(Columns.FindRef(Item), Columns.FindRef(Parent) + 1));

	int32 Left = 0;
	for (uint8 Index = 0; Index < UE_ARRAY_COUNT(SectionNames); ++Index)
	{
		const Section Area = static_cast<Section>(Index);
		TSet<FIntPoint> Occupied;
		int32 MinX = Left, MinY = 0, MaxX = Left + 280, MaxY = 160;
		int32 MissingRow = NextRow;
		for (auto* Item : Items)
		{
			if (Item->Section != Area) continue;
			int32 Row = Rows.Contains(Item) ? Rows.FindRef(Item) : MissingRow++;
			const int32 Column = Columns.FindRef(Item);
			while (Occupied.Contains(FIntPoint(Column, Row))) ++Row;
			Occupied.Add(FIntPoint(Column, Row));
			const auto* Saved = OldPositions.Find(LayoutKey(Area, Item->Key));
			Item->NodePosX = Saved ? Saved->X : Left + 42 + 290 * Column;
			Item->NodePosY = Saved ? Saved->Y : 80 + 152 * Row;
			MinX = FMath::Min(MinX, Item->NodePosX - 36);
			MinY = FMath::Min(MinY, Item->NodePosY - 65);
			MaxX = FMath::Max(MaxX, Item->NodePosX + 246);
			MaxY = FMath::Max(MaxY, Item->NodePosY + 142);
		}
		auto* Comment = NewObject<UEdGraphNode_Comment>(this, NAME_None, RF_Transactional);
		Comment->CreateNewGuid();
		Comment->NodeComment = SectionNames[Index];
		Comment->CommentColor = FLinearColor(SectionColors[Index].R, SectionColors[Index].G, SectionColors[Index].B, 0.30f);
		Comment->FontSize = 21;
		Comment->bCommentBubbleVisible = false;
		Comment->bCommentBubblePinned = false;
		Comment->NodePosX = MinX;
		Comment->NodePosY = MinY;
		Comment->NodeWidth = MaxX - MinX;
		Comment->NodeHeight = MaxY - MinY;
		Nodes.Add(Comment);
		Left = MaxX + 64;
	}
	Asset->MarkPackageDirty();
	NotifyGraphChanged();
}

ULxInstantCombatEdNode* ULxInstantCombatEdGraph::AddConfigNode(Section Area, uint8 Type, const FVector2f& Location)
{
	auto* Asset = GetAsset();
	if (!Asset) return nullptr;
	Asset->Modify();
	FName Key;
	if (Area == Section::Event)
	{
		const auto Event = static_cast<ELxInstantEvent>(Type);
		Key = EventKey(Event);
		if (FindNode(Area, Key)) return nullptr;
		Asset->Events.AddDefaulted_GetRef().Event = Event;
	}
	else
	{
		const bool bCommand = Area == Section::Behavior && Type >= 32;
		const FString Base = Area == Section::State ? (Type == 0 ? TEXT("进入状态") : TEXT("退出状态"))
			: bCommand ? StaticEnum<ELxInstantCommand>()->GetDisplayNameTextByValue(Type - 32).ToString()
			: StaticEnum<ELxInstantNodeKind>()->GetDisplayNameTextByValue(Type).ToString();
		Key = FName(*Base);
		for (int32 Suffix = 2; FindNode(Area, Key); ++Suffix)
			Key = FName(*FString::Printf(TEXT("%s %d"), *Base, Suffix));
		if (Area == Section::State)
		{
			auto& Item = Asset->StateNodes.AddDefaulted_GetRef();
			Item.Id = Key;
			Item.bEnter = Type == 0;
		}
		else
		{
			auto& Items = Area == Section::Decision ? Asset->DecisionNodes : Asset->BehaviorNodes;
			auto& Item = Items.AddDefaulted_GetRef();
			Item.Id = Key;
			Item.Kind = bCommand ? ELxInstantNodeKind::Command : static_cast<ELxInstantNodeKind>(Type);
			if (bCommand) Item.Command = static_cast<ELxInstantCommand>(Type - 32);
			if (Item.Kind == ELxInstantNodeKind::Random) Item.Branches.SetNum(2);
		}
	}
	RefreshFromAsset();
	auto* Item = FindNode(Area, Key);
	if (Item)
		for (const UEdGraphNode* Raw : Nodes)
			if (const auto* Box = Cast<UEdGraphNode_Comment>(Raw);
				Box && Box->NodeComment == SectionNames[static_cast<uint8>(Area)] &&
				Location.X >= Box->NodePosX && Location.X + 205 <= Box->NodePosX + Box->NodeWidth &&
				Location.Y >= Box->NodePosY + 45 && Location.Y + 100 <= Box->NodePosY + Box->NodeHeight)
			{
				Item->Modify();
				Item->SetPosition(Location);
				break;
			}
	return Item;
}

void ULxInstantCombatEdGraph::DeleteConfigNodes(const TArray<ULxInstantCombatEdNode*>& Selected)
{
	auto* Asset = GetAsset();
	if (!Asset || Selected.IsEmpty()) return;
	Asset->Modify();
	Modify();
	for (auto* Item : Selected)
	{
		Item->Modify();
		Item->BreakAllNodeLinks();
		Nodes.Remove(Item);
	}
	SynchronizeLinks();
	for (const auto* Item : Selected)
	{
		const auto Key = Item->Key;
		switch (Item->Section)
		{
		case Section::Event: Asset->Events.RemoveAll([Key](const auto& Row) { return EventKey(Row.Event) == Key; }); break;
		case Section::State: Asset->StateNodes.RemoveAll([Key](const auto& Row) { return Row.Id == Key; }); break;
		case Section::Decision: Asset->DecisionNodes.RemoveAll([Key](const auto& Row) { return Row.Id == Key; }); break;
		case Section::Behavior: Asset->BehaviorNodes.RemoveAll([Key](const auto& Row) { return Row.Id == Key; }); break;
		}
	}
	Asset->MarkPackageDirty();
	NotifyGraphChanged();
}

void ULxInstantCombatEdSchema::GetGraphContextActions(FGraphContextMenuBuilder& Builder) const
{
	auto* Graph = Cast<ULxInstantCombatEdGraph>(Builder.CurrentGraph);
	const auto* Asset = Graph ? Graph->GetAsset() : nullptr;
	if (!Asset) return;
	/** 从输出拖出时只显示目标分区可新增的节点。 */
	const auto Add = [&Builder](Section Area, uint8 Type, const FText& Name)
	{
		if (!Builder.FromPin || (Builder.FromPin->Direction == EGPD_Output && Builder.FromPin->PinType.PinCategory == PinType(Area)))
			Builder.AddAction(MakeShared<FAddInstantNode>(Area, Type, Name));
	};
	const auto* Events = StaticEnum<ELxInstantEvent>();
	for (int32 Index = 0; Index < Events->NumEnums() - 1; ++Index)
	{
		const auto Type = static_cast<ELxInstantEvent>(Events->GetValueByIndex(Index));
		if (Asset->SupportsEvent(Type) && !Asset->Events.ContainsByPredicate([Type](const auto& Route) { return Route.Event == Type; }))
			Add(Section::Event, static_cast<uint8>(Type), Events->GetDisplayNameTextByIndex(Index));
	}
	Add(Section::State, 0, FText::FromString(TEXT("进入状态")));
	Add(Section::State, 1, FText::FromString(TEXT("退出状态")));
	const auto* Kinds = StaticEnum<ELxInstantNodeKind>();
	for (int32 Index = 0; Index < Kinds->NumEnums() - 1; ++Index)
	{
		const uint8 Kind = static_cast<uint8>(Kinds->GetValueByIndex(Index));
		if (Kind == static_cast<uint8>(ELxInstantNodeKind::Command) || !Asset->SupportsNode(static_cast<ELxInstantNodeKind>(Kind))) continue;
		Add(Section::Decision, Kind, Kinds->GetDisplayNameTextByIndex(Index));
		if (Kind < static_cast<uint8>(ELxInstantNodeKind::Loop) || Kind == static_cast<uint8>(ELxInstantNodeKind::SelfInvulnerable))
			Add(Section::Behavior, Kind, Kinds->GetDisplayNameTextByIndex(Index));
	}
	const auto* Commands = StaticEnum<ELxInstantCommand>();
	for (int32 Index = 0; Index < Commands->NumEnums() - 1; ++Index)
	{
		const auto Command = static_cast<ELxInstantCommand>(Commands->GetValueByIndex(Index));
		if (Asset->SupportsCommand(Command))
			Add(Section::Behavior, 32 + static_cast<uint8>(Command), Commands->GetDisplayNameTextByIndex(Index));
	}
}
