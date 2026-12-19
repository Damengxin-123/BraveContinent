#include "LxInteractableComponent.h"
#include "LxSource/World/InteractionObjects/LxBuildingLeafInteraction.h"
#include "LxSource/World/InteractionObjects/LxPlayerBuilding.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxInteractionSaveComponent.h"

#include "Engine/ActorChannel.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "Components/ShapeComponent.h"
#include "Components/BoxComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Actor.h"
#include "LxARPG/LxSource/Model/Interaction/Interface/LxInteractionReceiverInterface.h"
#include "LxFunctionPageInteractionComponent.h"
#include "LxInteractionActionComponentBase.h"
#include "LxInteractionNode.h"
#include "LxItemTransferInteractionComponent.h"
#include "LxQuestInteractionComponent.h"
#include "LxARPG/LxSource/UI/WorldSpace/LxNpcQuestMarkerComponent.h"
#include "TimerManager.h"
#include "LxProfessionLearningInteractionComponent.h"
#include "LxTradeContainerInteractionComponent.h"
#include "LxTreasureChestInteractionComponent.h"
#include "LxTriggerMechanismInteractionComponent.h"
#include "LxWarehouseInteractionComponent.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** NPC 与玩家中心之间允许交互的最大水平距离，单位为米。 */
	constexpr float NpcInteractionRadiusMeters = 1.00f;

	/** 查找使用角色交互范围的非玩家角色。 */
	const ALxBaseCharacter* GetInteractionNpc(const AActor* Owner)
	{
		const auto* Character = Cast<ALxBaseCharacter>(Owner);
		return Character && !Character->IsA<ALxPlayerCharacter>() ? Character : nullptr;
	}
}

ULxInteractableComponent::ULxInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void ULxInteractableComponent::BaseComponentInitialize()
{
	Super::BaseComponentInitialize();
	InitializeInteractionFeatures();
}

void ULxInteractableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* OwnerActor = GetOwner(); OwnerActor && OwnerActor->HasAuthority())
	{
		OwnerActor->SetReplicates(true);
	}
	InitializeInteractionFeatures();
	BindInteractionRangeColliders();
	RefreshAssetInteractionRange();
	RefreshAutomaticInteractionRange();
	InitializeInteractionSaveComponent();
	if (GetNetMode() != NM_DedicatedServer)
	{
		// 等角色父类初始化公共名称组件后再创建任务符号。
		GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::RefreshQuestPresentation);
	}
}

void ULxInteractableComponent::RefreshQuestPresentation()
{
	if (!HasBegunPlay() || GetNetMode() == NM_DedicatedServer || !GetOwner()
		|| !GetOwner()->HasActorBegunPlay() || !GetOwner()->GetRootComponent()) return;
	if (QuestMarker)
	{
		QuestMarker->RefreshHint();
		return;
	}

	const bool bHasQuest = InteractionFeatures.ContainsByPredicate([](const ULxInteractionActionComponentBase* Feature)
	{
		return Cast<ULxQuestInteractionComponent>(Feature) != nullptr;
	});
	if (!bHasQuest) return;

	const ALxBaseCharacter* Character = Cast<ALxBaseCharacter>(GetOwner());
	UWidgetComponent* Nameplate = Character ? Character->GetNpcNameplate() : nullptr;

	const FName MarkerName = MakeUniqueObjectName(GetOwner(), ULxNpcQuestMarkerComponent::StaticClass(), TEXT("任务提示"));
	QuestMarker = NewObject<ULxNpcQuestMarkerComponent>(GetOwner(), MarkerName, RF_Transient);
	QuestMarker->SetupAttachment(GetOwner()->GetRootComponent());
	QuestMarker->SetPresentationSource(this, Nameplate);
	QuestMarker->RegisterComponent();
}

void ULxInteractableComponent::InitializeInteractionSaveComponent()
{
	AActor* OwnerActor = GetOwner();
	if (!HasBegunPlay() || !OwnerActor || !OwnerActor->HasAuthority()
		|| !GetWorld() || !GetWorld()->IsGameWorld()) return;
	bool bHasPersistentFeature = false;
	for (ULxInteractionActionComponentBase* Feature : InteractionFeatures)
	{
		if (!Feature) continue;
		const ELxInteractionActionType Type = Feature->GetInteractionActionType();
		if (Type == ELxInteractionActionType::TriggerMechanism || Type == ELxInteractionActionType::TreasureChest
			|| Type == ELxInteractionActionType::TradeContainer || Type == ELxInteractionActionType::Warehouse)
		{
			bHasPersistentFeature = true;
			break;
		}
	}
	if (!bHasPersistentFeature) return;
	if (!IsValid(InteractionSaveComponent))
	{
		InteractionSaveComponent = NewObject<ULxInteractionSaveComponent>(OwnerActor,
			MakeUniqueObjectName(OwnerActor, ULxInteractionSaveComponent::StaticClass(), TEXT("交互存档")));
		InteractionSaveComponent->SetInteractableComponent(this);
		OwnerActor->AddInstanceComponent(InteractionSaveComponent);
		InteractionSaveComponent->RegisterComponent();
	}
	InteractionSaveComponent->InitializeSaveComponent();
}

void ULxInteractableComponent::CacheAndDetachInteractionSaveComponent()
{
	if (!IsValid(InteractionSaveComponent)) return;
	InteractionSaveComponent->CacheSaveData();
	InteractionSaveComponent->DetachFromSaveManager();
}

void ULxInteractableComponent::RefreshAssetInteractionRange()
{
	if (!HasBegunPlay()) return;
	if ((!LoadedInteractionTreeAsset || !bCreateAssetInteractionRange) && AssetInteractionRange)
	{
		TArray<UPrimitiveComponent*> Remaining;
		for (UPrimitiveComponent* Collider : InteractionRangeColliders)
			if (Collider && Collider != AssetInteractionRange) Remaining.Add(Collider);
		SetInteractionRangeColliders(Remaining);
		AssetInteractionRange->DestroyComponent();
		AssetInteractionRange = nullptr;
	}
	if (LoadedInteractionTreeAsset && bCreateAssetInteractionRange && InteractionRangeColliders.IsEmpty() && GetOwner())
	{
		// 手动解除绑定后重载资产时复用原球体，避免遗留无法清理的碰撞组件。
		if (!IsValid(AssetInteractionRange))
		{
			AssetInteractionRange = NewObject<USphereComponent>(GetOwner(),
				MakeUniqueObjectName(GetOwner(), USphereComponent::StaticClass(), TEXT("交互范围")));
			AssetInteractionRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			AssetInteractionRange->SetCollisionResponseToAllChannels(ECR_Ignore);
			AssetInteractionRange->SetCollisionObjectType(ECC_WorldDynamic);
			if (!bPlayerDrivenRangeDetection) AssetInteractionRange->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
			AssetInteractionRange->SetGenerateOverlapEvents(!bPlayerDrivenRangeDetection);
			AssetInteractionRange->SetCanEverAffectNavigation(false);
			AssetInteractionRange->SetHiddenInGame(true);
			const auto* Panel = Cast<ULxBuildingLeafInteraction>(this);
			USceneComponent* Anchor = Panel ? Panel->GetFrame() : GetOwner()->GetRootComponent();
			if (Anchor) AssetInteractionRange->SetupAttachment(Anchor);
			else if (Panel) return;
			else GetOwner()->SetRootComponent(AssetInteractionRange);
			AssetInteractionRange->RegisterComponent();
		}
		AssetInteractionRange->SetSphereRadius(FMath::Max(1.0f, AssetInteractionRangeRadius));
		SetInteractionRangeColliders({AssetInteractionRange});
	}
	RefreshAutomaticInteractionRange();
}

void ULxInteractableComponent::BeginNpcFacing(AActor* Player)
{
	ALxBaseCharacter* Npc = Cast<ALxBaseCharacter>(GetOwner());
	if (!Npc || Npc->IsPlayerControlled() || !IsValid(Player) || Player == Npc || !GetWorld()) return;

	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (NpcConversationPlayers.IsEmpty() && !Timers.IsTimerActive(NpcFacingRestoreTimer))
	{
		NpcDefaultYaw = Npc->GetActorRotation().Yaw;
	}
	Timers.ClearTimer(NpcFacingRestoreTimer);
	const bool bNewParticipant = NpcConversationPlayers.Remove(Player) == 0;
	NpcConversationPlayers.Add(Player);
	Player->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleNpcConversationPlayerDestroyed);
	if (const auto* AICharacter = Cast<ALxAICharacter>(Npc); AICharacter && AICharacter->UsesNpcBehaviorTree())
	{
		if (auto* Controller = Cast<ALxAIController>(Npc->GetController()); Controller && bNewParticipant)
			Controller->NotifyNpcInteraction(Player);
		return;
	}

	const FVector Direction = Player->GetActorLocation() - Npc->GetActorLocation();
	if (Direction.SizeSquared2D() > UE_KINDA_SMALL_NUMBER) ApplyNpcFacingYaw(Direction.Rotation().Yaw);
}

void ULxInteractableComponent::EndNpcFacing(AActor* Player)
{
	if (!Player || NpcConversationPlayers.Remove(Player) == 0) return;
	Player->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleNpcConversationPlayerDestroyed);
	NpcConversationPlayers.RemoveAll([](const TWeakObjectPtr<AActor>& Participant) { return !Participant.IsValid(); });
	if (!GetWorld() || !IsValid(GetOwner())) return;
	if (const auto* AICharacter = Cast<ALxAICharacter>(GetOwner()); AICharacter && AICharacter->UsesNpcBehaviorTree()) return;

	if (NpcConversationPlayers.IsEmpty())
	{
		GetWorld()->GetTimerManager().SetTimer(NpcFacingRestoreTimer, this, &ThisClass::RestoreNpcFacing, 10.00f, false);
	}
	else
	{
		const FVector Direction = NpcConversationPlayers.Last()->GetActorLocation() - GetOwner()->GetActorLocation();
		if (Direction.SizeSquared2D() > UE_KINDA_SMALL_NUMBER) ApplyNpcFacingYaw(Direction.Rotation().Yaw);
	}
}

AActor* ULxInteractableComponent::GetNpcConversationTarget() const
{
	for (int32 Index = NpcConversationPlayers.Num() - 1; Index >= 0; --Index)
		if (AActor* Participant = NpcConversationPlayers[Index].Get()) return Participant;
	return nullptr;
}

void ULxInteractableComponent::ApplyNpcFacingYaw(double Yaw)
{
	if (ACharacter* Npc = Cast<ACharacter>(GetOwner()))
	{
		FRotator Facing = Npc->GetActorRotation();
		Facing.Yaw = Yaw;
		if (AController* Controller = Npc->GetController())
		{
			FRotator ControlFacing = Controller->GetControlRotation();
			ControlFacing.Yaw = Yaw;
			Controller->SetControlRotation(ControlFacing);
		}
		Npc->SetActorRotation(Facing);
		if (Npc->HasAuthority()) Npc->ForceNetUpdate();
	}
}

void ULxInteractableComponent::RestoreNpcFacing()
{
	ApplyNpcFacingYaw(NpcDefaultYaw);
}

void ULxInteractableComponent::HandleNpcConversationPlayerDestroyed(AActor* Player)
{
	EndNpcFacing(Player);
}

void ULxInteractableComponent::ClearNpcConversations()
{
	for (const TWeakObjectPtr<AActor>& Player : NpcConversationPlayers)
	{
		if (Player.IsValid()) Player->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleNpcConversationPlayerDestroyed);
	}
	NpcConversationPlayers.Reset();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(NpcFacingRestoreTimer);
}

void ULxInteractableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearNpcConversations();
	if (QuestMarker)
	{
		QuestMarker->DestroyComponent();
		QuestMarker = nullptr;
	}
	CacheAndDetachInteractionSaveComponent();
	OnInteractableComponentEndPlayNative.Broadcast();
	OnInteractableComponentEndPlayNative.Clear();
	SetInteractionRangeColliders({});
	if (AssetInteractionRange)
	{
		AssetInteractionRange->DestroyComponent();
		AssetInteractionRange = nullptr;
	}
	ShutdownInteractionFeatures();
	RootInteractionNodes.Reset();
	RuntimeNodeIndex.Reset();
	LoadedInteractionTreeAsset = nullptr;
	LoadedInteractionTreeRevision = INDEX_NONE;
	Super::EndPlay(EndPlayReason);
}

void ULxInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxInteractableComponent, InteractionFeatures);
	DOREPLIFETIME(ULxInteractableComponent, FeatureConfig);
	DOREPLIFETIME(ULxInteractableComponent, InteractionTreeAsset);
	DOREPLIFETIME(ULxInteractableComponent, InteractionTreeRevision);
	DOREPLIFETIME(ULxInteractableComponent, InteractionIDTag);
}

bool ULxInteractableComponent::ReplicateSubobjects(UActorChannel* Channel, FOutBunch* Bunch,
	FReplicationFlags* RepFlags)
{
	bool bWroteSomething = Super::ReplicateSubobjects(Channel, Bunch, RepFlags);
	for (ULxInteractionActionComponentBase* InteractionFeature : InteractionFeatures)
	{
		if (InteractionFeature)
		{
			bWroteSomething |= Channel->ReplicateSubobject(InteractionFeature, *Bunch, *RepFlags);
		}
	}
	return bWroteSomething;
}

TArray<ULxInteractionNode*> ULxInteractableComponent::GetRootInteractionNodes() const
{
	TArray<ULxInteractionNode*> Result;
	for (ULxInteractionNode* RootNode : RootInteractionNodes)
	{
		Result.Add(RootNode);
	}
	return Result;
}

void ULxInteractableComponent::InitializeInteractionFeatures()
{
	if (LoadedInteractionTreeAsset == InteractionTreeAsset && LoadedInteractionTreeRevision == InteractionTreeRevision)
	{
		return;
	}
	if (GetOwner() && !GetOwner()->HasAuthority()) RebuildInteractionTree();
	else LoadInteractionTreeAsset();
}

bool ULxInteractableComponent::SetInteractionTreeAsset(ULxInteractionTreeAsset* InAsset)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return false;
	if (InteractionTreeAsset == InAsset && LoadedInteractionTreeAsset == InAsset
		&& LoadedInteractionTreeRevision == InteractionTreeRevision) return true;
	FText Error;
	if (InAsset && !InAsset->ValidateTree(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("无法切换交互树 %s：%s"), *GetNameSafe(InAsset), *Error.ToString());
		return false;
	}
	InteractionTreeAsset = InAsset;
	return LoadInteractionTreeAsset();
}

bool ULxInteractableComponent::LoadInteractionTreeAsset()
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return false;
	++InteractionTreeRevision;
	const bool bResult = RebuildInteractionTree();
	if (GetOwner()) GetOwner()->ForceNetUpdate();
	return bResult;
}

void ULxInteractableComponent::ClearInteractionTree()
{
	if (GetWorld() && (!NpcConversationPlayers.IsEmpty() || GetWorld()->GetTimerManager().IsTimerActive(NpcFacingRestoreTimer)))
	{
		const auto* AICharacter = Cast<ALxAICharacter>(GetOwner());
		if (!AICharacter || !AICharacter->UsesNpcBehaviorTree()) RestoreNpcFacing();
		ClearNpcConversations();
	}
	CacheAndDetachInteractionSaveComponent();
	// 客户端保留已复制的子对象列表，允许资产和子对象以任意顺序到达。
	const bool bAuthority = !GetOwner() || GetOwner()->HasAuthority();
	if (bAuthority) ShutdownInteractionFeatures();
	else
	{
		TSet<ULxInteractionActionComponentBase*> BoundFeatures;
		// 复制数组可能已经切换，仍需从旧节点找到原模块并解除其监听。
		for (const auto& Pair : RuntimeNodeIndex)
		{
			if (Pair.Value)
			{
				if (ULxInteractionActionComponentBase* Feature = Pair.Value->GetInteractionFeature())
					BoundFeatures.Add(Feature);
				Pair.Value->SetInteractionFeature(nullptr);
			}
		}
		for (ULxInteractionActionComponentBase* Feature : InteractionFeatures)
			if (Feature && Feature->GetOwnerInteractionNode()) BoundFeatures.Add(Feature);
		for (ULxInteractionActionComponentBase* Feature : BoundFeatures) Feature->ShutdownInteractionFeature();
	}
	RootInteractionNodes.Reset();
	RuntimeNodeIndex.Reset();
	LoadedInteractionTreeAsset = nullptr;
	LoadedInteractionTreeRevision = INDEX_NONE;
	RefreshInteractionOptions();
}

bool ULxInteractableComponent::RebuildInteractionTree()
{
	ClearInteractionTree();
	LoadedInteractionTreeRevision = InteractionTreeRevision;
	if (!InteractionTreeAsset)
	{
		RefreshAssetInteractionRange();
		return true;
	}
	TArray<ULxInteractionNode*> NewRoots;
	FText Error;
	if (!InteractionTreeAsset->CreateRuntimeTree(this, NewRoots, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("交互树资产 %s 无法加载：%s"), *GetNameSafe(InteractionTreeAsset), *Error.ToString());
		RefreshAssetInteractionRange();
		return false;
	}
	RootInteractionNodes.Reset();
	for (ULxInteractionNode* Root : NewRoots) RootInteractionNodes.Add(Root);
	LoadedInteractionTreeAsset = InteractionTreeAsset;
	InitializeBuiltTreeFeatures();
	InitializeInteractionSaveComponent();
	RefreshAssetInteractionRange();
	RefreshInteractionOptions();
	return true;
}

void ULxInteractableComponent::OnRep_InteractionTree()
{
	if (LoadedInteractionTreeAsset != InteractionTreeAsset || LoadedInteractionTreeRevision != InteractionTreeRevision)
		RebuildInteractionTree();
}

void ULxInteractableComponent::RefreshReplicatedInteractionFeatures()
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		OnRep_InteractionTree();
		BindReplicatedFeaturesToNodes();
		RefreshInteractionOptions();
	}
}

void ULxInteractableComponent::InitializeBuiltTreeFeatures()
{
	const AActor* OwnerActor = GetOwner();
	const bool bCanCreateRuntimeFeatures = OwnerActor == nullptr || OwnerActor->HasAuthority();
	if (bCanCreateRuntimeFeatures)
	{
		ShutdownInteractionFeatures();
	}
	RuntimeNodeIndex.Reset();

	int32 NextRuntimeNodeIndex = 0;
	TSet<ULxInteractionNode*> VisitedNodes;
	for (ULxInteractionNode* RootNode : RootInteractionNodes)
	{
		BuildInteractionFeaturesRecursive(RootNode, nullptr, NextRuntimeNodeIndex, VisitedNodes);
	}

	if (!bCanCreateRuntimeFeatures)
	{
		BindReplicatedFeaturesToNodes();
	}

	if (AActor* MutableOwnerActor = GetOwner(); MutableOwnerActor && MutableOwnerActor->HasAuthority())
	{
		MutableOwnerActor->ForceNetUpdate();
	}
}

TArray<ULxInteractionActionComponentBase*> ULxInteractableComponent::GetInteractionFeatures() const
{
	TArray<ULxInteractionActionComponentBase*> Result;
	for (ULxInteractionActionComponentBase* InteractionFeature : InteractionFeatures)
	{
		if (InteractionFeature && OwnsInteractionNode(InteractionFeature->GetOwnerInteractionNode())
			&& InteractionFeature->GetInteractionTreeRevision() == LoadedInteractionTreeRevision)
			Result.Add(InteractionFeature);
	}
	return Result;
}

ULxInteractionNode* ULxInteractableComponent::FindInteractionNodeByRuntimeIndex(int32 InRuntimeNodeIndex) const
{
	const TObjectPtr<ULxInteractionNode>* FoundNode = RuntimeNodeIndex.Find(InRuntimeNodeIndex);
	return FoundNode ? FoundNode->Get() : nullptr;
}

bool ULxInteractableComponent::OwnsInteractionNode(const ULxInteractionNode* InteractionNode) const
{
	return InteractionNode && RuntimeNodeIndex.FindRef(InteractionNode->GetRuntimeNodeIndex()) == InteractionNode;
}

bool ULxInteractableComponent::ExecuteInteractionNode(ULxInteractionNode* InteractionNode,
	ULxPlayerInteractionModule* PlayerInteractionComponent, bool& bShouldOpenFunctionUI)
{
	bShouldOpenFunctionUI = false;
	if (!OwnsInteractionNode(InteractionNode)
		|| !InteractionNode->IsFunctionNode()
		|| !InteractionNode->IsNodeInteractable(PlayerInteractionComponent))
	{
		return false;
	}

	ULxInteractionActionComponentBase* InteractionFeature = InteractionNode->GetInteractionFeature();
	if (!InteractionFeature || !InteractionFeature->ExecuteInteraction(PlayerInteractionComponent))
	{
		return false;
	}

	bShouldOpenFunctionUI = InteractionFeature->ShouldOpenFunctionUI();
	return true;
}

void ULxInteractableComponent::RefreshInteractionOptions()
{
	RefreshQuestPresentation();
	OnInteractableOptionsChanged.Broadcast();
	OnDataChange.Broadcast();
}

void ULxInteractableComponent::NotifyItemTransferCompleted()
{
	OnItemTransferCompleted.Broadcast();
}

void ULxInteractableComponent::NotifyTreasureChestCompleted()
{
	OnTreasureChestCompleted.Broadcast();
}

void ULxInteractableComponent::NotifyMechanismStateChanged(ELxMechanismState NewState)
{
	OnMechanismStateChanged.Broadcast(NewState);
}

void ULxInteractableComponent::SetInteractionRangeColliders(const TArray<UPrimitiveComponent*>& InColliders)
{
	UnbindInteractionRangeColliders();
	InteractionRangeColliders.Reset();
	for (UPrimitiveComponent* Collider : InColliders)
	{
		if (IsValid(Collider))
		{
			InteractionRangeColliders.AddUnique(Collider);
		}
	}
	BindInteractionRangeColliders();
	RefreshAutomaticInteractionRange();
}

void ULxInteractableComponent::BindInteractionRangeColliders()
{
	// 构造脚本在编辑器中只记录列表，游戏开始后再绑定，避免编辑器预览触发交互。
	if (IsTemplate() || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	const ALxBaseCharacter* Npc = GetInteractionNpc(GetOwner());
	if (Npc) bPlayerDrivenRangeDetection = true;
	for (UPrimitiveComponent* Collider : InteractionRangeColliders)
	{
		if (IsValid(Collider))
		{
			// 按世界尺寸收紧 NPC 检测体，保留角色自身的移动胶囊。
			if (Npc
				&& Collider != Npc->GetRootComponent() && Collider->GetOwner() == Npc && Collider->IsA<UShapeComponent>())
			{
				const float Radius = NpcInteractionRadiusMeters * 100.00f;
				if (auto* Sphere = Cast<USphereComponent>(Collider))
				{
					if (Sphere->GetScaledSphereRadius() > Radius)
						Sphere->SetSphereRadius(Sphere->GetUnscaledSphereRadius() * Radius / Sphere->GetScaledSphereRadius());
				}
				else if (auto* Box = Cast<UBoxComponent>(Collider))
				{
					const FVector Extent = Box->GetUnscaledBoxExtent();
					const FVector WorldExtent = Box->GetScaledBoxExtent().GetAbs();
					Box->SetBoxExtent(FVector(Extent.X * Radius / FMath::Max<double>(Radius, WorldExtent.X),
						Extent.Y * Radius / FMath::Max<double>(Radius, WorldExtent.Y), Extent.Z));
				}
				else if (auto* Capsule = Cast<UCapsuleComponent>(Collider))
				{
					if (Capsule->GetScaledCapsuleRadius() > Radius)
						Capsule->SetCapsuleRadius(Capsule->GetUnscaledCapsuleRadius() * Radius / Capsule->GetScaledCapsuleRadius());
				}
				Collider->SetWorldLocation(Npc->GetCapsuleComponent()->GetComponentLocation());
			}
			if (bPlayerDrivenRangeDetection)
			{
				Collider->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				Collider->SetCollisionObjectType(ECC_WorldDynamic);
				Collider->SetCollisionResponseToAllChannels(ECR_Ignore);
				Collider->SetGenerateOverlapEvents(false);
				continue;
			}
			Collider->OnComponentBeginOverlap.AddUniqueDynamic(this, &ULxInteractableComponent::HandleAutomaticRangeBeginOverlap);
			Collider->OnComponentEndOverlap.AddUniqueDynamic(this, &ULxInteractableComponent::HandleAutomaticRangeEndOverlap);
		}
	}
}

void ULxInteractableComponent::UnbindInteractionRangeColliders()
{
	for (UPrimitiveComponent* Collider : InteractionRangeColliders)
	{
		if (IsValid(Collider))
		{
			Collider->OnComponentBeginOverlap.RemoveDynamic(this, &ULxInteractableComponent::HandleAutomaticRangeBeginOverlap);
			Collider->OnComponentEndOverlap.RemoveDynamic(this, &ULxInteractableComponent::HandleAutomaticRangeEndOverlap);
		}
	}
}

void ULxInteractableComponent::RefreshAutomaticInteractionRange()
{
	if (bPlayerDrivenRangeDetection)
	{
		// 这里只在范围配置/生命周期变化时复核已登记玩家，不进行逐帧扫描。
		const auto Previous = AutomaticRangeActors;
		for (const auto& Player : Previous)
			if (!Player.IsValid()) AutomaticRangeActors.Remove(Player);
			else if (!IsActorInsidePassiveRange(Player.Get())) UpdatePassivePlayerOverlap(Player.Get(), false);
		return;
	}
	TSet<TWeakObjectPtr<AActor>> CurrentActors;
	if (!IsTemplate() && GetWorld() && GetWorld()->IsGameWorld())
	{
		for (UPrimitiveComponent* Collider : InteractionRangeColliders)
		{
			if (!IsValid(Collider) || !Collider->IsRegistered() || !Collider->GetGenerateOverlapEvents()
				|| !Collider->IsQueryCollisionEnabled())
			{
				continue;
			}
			TArray<AActor*> OverlappingActors;
			Collider->GetOverlappingActors(OverlappingActors);
			for (AActor* Actor : OverlappingActors)
			{
				if (IsValid(Actor) && Actor->GetClass()->ImplementsInterface(ULxInteractionReceiverInterface::StaticClass()))
				{
					CurrentActors.Add(Actor);
				}
			}
		}
	}

	// 先更新缓存再通知蓝图，重复设置或重入不会重复报告同一次进入。
	const TSet<TWeakObjectPtr<AActor>> PreviousActors = MoveTemp(AutomaticRangeActors);
	AutomaticRangeActors = CurrentActors;
	for (const TWeakObjectPtr<AActor>& Actor : PreviousActors)
	{
		if (Actor.IsValid() && !AutomaticRangeActors.Contains(Actor))
		{
			HandleInteractionRangeEndOverlap(Actor.Get());
		}
	}
	for (const TWeakObjectPtr<AActor>& Actor : CurrentActors)
	{
		if (Actor.IsValid() && !PreviousActors.Contains(Actor) && AutomaticRangeActors.Contains(Actor))
		{
			HandleInteractionRangeBeginOverlap(Actor.Get());
		}
	}
}

bool ULxInteractableComponent::IsPassiveInteractionCollider(const UPrimitiveComponent* Collider) const
{
    return bPlayerDrivenRangeDetection && IsValid(Collider) && Collider->IsRegistered()
        && Collider->IsQueryCollisionEnabled() && InteractionRangeColliders.Contains(Collider);
}

bool ULxInteractableComponent::IsActorInsidePassiveRange(const AActor* Actor) const
{
    const ACharacter* Character = Cast<ACharacter>(Actor);
    const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
    if (!Capsule || !Capsule->IsRegistered() || !Capsule->IsQueryCollisionEnabled()) return false;
    // 场景门窗与住宅门窗共用活动扇距离，排除固定框架及铰链原点的影响。
    if (const auto* Panel = Cast<ULxBuildingLeafInteraction>(this))
    {
        if (!ALxHingedWindow::IsLeafInReach(Panel->Leaf, Character->GetActorLocation())) return false;
    }
    else if (const auto* Window = Cast<ALxHingedWindow>(GetOwner()))
    {
        if (!Window->IsWithinLeafRange(Character->GetActorLocation())) return false;
    }
    else if (GetOwner() && Cast<ALxPlayerBuilding>(GetOwner()->GetOwner()))
    {
        double Best = TNumericLimits<double>::Max();
        TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
        for (const auto* Mesh : Meshes)
            if (Mesh->GetStaticMesh() && Mesh->IsVisible())
            {
                const auto& Transform=Mesh->GetComponentTransform();
                const FVector Local=Transform.InverseTransformPosition(Character->GetActorLocation());
                const FVector Closest=Mesh->GetStaticMesh()->GetBoundingBox().GetClosestPointTo(Local);
                Best=FMath::Min(Best,FVector::DistSquared(Transform.TransformPosition(Closest),Character->GetActorLocation()));
            }
        if (Best > FMath::Square(100.00)) return false;
    }
    // 消除玩家胶囊半径和盒体对角线造成的提前触发。
    if (const auto* Npc = GetInteractionNpc(GetOwner()))
    {
        if (FVector::DistSquared2D(Npc->GetActorLocation(), Character->GetActorLocation())
            > FMath::Square(NpcInteractionRadiusMeters * 100.00f)) return false;
    }
    for (const UPrimitiveComponent* Collider : InteractionRangeColliders)
        if (IsPassiveInteractionCollider(Collider) && Collider->OverlapComponent(Capsule->GetComponentLocation(),
            Capsule->GetComponentQuat(), Capsule->GetCollisionShape())) return true;
    return false;
}

void ULxInteractableComponent::UpdatePassivePlayerOverlap(AActor* Player, bool bDetected)
{
    if (!bPlayerDrivenRangeDetection || !IsValid(Player)
        || !Player->GetClass()->ImplementsInterface(ULxInteractionReceiverInterface::StaticClass())) return;
    const bool bInside = bDetected && IsActorInsidePassiveRange(Player);
    if (bInside && !AutomaticRangeActors.Contains(Player))
    {
        AutomaticRangeActors.Add(Player);
        HandleInteractionRangeBeginOverlap(Player);
    }
    else if (!bInside && AutomaticRangeActors.Remove(Player) > 0)
        HandleInteractionRangeEndOverlap(Player);
}

void ULxInteractableComponent::HandleAutomaticRangeBeginOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	RefreshAutomaticInteractionRange();
}

void ULxInteractableComponent::HandleAutomaticRangeEndOverlap(UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	RefreshAutomaticInteractionRange();
}

void ULxInteractableComponent::HandleInteractionRangeBeginOverlap(AActor* OtherActor)
{
	if (!OtherActor || !OtherActor->GetClass()->ImplementsInterface(ULxInteractionReceiverInterface::StaticClass()))
	{
		return;
	}

	ILxInteractionReceiverInterface::Execute_ReceiveInteractableComponent(OtherActor, this);
}

void ULxInteractableComponent::HandleInteractionRangeEndOverlap(AActor* OtherActor)
{
	if (!OtherActor || !OtherActor->GetClass()->ImplementsInterface(ULxInteractionReceiverInterface::StaticClass()))
	{
		return;
	}

	EndNpcFacing(OtherActor);
	ILxInteractionReceiverInterface::Execute_RemoveInteractableComponent(OtherActor, this);
}

void ULxInteractableComponent::ShutdownInteractionFeatures()
{
	for (ULxInteractionActionComponentBase* InteractionFeature : InteractionFeatures)
	{
		if (InteractionFeature)
		{
			InteractionFeature->ShutdownInteractionFeature();
		}
	}

	InteractionFeatures.Reset();
	for (const TPair<int32, TObjectPtr<ULxInteractionNode>>& NodePair : RuntimeNodeIndex)
	{
		if (NodePair.Value)
		{
			NodePair.Value->SetInteractionFeature(nullptr);
		}
	}
}

void ULxInteractableComponent::BuildInteractionFeaturesRecursive(ULxInteractionNode* InteractionNode,
	ULxInteractionNode* ParentNode, int32& InOutRuntimeNodeIndex, TSet<ULxInteractionNode*>& VisitedNodes)
{
	if (!InteractionNode || VisitedNodes.Contains(InteractionNode))
	{
		return;
	}

	VisitedNodes.Add(InteractionNode);
	InteractionNode->SetParentNode(ParentNode);
	InteractionNode->SetRuntimeNodeIndex(InOutRuntimeNodeIndex);
	RuntimeNodeIndex.Add(InOutRuntimeNodeIndex, InteractionNode);
	++InOutRuntimeNodeIndex;

	const AActor* OwnerActor = GetOwner();
	if (InteractionNode->IsFunctionNode() && (OwnerActor == nullptr || OwnerActor->HasAuthority()))
	{
		if (ULxInteractionActionComponentBase* InteractionFeature = CreateInteractionFeatureForNode(InteractionNode))
		{
			InteractionFeatures.Add(InteractionFeature);
			InteractionNode->SetInteractionFeature(InteractionFeature);
			InteractionFeature->InitializeInteractionFeature(this, InteractionNode,
				InteractionNode->GetRuntimeNodeIndex());
		}
	}

	for (ULxInteractionNode* ChildNode : InteractionNode->GetChildNodes())
	{
		BuildInteractionFeaturesRecursive(ChildNode, InteractionNode, InOutRuntimeNodeIndex, VisitedNodes);
	}
}

ULxInteractionActionComponentBase* ULxInteractableComponent::CreateInteractionFeatureForNode(
	ULxInteractionNode* InteractionNode)
{
	if (!InteractionNode || !InteractionNode->IsFunctionNode()
		|| !IsInteractionFeatureEnabled(InteractionNode->GetInteractionActionType()))
	{
		return nullptr;
	}

	TSubclassOf<ULxInteractionActionComponentBase> FeatureClass;
	switch (InteractionNode->GetInteractionActionType())
	{
	case ELxInteractionActionType::TriggerMechanism:
		FeatureClass = ULxTriggerMechanismInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::ItemTransfer:
		FeatureClass = ULxItemTransferInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::TreasureChest:
		FeatureClass = ULxTreasureChestInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::Warehouse:
		FeatureClass = ULxWarehouseInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::TradeContainer:
		FeatureClass = ULxTradeContainerInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::FunctionPage:
		FeatureClass = ULxFunctionPageInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::Quest:
		FeatureClass = ULxQuestInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::LearnProfession:
		FeatureClass = ULxProfessionLearningInteractionComponent::StaticClass();
		break;
	case ELxInteractionActionType::Entrance:
	case ELxInteractionActionType::Dialogue:
	case ELxInteractionActionType::InteractionExit:
	default:
		UE_LOG(LogTemp, Error, TEXT("功能交互节点使用了不支持的交互类型：%d。"),
			static_cast<int32>(InteractionNode->GetInteractionActionType()));
		break;
	}

	ULxInteractionActionComponentBase* InteractionFeature = nullptr;
	if (FeatureClass)
	{
		const FName BaseFeatureName(*FString::Printf(TEXT("交互功能模块_%d"),
			InteractionNode->GetRuntimeNodeIndex()));
		const FName UniqueFeatureName = MakeUniqueObjectName(this, FeatureClass, BaseFeatureName);
		InteractionFeature = NewObject<ULxInteractionActionComponentBase>(this, FeatureClass, UniqueFeatureName);
	}

	ApplyFeatureConfigToFeature(InteractionFeature, InteractionNode);
	return InteractionFeature;
}

bool ULxInteractableComponent::IsInteractionFeatureEnabled(ELxInteractionActionType InteractionType) const
{
	return LoadedInteractionTreeAsset && LoadedInteractionTreeAsset->Features.IsEnabled(InteractionType)
		&& FeatureConfig.IsEnabled(InteractionType);
}

void ULxInteractableComponent::ApplyFeatureConfigToFeature(
	ULxInteractionActionComponentBase* InteractionFeature, const ULxInteractionNode* InteractionNode) const
{
	if (!InteractionFeature || !LoadedInteractionTreeAsset)
	{
		return;
	}
	if (ULxTreasureChestInteractionComponent* TreasureChestFeature = Cast<ULxTreasureChestInteractionComponent>(InteractionFeature))
	{
		TreasureChestFeature->ApplyConfig(FeatureConfig.TreasureChestConfig);
	}
	else if (ULxWarehouseInteractionComponent* WarehouseFeature = Cast<ULxWarehouseInteractionComponent>(InteractionFeature))
	{
		WarehouseFeature->ApplyConfig(FeatureConfig.WarehouseConfig);
	}
	else if (ULxTradeContainerInteractionComponent* TradeFeature = Cast<ULxTradeContainerInteractionComponent>(InteractionFeature))
	{
		TradeFeature->ApplyConfig(FeatureConfig.TradeContainerConfig);
	}
	else if (ULxTriggerMechanismInteractionComponent* MechanismFeature = Cast<ULxTriggerMechanismInteractionComponent>(InteractionFeature))
	{
		MechanismFeature->ApplyConfig(FeatureConfig.TriggerMechanismConfig);
	}
	else if (ULxItemTransferInteractionComponent* ItemTransferFeature = Cast<ULxItemTransferInteractionComponent>(InteractionFeature))
	{
		const ULxInteractionTreeNodeData* NodeData = InteractionNode
			? LoadedInteractionTreeAsset->FindNode(InteractionNode->GetPersistentNodeID()) : nullptr;
		ItemTransferFeature->ApplyConfig(FeatureConfig.ItemTransferConfig,
			NodeData ? &NodeData->ItemExchangeRecipe : nullptr);
	}
	else if (ULxFunctionPageInteractionComponent* FunctionPageFeature = Cast<ULxFunctionPageInteractionComponent>(InteractionFeature))
	{
		FunctionPageFeature->ApplyConfig(FeatureConfig.FunctionPageConfig);
	}
	else if (ULxQuestInteractionComponent* QuestFeature = Cast<ULxQuestInteractionComponent>(InteractionFeature))
	{
		QuestFeature->ApplyConfig(InteractionNode
			? InteractionNode->GetQuestInteractionConfig()
			: FLxQuestInteractionConfig());
	}
	else if (ULxProfessionLearningInteractionComponent* Teaching = Cast<ULxProfessionLearningInteractionComponent>(InteractionFeature))
	{
		Teaching->SetProfession(InteractionNode ? InteractionNode->GetTaughtProfession() : FGameplayTag());
	}
}

void ULxInteractableComponent::BindReplicatedFeaturesToNodes()
{
	if (!LoadedInteractionTreeAsset || LoadedInteractionTreeRevision != InteractionTreeRevision) return;
	for (ULxInteractionActionComponentBase* InteractionFeature : InteractionFeatures)
	{
		if (!InteractionFeature || InteractionFeature->GetInteractionTreeRevision() != LoadedInteractionTreeRevision)
		{
			continue;
		}

		ULxInteractionNode* InteractionNode = FindInteractionNodeByRuntimeIndex(InteractionFeature->GetRuntimeNodeIndex());
		if (!InteractionNode || InteractionNode->GetInteractionActionType() != InteractionFeature->GetInteractionActionType())
		{
			continue;
		}
		// 组件配置可能晚于子对象到达，等开关与内容到齐后再初始化客户端模块。
		if (!IsInteractionFeatureEnabled(InteractionNode->GetInteractionActionType()))
		{
			if (InteractionNode->GetInteractionFeature() == InteractionFeature)
			{
				InteractionNode->SetInteractionFeature(nullptr);
				InteractionFeature->ShutdownInteractionFeature();
			}
			continue;
		}

		InteractionNode->SetInteractionFeature(InteractionFeature);
		if (InteractionFeature->GetOwnerInteractionNode() != InteractionNode)
		{
			ApplyFeatureConfigToFeature(InteractionFeature, InteractionNode);
			InteractionFeature->InitializeInteractionFeature(this, InteractionNode,
				InteractionNode->GetRuntimeNodeIndex());
		}
	}
}

void ULxInteractableComponent::OnRep_InteractionFeatures()
{
	RefreshReplicatedInteractionFeatures();
}

void ULxInteractableComponent::OnRep_FeatureConfig()
{
	for (ULxInteractionActionComponentBase* Feature : InteractionFeatures)
	{
		if (Feature && Feature->GetOwnerInteractionNode()
			&& Feature->GetInteractionTreeRevision() == LoadedInteractionTreeRevision)
			ApplyFeatureConfigToFeature(Feature, Feature->GetOwnerInteractionNode());
	}
	RefreshReplicatedInteractionFeatures();
}
