#include "LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/UI/MainMenu/LxConfirmDialogWidget.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxDriverSeatComponent.h"

#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxQuestInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxItemTransferInteractionComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxFunctionPageInteractionComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputData.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestSeat.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxGardenBed.h"

namespace
{
	/** 忽略碰撞查询的顺序变化，保留仍可选入口的相对位置。 */
	template<class T>
	bool UpdateNearbyCandidates(TArray<TWeakObjectPtr<T>>& Queue, const TArray<TWeakObjectPtr<T>>& Nearby)
	{
		const int32 Removed = Queue.RemoveAll([&Nearby](const auto& Item)
		{
			return !Item.IsValid() || !Nearby.Contains(Item);
		});
		const int32 Remaining = Queue.Num();
		for (const auto& Item : Nearby)
			if (Item.IsValid()) Queue.AddUnique(Item);
		return Removed || Remaining != Queue.Num();
	}

	/** 按玩家当前成员列表生成操作，不依赖不同角色的复制先后顺序。 */
	void AddPartyOptions(TArray<FLxInteractionOption>& Options, const ULxCompanionComponent& Companion,
		ALxAICharacter* Character, bool bShowName)
	{
		// 同时靠近多名伙伴时，在操作旁显示角色名称。
		const auto Add = [&](ELxPartyInteraction Action, const FText& Text)
		{
			auto& Entry = Options.AddDefaulted_GetRef();
			Entry.PartyCharacter = Character;
			Entry.PartyAction = Action;
			Entry.InteractionType = ELxInteractionActionType::Entrance;
			Entry.PromptText = Text;
			if (bShowName) Entry.EmphasisText = Character->GetCharacterNamingText();
		};
		const auto* Member = Companion.FindMember(Character);
		if (!Member)
		{
			if (Character->bRecruitable && !Character->IsSummonedCompanion())
				Add(ELxPartyInteraction::Recruit, NSLOCTEXT("LxParty", "Recruit", "邀请入队"));
		}
		else if (Member->Kind == ELxCompanionKind::Teammate)
			Add(ELxPartyInteraction::Leave, NSLOCTEXT("LxParty", "Leave", "离队"));
	}

	/** 仅折叠纯配方分组，保留混有任务、商店或其他对话的分支。 */
	bool IsRecipeBranch(const ULxInteractionNode* Node, ULxPlayerInteractionModule* Player, bool& bHasAvailableRecipe)
	{
		if (!Node) return false;
		if (const auto* Recipe = Cast<ULxItemTransferInteractionComponent>(Node->GetInteractionFeature()))
		{
			if (!Recipe->IsRecipe()) return false;
			bHasAvailableRecipe = bHasAvailableRecipe || Recipe->IsRecipeAvailable(Player);
			return true;
		}
		if (Node->GetInteractionActionType() != ELxInteractionActionType::Dialogue) return false;
		const auto Children = Node->GetChildNodes();
		for (const auto* Child : Children)
		{
			if (!IsRecipeBranch(Child, Player, bHasAvailableRecipe)) return false;
		}
		return !Children.IsEmpty();
	}

	/** 同一对象的同级制作选项只显示一次，保留第一个可访问分支作为导航位置。 */
	void AddGroupedOption(TArray<FLxInteractionOption>& Options, FLxInteractionOption Option,
		ULxPlayerInteractionModule* Player, bool& bAddedCrafting)
	{
		bool bAvailable = false;
		if (IsRecipeBranch(Option.InteractionNode, Player, bAvailable))
		{
			if (!bAvailable || bAddedCrafting) return;
			bAddedCrafting = true;
			Option.bOpensItemCrafting = true;
			Option.InteractionType = ELxInteractionActionType::FunctionPage;
			Option.PromptText = NSLOCTEXT("LxItemCrafting", "Entry", "物品制作");
			Option.Emphasis = ELxInteractionEmphasis::Item;
			Option.EmphasisText = FText::GetEmpty();
		}
		Options.Add(MoveTemp(Option));
	}

	/** 功能决定强调类别，普通对话可在节点上另行配置。 */
	ELxInteractionEmphasis GetDefaultEmphasis(ELxInteractionActionType Type)
	{
		switch (Type)
		{
		case ELxInteractionActionType::ItemTransfer:
		case ELxInteractionActionType::TreasureChest:
		case ELxInteractionActionType::TradeContainer: return ELxInteractionEmphasis::Item;
		case ELxInteractionActionType::Quest:
		case ELxInteractionActionType::TriggerMechanism: return ELxInteractionEmphasis::Event;
		case ELxInteractionActionType::LearnProfession: return ELxInteractionEmphasis::Profession;
		default: return ELxInteractionEmphasis::None;
		}
	}

	/** 在物品传递选项前显示最多两项名称和数量，名称来自正式物品配置。 */
	FText MakeTransferSummary(const ULxItemTransferInteractionComponent& Transfer)
	{
		if (Transfer.IsGroundPickup()) return FText::GetEmpty();
		TArray<FLxItemQuote> Items;
		Transfer.GetItemTransferList(Items);
		TArray<FText> Labels;
		for (const FLxItemQuote& Item : Items)
		{
			if (Labels.Num() >= 2) break;
			if (const FLxItemInformationBase* Info = LxItemConfig::GetItemData(Item.ItemIDTag); Info && Item.ItemCount > 0)
				Labels.Add(FText::Format(NSLOCTEXT("InteractionOption", "TransferItemCount", "{0} ×{1}"),
					Info->ItemDisplayName, FText::AsNumber(Item.ItemCount)));
		}
		const FText Summary = FText::Join(FText::FromString(TEXT("、")), Labels);
		return Items.Num() > 2 && Labels.Num() == 2
			? FText::Format(NSLOCTEXT("InteractionOption", "TransferMore", "{0} 等{1}项"), Summary, FText::AsNumber(Items.Num()))
			: Summary;
	}

	bool IsInteractionModuleControlledByLocalPlayer(const ALxBaseCharacter* InCharacter)
	{
		const APlayerController* PlayerController = InCharacter
			? Cast<APlayerController>(InCharacter->GetController())
			: nullptr;
		return PlayerController && PlayerController->GetLocalPlayer();
	}
}

void ULxPlayerInteractionModule::InitializeModule(ULxPlayerControlComponent* InOwnerComponent)
{
	Super::InitializeModule(InOwnerComponent);
	ALxBaseCharacter* OwnerCharacter = GetPlayerCharacter();
	if (!IsInteractionModuleControlledByLocalPlayer(OwnerCharacter))
	{
		UnregisterAllInputActionReceives();
		return;
	}

	if (ULxCharacterDataTransactionComponent* Transaction =
		OwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
	{
		Transaction->OnQuestsChanged.RemoveAll(this);
		Transaction->OnQuestsChanged.AddUniqueDynamic(this, &ULxPlayerInteractionModule::HandleInteractionRequirementChanged);
		Transaction->OnProfessionsChanged.RemoveAll(this);
		Transaction->OnProfessionsChanged.AddUniqueDynamic(this, &ULxPlayerInteractionModule::HandleInteractionRequirementChanged);
	}

	InitMonitorRegistration();
}

void ULxPlayerInteractionModule::ShutdownModule()
{
	if (ALxBaseCharacter* OwnerCharacter = GetPlayerCharacter())
	{
		if (ULxCharacterDataTransactionComponent* Transaction =
			OwnerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			Transaction->OnQuestsChanged.RemoveAll(this);
			Transaction->OnProfessionsChanged.RemoveAll(this);
		}
	}
	ClearInteractableComponents();
	Super::ShutdownModule();
}

void ULxPlayerInteractionModule::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	ALxBaseCharacter* OwnerCharacter = GetPlayerCharacter();
	if (!IsInteractionModuleControlledByLocalPlayer(OwnerCharacter))
	{
		return;
	}

	if (!InValue.m_blValue)
	{
		return;
	}

	if (InInputActionID == ELxInputActionID::InteractionInteract)
	{
		auto* Rest = GetPlayerCharacter()->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (Rest && Rest->IsResting()) Rest->ToggleTimeAcceleration();
		else if (!OnConfirmEntrance.ExecuteIfBound() && CanSelectEntranceOption() && !CachedEntranceOptions.IsEmpty())
			SelectEntranceOptionByIndex(0);
	}
	else if (InInputActionID == ELxInputActionID::InteractionBack)
	{
		BackToParentInteractionNode();
	}
	else if (InInputActionID == ELxInputActionID::InteractionCancel)
	{
		CancelInteraction();
	}
}

void ULxPlayerInteractionModule::InitMonitorRegistration()
{
	RegisterInputActionReceive(ELxInputActionID::InteractionInteract);
	RegisterInputActionReceive(ELxInputActionID::InteractionBack);
	RegisterInputActionReceive(ELxInputActionID::InteractionCancel);
}

void ULxPlayerInteractionModule::AddInteractableComponent(ULxInteractableComponent* InInteractableComponent)
{
	// 交互条件可能在范围内动态变化，因此队列只表示“在交互范围内”。
	if (!InInteractableComponent || InteractableQueue.Contains(InInteractableComponent))
	{
		return;
	}
	
	InteractableQueue.Add(InInteractableComponent);
	BindInteractableComponent(InInteractableComponent);
	RefreshEntranceOptions();
}

void ULxPlayerInteractionModule::RemoveInteractableComponent(ULxInteractableComponent* InInteractableComponent)
{
	if (!InInteractableComponent)
	{
		return;
	}

	UnbindInteractableComponent(InInteractableComponent);
	InteractableQueue.Remove(InInteractableComponent);

	if (CurrentInteractableComponent == InInteractableComponent)
	{
		CancelInteraction();
	}

	RefreshEntranceOptions();
}

void ULxPlayerInteractionModule::ClearInteractableComponents()
{
	for (ULxInteractableComponent* InteractableComponent : InteractableQueue)
	{
		UnbindInteractableComponent(InteractableComponent);
	}

	InteractableQueue.Reset();
	DriverSeats.Reset();
	PartyCandidates.Reset();
	CancelInteraction();
	RefreshEntranceOptions();
}

void ULxPlayerInteractionModule::UpdateCompanionCandidates(const TArray<TWeakObjectPtr<ULxDriverSeatComponent>>& Seats,
	const TArray<TWeakObjectPtr<ALxAICharacter>>& Characters)
{
	const bool bSeatsChanged = UpdateNearbyCandidates(DriverSeats, Seats);
	const bool bPartyChanged = UpdateNearbyCandidates(PartyCandidates, Characters);
	if (bSeatsChanged || bPartyChanged) RefreshEntranceOptions();
}

TArray<ULxInteractableComponent*> ULxPlayerInteractionModule::GetInteractableQueue() const
{
	TArray<ULxInteractableComponent*> Result;
	for (ULxInteractableComponent* InteractableComponent : InteractableQueue)
	{
		Result.Add(InteractableComponent);
	}
	return Result;
}

bool ULxPlayerInteractionModule::IsInteractableComponentInRange(
	const ULxInteractableComponent* InInteractableComponent) const
{
	return InInteractableComponent && InteractableQueue.Contains(InInteractableComponent)
        && (!InInteractableComponent->bPlayerDrivenRangeDetection
            || InInteractableComponent->IsActorInsidePassiveRange(GetPlayerCharacter()));
}

void ULxPlayerInteractionModule::RefreshEntranceOptions()
{
	// 入口选项按照可交互对象进入队列的先后顺序展开。
	RemoveInvalidInteractables();
	CachedEntranceOptions.Reset();
	auto* Player = GetPlayerCharacter();
	const auto* Companion = Player ? Player->GetCompanionComponent() : nullptr;
	// 驾驶时胶囊可停用，退出入口直接由角色的驾驶状态提供。
	if (auto* Seat = Companion ? Companion->GetDriverSeat() : nullptr; IsValid(Seat))
	{
		auto& Exit = CachedEntranceOptions.AddDefaulted_GetRef();
		Exit.DriverSeat = Seat;
		Exit.InteractionType = ELxInteractionActionType::InteractionExit;
		Exit.PromptText = Seat->bAnimal ? NSLOCTEXT("LxDriving", "Dismount", "结束骑乘")
			: NSLOCTEXT("LxDriving", "LeaveVehicle", "下车");
		OnEntranceOptionsUpdated.Broadcast(CachedEntranceOptions);
		return;
	}
	if (Player && Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsResting())
	{
		OnEntranceOptionsUpdated.Broadcast(CachedEntranceOptions);
		return;
	}

	for (const auto& Seat : DriverSeats)
	{
		if (!Companion || !Seat.IsValid()) continue;
		auto& Entry = CachedEntranceOptions.AddDefaulted_GetRef();
		Entry.DriverSeat = Seat.Get();
		Entry.InteractionType = ELxInteractionActionType::Entrance;
		Entry.PromptText = Seat->bAnimal ? NSLOCTEXT("LxDriving", "Ride", "骑乘")
			: NSLOCTEXT("LxDriving", "Drive", "驾驶");
	}

	for (ULxInteractableComponent* InteractableComponent : InteractableQueue)
	{
		if (!InteractableComponent)
		{
			continue;
		}

		bool bAddedCrafting = false;
		for (ULxInteractionNode* RootNode : InteractableComponent->GetRootInteractionNodes())
		{
			if (RootNode && RootNode->IsNodeInteractable(this)
				&& ShouldShowInEntranceOptions(RootNode) && ValidateInteractionNodePlacement(RootNode))
			{
				AddGroupedOption(CachedEntranceOptions, BuildOption(InteractableComponent, RootNode), this, bAddedCrafting);
			}
		}
	}

	// 保留商店、任务、驾驶等原有入口的优先顺序。
	for (const auto& Candidate : PartyCandidates)
		if (Companion && Candidate.IsValid())
			AddPartyOptions(CachedEntranceOptions, *Companion, Candidate.Get(), PartyCandidates.Num() > 1);

	OnEntranceOptionsUpdated.Broadcast(CachedEntranceOptions);
}

void ULxPlayerInteractionModule::RefreshCurrentInteractionOptions()
{
	CachedCurrentOptions.Reset();

	if (!CurrentInteractionNode)
	{
		OnCurrentInteractionOptionsUpdated.Broadcast(CachedCurrentOptions);
		return;
	}

	if (CurrentInteractionNode->GetParentNode())
	{
		// 多级交互中额外提供一个返回上级选项。
		CachedCurrentOptions.Add(BuildOption(CurrentInteractableComponent, CurrentInteractionNode->GetParentNode(), true));
	}

	bool bAddedCrafting = false;
	for (ULxInteractionNode* ChildNode : CurrentInteractionNode->GetChildNodes())
	{
		if (!ChildNode || !ChildNode->IsNodeInteractable(this))
		{
			continue;
		}

		if (!ValidateInteractionNodePlacement(ChildNode))
		{
			CachedCurrentOptions.Reset();
			OnCurrentInteractionOptionsUpdated.Broadcast(CachedCurrentOptions);
			return;
		}

		AddGroupedOption(CachedCurrentOptions, BuildOption(CurrentInteractableComponent, ChildNode), this, bAddedCrafting);
	}

	// 委托发布人优先显示交付和接取，同级业务仍按原顺序排列，告别放在最后。
	const auto IsCommission = [](const FLxInteractionOption& Item)
	{
		const auto* Q = Item.InteractionNode ? Cast<ULxQuestInteractionComponent>(Item.InteractionNode->GetInteractionFeature()) : nullptr;
		return Q && Q->GetQuestInteractionConfig().bKeepQuestList;
	};
	if (CachedCurrentOptions.ContainsByPredicate(IsCommission))
	{
		const auto Priority = [&](const FLxInteractionOption& Item)
		{
			if (Item.bIsBackOption) return 0;
			if (IsCommission(Item)) return Item.QuestHint == ELxQuestHint::ReadyToSubmit ? 1 : 2;
			return Item.InteractionType == ELxInteractionActionType::InteractionExit ? 4 : 3;
		};
		CachedCurrentOptions.StableSort([&](const auto& A, const auto& B) { return Priority(A) < Priority(B); });
	}

	OnCurrentInteractionOptionsUpdated.Broadcast(CachedCurrentOptions);
}

TArray<ULxItemTransferInteractionComponent*> ULxPlayerInteractionModule::GetCraftingRecipes()
{
	TArray<ULxItemTransferInteractionComponent*> Recipes;
	if (IsValid(CurrentInteractableComponent))
	{
		for (auto* Feature : CurrentInteractableComponent->GetInteractionFeatures())
		{
			auto* Recipe = Cast<ULxItemTransferInteractionComponent>(Feature);
			if (Recipe && Recipe->IsRecipeAvailable(this)) Recipes.Add(Recipe);
		}
	}
	return Recipes;
}

void ULxPlayerInteractionModule::SelectEntranceOptionByIndex(int32 OptionIndex)
{
	if (!CanSelectEntranceOption() || !CachedEntranceOptions.IsValidIndex(OptionIndex))
	{
		return;
	}

	ActivateInteractionOption(CachedEntranceOptions[OptionIndex]);
}

void ULxPlayerInteractionModule::SelectInteractionOption(const FLxInteractionOption& Option)
{
	ActivateInteractionOption(Option);
}

bool ULxPlayerInteractionModule::ActivateInteractionOption(const FLxInteractionOption& InOption)
{
    return ActivateOptionInternal(InOption, false);
}

bool ULxPlayerInteractionModule::ActivateOptionInternal(const FLxInteractionOption& InOption, bool bDeliveryConfirmed)
{
    if (DeliveryDialog) return false;
	// 功能执行和界面回调会重建选项缓存，先复制参数以免缓存元素的引用失效。
	FLxInteractionOption Option = InOption;
	auto* Rider = GetPlayerCharacter();
	auto* Companion = Rider ? Rider->GetCompanionComponent() : nullptr;
	if (Option.DriverSeat)
	{
		// 保留入口和出口语义，延迟到达的旧选项不能反向操作或退出另一驾驶位。
		if (!Companion || !CanSelectEntranceOption() || !IsValid(Option.DriverSeat)) return false;
		if (Option.InteractionType == ELxInteractionActionType::InteractionExit)
			return Companion->GetDriverSeat() == Option.DriverSeat && Companion->RequestDismount();
		return Option.InteractionType == ELxInteractionActionType::Entrance && !Companion->GetDriverSeat()
			&& DriverSeats.Contains(Option.DriverSeat.Get()) && Option.DriverSeat->CanDrive(Rider)
			&& Companion->RequestDrive(Option.DriverSeat);
	}
	if (Companion && Companion->GetDriverSeat()) return false;
	if (auto* Candidate = Option.PartyCharacter.Get())
		// 只接受当前开放的伙伴交互，旧的选择或解除提示不能占用拾取键。
		return (Option.PartyAction == ELxPartyInteraction::Recruit || Option.PartyAction == ELxPartyInteraction::Leave)
			&& Companion && CanSelectEntranceOption() && PartyCandidates.Contains(Candidate)
			&& Companion->CanInteractWith(Candidate) && Companion->RequestPartyAction(Candidate, Option.PartyAction);
	// 缓存选项可能来自已经替换的资产，普通节点与返回选项也必须校验所属树和范围。
	if (!Option.IsValid() || !IsValid(Option.SourceInteractionComponent)
		|| !IsValid(Option.InteractionNode)
		|| !IsInteractableComponentInRange(Option.SourceInteractionComponent)
		|| !Option.SourceInteractionComponent->OwnsInteractionNode(Option.InteractionNode))
	{
		RefreshEntranceOptions();
		return false;
	}

	if (Option.bIsBackOption)
	{
		if (CurrentInteractableComponent != Option.SourceInteractionComponent
			|| !CurrentInteractionNode || CurrentInteractionNode->GetParentNode() != Option.InteractionNode)
		{
			return false;
		}
		BackToParentInteractionNode();
		return true;
	}

	// 缓存根选项和蓝图直接调用也不能打断当前交互；返回父节点走独立导航路径。
	if (!Option.InteractionNode->GetParentNode() && !CanSelectEntranceOption())
	{
		return false;
	}

	const auto* Quest = Cast<ULxQuestInteractionComponent>(Option.InteractionNode->GetInteractionFeature());
	const ELxQuestHint CurrentHint = Quest ? Quest->GetQuestHint(this) : ELxQuestHint::None;
	if (Quest && Option.QuestHint != ELxQuestHint::None && Option.QuestHint != CurrentHint)
	{
		HandleInteractionRequirementChanged();
		return false;
	}

	if (!Option.InteractionNode->IsNodeInteractable(this))
	{
		RefreshEntranceOptions();
		return false;
	}

	if (!ValidateInteractionNodePlacement(Option.InteractionNode))
	{
		CancelInteraction();
		return false;
	}

    if (Quest && CurrentHint == ELxQuestHint::ReadyToSubmit && !bDeliveryConfirmed)
    {
        const FText Message = Quest->GetDeliveryConfirmation();
        if (!Message.IsEmpty()) return RequestDeliveryConfirmation(Option, Message);
    }

	// 农田入口沿用普通对话导航，操作子项通过玩家持有的控制器发往服务端。
	if (auto* Bed = Cast<ALxGardenBed>(Option.SourceInteractionComponent->GetOwner());
		Bed && Option.InteractionNode->GetInteractionActionType() != ELxInteractionActionType::InteractionExit)
	{
		const bool bAction = Bed->IsDirectEntry() || Option.InteractionNode->GetParentNode() != nullptr;
		if (!Bed->SelectGardenNode(GetPlayerCharacter(), Option.InteractionNode)) return false;
		if (bAction)
		{
			OnInteractionOptionExecuted.Broadcast(Option);
			if (!Bed->IsDirectEntry()) CancelInteraction();
			RefreshEntranceOptions();
			return true;
		}
	}

	if (Option.InteractionNode->GetInteractionActionType() == ELxInteractionActionType::Rest)
	{
		auto* Player = GetPlayerCharacter();
		auto* Seat = Cast<ALxRestSeat>(Option.SourceInteractionComponent->GetOwner());
		if (!Player || !Seat) return false;
		Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->RequestRest(Seat, Option.InteractionNode->GetRuntimeNodeIndex(),
			Option.SourceInteractionComponent->GetInteractionTreeRevision());
		OnInteractionOptionExecuted.Broadcast(Option);
		return true;
	}

	// 重新识别并校验配方入口，兼容蓝图直接传入原始节点。
	bool bAvailable = false;
	const bool bRecipeBranch = IsRecipeBranch(Option.InteractionNode, this, bAvailable);
	if ((Option.bOpensItemCrafting && !bRecipeBranch) || (bRecipeBranch && !bAvailable)) return false;
	if (bRecipeBranch)
	{
		Option.bOpensItemCrafting = true;
		Option.InteractionType = ELxInteractionActionType::FunctionPage;
	}

	if (CurrentInteractableComponent && CurrentInteractableComponent != Option.SourceInteractionComponent)
	{
		UpdateNpcConversationFacing(CurrentInteractableComponent, nullptr);
	}
	CurrentInteractableComponent = Option.SourceInteractionComponent;
	CurrentInteractionNode = Option.InteractionNode;

	const ELxInteractionActionType ActivatedType = bRecipeBranch
		? ELxInteractionActionType::FunctionPage : CurrentInteractionNode->GetInteractionActionType();
	// 回调可同步替换资产或取消交互，后续流程只允许继续处理原选项所属的有效实例。
	const auto IsActivatedOptionCurrent = [this, &Option]()
	{
		return CurrentInteractableComponent == Option.SourceInteractionComponent
			&& CurrentInteractionNode == Option.InteractionNode
			&& IsValid(Option.SourceInteractionComponent) && IsValid(Option.InteractionNode)
			&& Option.SourceInteractionComponent->OwnsInteractionNode(Option.InteractionNode);
	};

	if (ActivatedType == ELxInteractionActionType::InteractionExit)
	{
		OnInteractionOptionExecuted.Broadcast(Option);
		CancelInteraction();
		RefreshEntranceOptions();
		return true;
	}

	for (ULxInteractionNode* ChildNode : CurrentInteractionNode->GetChildNodes())
	{
		if (ChildNode && !ValidateInteractionNodePlacement(ChildNode))
		{
			CancelInteraction();
			return false;
		}
	}

	UpdateNpcConversationFacing(CurrentInteractableComponent, CurrentInteractionNode);

	if (!bRecipeBranch && !CurrentInteractionNode->IsFunctionNode())
	{
		if (CurrentInteractionNode->ShouldCloseInteractionDialogue())
		{
			OnInteractionOptionExecuted.Broadcast(Option);
			if (!IsActivatedOptionCurrent()) return false;
			CancelInteraction();
			RefreshEntranceOptions();
			return true;
		}
		// 普通节点只负责导航：选中后显示其子项，不接触任何具体功能数据。
		InteractionPhase = ELxPlayerInteractionPhase::Navigation;
		RefreshCurrentInteractionOptions();
		if (!IsActivatedOptionCurrent()) return false;
		OnInteractionOptionActivated.Broadcast(Option, ActivatedType);
		return true;
	}

	// 委托列表上的叶节点保留父菜单，领取、提交和查看指引不用反复退出。
	if (Quest && Quest->GetQuestInteractionConfig().bKeepQuestList
		&& CurrentInteractionNode->GetParentNode() && CurrentInteractionNode->GetChildNodes().IsEmpty())
	{
		bool bUnused = false;
		const bool bHelp = CurrentHint == ELxQuestHint::InProgress;
		const bool bSuccess = bHelp || CurrentInteractableComponent->ExecuteInteractionNode(CurrentInteractionNode, this, bUnused);
		if (!IsActivatedOptionCurrent()) return false;
		if (bSuccess && !bHelp) OnInteractionOptionExecuted.Broadcast(Option);
		if (!IsActivatedOptionCurrent()) return false;
		auto* Parent = CurrentInteractionNode->GetParentNode();
		CurrentInteractionNode = Parent;
		InteractionPhase = ELxPlayerInteractionPhase::Navigation;
		RefreshCurrentInteractionOptions();
		if (CurrentInteractionNode != Parent || CurrentInteractableComponent != Option.SourceInteractionComponent) return false;
		Option.QuestHint = bSuccess ? CurrentHint : ELxQuestHint::None;
		OnInteractionOptionActivated.Broadcast(Option, ActivatedType);
		return bSuccess;
	}

	// 帮助对话只是查看指引，跳过执行事件、网络请求及关闭策略。
	if (CurrentHint == ELxQuestHint::InProgress)
	{
		FLxInteractionOption HelpOption = Option;
		HelpOption.QuestHint = CurrentHint;
		InteractionPhase = ELxPlayerInteractionPhase::Navigation;
		RefreshCurrentInteractionOptions();
		if (!IsActivatedOptionCurrent()) return false;
		OnInteractionOptionActivated.Broadcast(HelpOption, ActivatedType);
		return true;
	}

	bool bShouldOpenFunctionUI = false;
	if (bRecipeBranch)
	{
		// 服务页只属于本次本地会话，不修改或复制原交互树的配方节点。
		auto* Page = NewObject<ULxFunctionPageInteractionComponent>(this);
		FLxFunctionPageInteractionConfig Config;
		Config.FunctionPageID = ELxFunctionPageID::ItemCrafting;
		Page->ApplyConfig(Config);
		Page->InitializeInteractionFeature(CurrentInteractableComponent, CurrentInteractionNode, CurrentInteractionNode->GetRuntimeNodeIndex());
		if (!Page->ExecuteInteraction(this))
		{
			if (IsActivatedOptionCurrent()) BackToParentInteractionNode();
			return false;
		}
		bShouldOpenFunctionUI = true;
	}
	else if (!CurrentInteractableComponent->ExecuteInteractionNode(CurrentInteractionNode, this, bShouldOpenFunctionUI))
	{
		if (InteractionPhase == ELxPlayerInteractionPhase::None && IsActivatedOptionCurrent()) CancelInteraction();
		return false;
	}
	if (bShouldOpenFunctionUI)
	{
		if (!IsActivatedOptionCurrent()) return false;
		// 发起方只分发界面路由事件，功能数据由交互提供组件与功能模块管理。
		InteractionPhase = ELxPlayerInteractionPhase::Function;
		if (bRecipeBranch || CurrentInteractionNode->ShouldCloseInteractionDialogue())
		{
			CachedCurrentOptions.Reset();
			OnCurrentInteractionOptionsUpdated.Broadcast(CachedCurrentOptions);
		}
		else
		{
			RefreshCurrentInteractionOptions();
		}
		if (!IsActivatedOptionCurrent()) return false;
		OnInteractionOptionActivated.Broadcast(Option, ActivatedType);
		return true;
	}

	if (!IsActivatedOptionCurrent()) return false;
	OnInteractionOptionExecuted.Broadcast(Option);
	if (!IsActivatedOptionCurrent()) return false;
	if (CurrentInteractionNode->ShouldCloseInteractionDialogue())
	{
		CancelInteraction();
		RefreshEntranceOptions();
	}
	else
	{
		// 即时功能完成后进入子项导航，任务状态变化不会强制关闭对话。
		InteractionPhase = ELxPlayerInteractionPhase::Navigation;
		RefreshCurrentInteractionOptions();
		if (!IsActivatedOptionCurrent()) return false;
		OnInteractionOptionActivated.Broadcast(Option, ActivatedType);
	}
	return true;
}

void ULxPlayerInteractionModule::BackToParentInteractionNode()
{
	if (!CurrentInteractionNode)
	{
		CancelInteraction();
		return;
	}

	ULxInteractionNode* ParentNode = CurrentInteractionNode->GetParentNode();
	if (!ParentNode)
	{
		CancelInteraction();
		return;
	}

	// 返回只恢复父节点的子项，不重复执行父任务或触发父节点的关闭策略。
	if (!IsValid(CurrentInteractableComponent)
		|| !IsInteractableComponentInRange(CurrentInteractableComponent)
		|| !CurrentInteractableComponent->OwnsInteractionNode(ParentNode))
	{
		CancelInteraction();
		return;
	}
	CurrentInteractionNode = ParentNode;
	InteractionPhase = ELxPlayerInteractionPhase::Navigation;
	const FLxInteractionOption ParentOption = BuildOption(CurrentInteractableComponent, ParentNode);
	RefreshCurrentInteractionOptions();
	if (CurrentInteractionNode == ParentNode && CurrentInteractableComponent == ParentOption.SourceInteractionComponent)
	{
		OnInteractionOptionActivated.Broadcast(ParentOption, ParentNode->GetInteractionActionType());
	}
}

void ULxPlayerInteractionModule::UpdateNpcConversationFacing(ULxInteractableComponent* Interaction, const ULxInteractionNode* Node) const
{
	ALxBaseCharacter* Player = GetPlayerCharacter();
	ALxBaseCharacter* Npc = IsValid(Interaction) ? Cast<ALxBaseCharacter>(Interaction->GetOwner()) : nullptr;
	if (!Player || !IsValid(Npc) || Npc->IsPlayerControlled()) return;

	if (Node) Interaction->BeginNpcFacing(Player);
	else Interaction->EndNpcFacing(Player);

	if (!Player->HasAuthority())
	{
		if (ALxPlayerController* Controller = Cast<ALxPlayerController>(Player->GetController()))
		{
			Controller->ServerUpdateNpcConversation(Npc, Node ? Node->GetRuntimeNodeIndex() : INDEX_NONE,
				Interaction->GetInteractionTreeRevision());
		}
	}
}

void ULxPlayerInteractionModule::CancelInteraction()
{
	DismissDeliveryConfirmation();
	UpdateNpcConversationFacing(CurrentInteractableComponent, nullptr);
	InteractionPhase = ELxPlayerInteractionPhase::None;
	CurrentInteractableComponent = nullptr;
	CurrentInteractionNode = nullptr;
	CachedCurrentOptions.Reset();
	OnCurrentInteractionOptionsUpdated.Broadcast(CachedCurrentOptions);
	OnInteractionCancelled.Broadcast();
}

bool ULxPlayerInteractionModule::RequestDeliveryConfirmation(const FLxInteractionOption& Option, const FText& Message)
{
	auto* Character = GetPlayerCharacter();
	auto* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	auto* Local = Controller ? ULxLocalPlayerSubsystem::GetFromLocalPlayer(Controller->GetLocalPlayer()) : nullptr;
	auto* Manager = Local ? Local->GetUIManager() : nullptr;
	DeliveryDialog = Manager ? Manager->CreateQuestDialog() : nullptr;
	if (!DeliveryDialog) return false;
	PendingDelivery = Option;
	PendingDelivery.QuestHint = ELxQuestHint::ReadyToSubmit;
	DeliveryOrigin = CurrentInteractionNode;
	DeliveryRevision = Option.SourceInteractionComponent->GetInteractionTreeRevision();
	DeliveryDialog->OnResponse.AddUniqueDynamic(this, &ThisClass::OnDeliveryResponse);
	DeliveryDialog->OpenDialog(INVTEXT("确认交付道具"), Message, INVTEXT("消耗并提交"));
	return true;
}

void ULxPlayerInteractionModule::OnDeliveryResponse(bool bConfirmed)
{
	const FLxInteractionOption Option = PendingDelivery;
	const bool bCurrent = CurrentInteractionNode == DeliveryOrigin.Get() && IsValid(Option.SourceInteractionComponent)
		&& Option.SourceInteractionComponent->GetInteractionTreeRevision() == DeliveryRevision;
	DismissDeliveryConfirmation();
	if (bConfirmed && bCurrent) ActivateOptionInternal(Option, true);
}

void ULxPlayerInteractionModule::DismissDeliveryConfirmation()
{
	if (!DeliveryDialog) return;
	auto* Dialog = DeliveryDialog.Get();
	DeliveryDialog = nullptr;
	PendingDelivery = {};
	DeliveryOrigin.Reset();
	DeliveryRevision = INDEX_NONE;
	Dialog->OnResponse.RemoveDynamic(this, &ThisClass::OnDeliveryResponse);
	if (auto* Manager = Dialog->GetOwningUIManager()) Manager->UnmountRoleWindow(Dialog);
}

FLxInteractionOption ULxPlayerInteractionModule::BuildOption(ULxInteractableComponent* SourceComponent, ULxInteractionNode* Node, bool bIsBackOption) const
{
	FLxInteractionOption Option;
	Option.SourceInteractionComponent = SourceComponent;
	Option.InteractionNode = Node;
	Option.bIsBackOption = bIsBackOption;

	if (Node)
	{
		Option.PromptText = Node->GetPromptText();
        if (auto* Bed = SourceComponent ? Cast<ALxGardenBed>(SourceComponent->GetOwner()) : nullptr;
            Bed && !Node->GetParentNode() && Bed->IsDirectEntry())
            Option.PromptText = Bed->DirectPrompt(GetPlayerCharacter());
		Option.InteractionIcon = Node->GetInteractionIcon();
		Option.InteractionType = Node->GetInteractionActionType();
		if (const auto* Quest = Cast<ULxQuestInteractionComponent>(Node->GetInteractionFeature()))
		{
			Option.QuestHint = Quest->GetQuestHint(this);
			if (Quest->GetQuestInteractionConfig().bKeepQuestList)
			{
				const FText Verb = Option.QuestHint == ELxQuestHint::ReadyToSubmit ? NSLOCTEXT("Coast", "Submit", "提交")
					: Option.QuestHint == ELxQuestHint::InProgress ? NSLOCTEXT("Coast", "Help", "指引") : NSLOCTEXT("Coast", "Accept", "接取");
				Option.PromptText = FText::Format(NSLOCTEXT("Coast", "Action", "{0} · {1}"), Verb, Option.PromptText);
			}
		}
		if (!bIsBackOption)
		{
			Option.Emphasis = Node->GetEmphasis() == ELxInteractionEmphasis::Automatic
				? GetDefaultEmphasis(Option.InteractionType) : Node->GetEmphasis();
			if (Option.Emphasis != ELxInteractionEmphasis::None)
			{
				Option.EmphasisText = Node->GetEmphasisText();
				if (Option.EmphasisText.IsEmpty())
					if (const auto* Transfer = Cast<ULxItemTransferInteractionComponent>(Node->GetInteractionFeature()))
						Option.EmphasisText = MakeTransferSummary(*Transfer);
			}
		}
	}

	return Option;
}

bool ULxPlayerInteractionModule::ShouldShowInEntranceOptions(const ULxInteractionNode* Node) const
{
	// 交互树中的任何根节点都可以直接作为范围入口，包括直接执行的功能节点。
	return Node && !Node->GetParentNode();
}

bool ULxPlayerInteractionModule::ValidateInteractionNodePlacement(const ULxInteractionNode* Node) const
{
	if (!Node)
	{
		return false;
	}

	if (Node->GetInteractionActionType() == ELxInteractionActionType::Entrance && Node->GetParentNode())
	{
		UE_LOG(LogTemp, Error, TEXT("交互入口节点只能作为交互树根节点，不能作为子节点被激活。"));
		return false;
	}

	return true;
}

void ULxPlayerInteractionModule::BindInteractableComponent(ULxInteractableComponent* InInteractableComponent)
{
	if (InInteractableComponent)
	{
		InInteractableComponent->OnInteractableOptionsChanged.RemoveAll(this);
		InInteractableComponent->OnInteractableOptionsChanged.AddUObject(this, &ULxPlayerInteractionModule::HandleInteractableOptionsChanged);
	}
}

void ULxPlayerInteractionModule::UnbindInteractableComponent(ULxInteractableComponent* InInteractableComponent)
{
	if (InInteractableComponent)
	{
		InInteractableComponent->OnInteractableOptionsChanged.RemoveAll(this);
	}
}

void ULxPlayerInteractionModule::RemoveInvalidInteractables()
{
	for (int32 Index = InteractableQueue.Num() - 1; Index >= 0; --Index)
	{
		ULxInteractableComponent* InteractableComponent = InteractableQueue[Index];
		if (!IsValid(InteractableComponent))
		{
			UnbindInteractableComponent(InteractableComponent);
			InteractableQueue.RemoveAt(Index);
		}
	}
}

void ULxPlayerInteractionModule::HandleInteractableOptionsChanged()
{
	// 资产切换或卸载后，旧运行时节点不能继续持有对话和功能窗口。
	if (CurrentInteractableComponent && (!IsValid(CurrentInteractableComponent)
		|| !IsValid(CurrentInteractionNode)
		|| !CurrentInteractableComponent->OwnsInteractionNode(CurrentInteractionNode)))
	{
		CancelInteraction();
	}
	RefreshEntranceOptions();
	RefreshCurrentInteractionOptions();
}

void ULxPlayerInteractionModule::HandleInteractionRequirementChanged()
{
	RefreshEntranceOptions();
	if (CurrentInteractionNode)
	{
		RefreshCurrentInteractionOptions();
	}
}
