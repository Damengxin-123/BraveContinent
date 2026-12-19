#include "LxAICharacter.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxPlayerCharacter.h"
#include "LxDefenseTowerCharacter.h"
#include "LxTrainingDummyCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerState.h"
#include "LxSource/Model/Companion/Logic/LxDriverSeatComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxRuneEconomy.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxAreaSkillUnitActor.h"

#include "Components/WidgetComponent.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/World/AISpawn/LxAISpawnPointActor.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxGroundLootActor.h"
#include "LxARPG/LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Damage/DataType/LxDamageCalculationTypes.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionCombat.h"
#include "LxARPG/LxSource/Player/Controllers/LxAIController.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxAccountSyncSubsystem.h"
#include "LxARPG/LxSource/UI/WorldSpace/AICharacterInfo/LxAICharacterInfoWidget.h"
#include "LxARPG/LxSource/UI/WorldSpace/AICharacterInfo/LxMonsterCombatWidgets.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

namespace
{
	/** 同一怪物身上最多同时出现的飘字条数。 */
	constexpr int32 MaxDamagePopups = 3;
	/** 单条飘字的持续时间。 */
	constexpr float DamagePopupLifetimeSeconds = 0.75f;
	/** 飘字开始逐渐淡出的时间。 */
	constexpr float DamagePopupFadeStartSeconds = 0.40f;
	/** 飘字整个生命周期内的上移距离。 */
	constexpr float DamagePopupRiseMeters = 0.62f;
	/** 世界空间界面应用位置时使用的单位换算。 */
	constexpr float MonsterDisplayMetersToCentimeters = 100.00f;

	/** 计算在指定位置面向本地镜头的水平旋转。 */
	FRotator FaceCameraYaw(const FVector& Location, const FVector& ViewLocation, const FRotator& ViewRotation)
	{
		const FVector ToCamera = ViewLocation - Location;
		const double Yaw = ToCamera.SizeSquared2D() > UE_KINDA_SMALL_NUMBER ? ToCamera.Rotation().Yaw : ViewRotation.Yaw + 180.00;
		return FRotator(0.00, Yaw, 0.00);
	}
}

ALxAICharacter::ALxAICharacter()
{
	AIControllerClass = ALxAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	DeathLoot.AddDefaulted_GetRef().Item = FLxItemQuote(LxTag_Item_Material_Currency_Gold, 3);
}

void ALxAICharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALxAICharacter, SpawnPoint);
	DOREPLIFETIME(ALxAICharacter, bSpawnedMonster);
	DOREPLIFETIME(ALxAICharacter, bBossSpawn);
	DOREPLIFETIME(ALxAICharacter, bTameableBeast);
	DOREPLIFETIME(ALxAICharacter, bAllowSummonRevival);
	DOREPLIFETIME(ALxAICharacter, PartyLeader);
	DOREPLIFETIME(ALxAICharacter, bSummonedCompanion);
	DOREPLIFETIME(ALxAICharacter, SummonTreeOverride);
	DOREPLIFETIME(ALxAICharacter, MonsterBehaviorAction);
	DOREPLIFETIME(ALxAICharacter, RuntimeBehaviorTree);
	DOREPLIFETIME(ALxAICharacter, bHasRuntimeBehaviorTree);
}

bool ALxAICharacter::IsAvailableForConversion() const
{
	if (IsActorBeingDestroyed() || IsHidden() || PartyLeader || bSummonedCompanion || IsPlayerControlled() ||
		(GetPlayerState() && !GetPlayerState()->IsABot()) || !FindComponentByClass<ULxCharacterDataTransactionComponent>() ||
		IsA<ALxTrainingDummyCharacter>() || IsA<ALxDefenseTowerCharacter>() ||
		DefaultNpcBehaviorTree || UsesNpcBehaviorTree() || Cast<ULxPerformanceTree>(GetCharacterBehaviorTree()))
		return false;
	if (bBossSpawn || FieldEncounter.bBoss || (GetSpawnPoint() && GetSpawnPoint()->BossTree))
		return false;
	// AI 接管会覆盖 Pawn 的 Owner，仍须排除由玩家施术生成的角色。
	if (const auto* Source = GetInstigator(); Source && (Source->IsPlayerControlled() || Source->IsA<ALxPlayerCharacter>()))
		return false;
	// 单独放进关卡的首领形态也可能没有刷怪点或演出树。
	static const FGameplayTag BossForm = FGameplayTag::RequestGameplayTag(TEXT("角色.怪物.魔物.宝箱怪.boss形态"), false);
	if (GetCharacterIDTag().MatchesTag(BossForm)) return false;
	for (const AActor* OwnerActor = GetOwner(); OwnerActor; OwnerActor = OwnerActor->GetOwner())
	{
		if (OwnerActor->IsA<APlayerController>() || OwnerActor->IsA<ALxPlayerCharacter>() ||
			OwnerActor->IsA<APlayerState>()) return false;
	}
	const auto* Seat = FindComponentByClass<ULxDriverSeatComponent>();
	return !Seat || !Seat->GetDriver();
}

bool ALxAICharacter::IsTameableBeast() const
{
	// 生命归零但尚未完成死亡行为的怪物既不能驯服，也不能提前复活。
	return bTameableBeast && IsAvailableForConversion() && FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()
		&& GetCurrentHealthRatio() > 0.00f && !IsInvulnerable();
}

bool ALxAICharacter::CanRaiseAsSummon() const
{
	return bAllowSummonRevival && IsAvailableForConversion() && (bSpawnedMonster || UsesMonsterDeath())
		&& !FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive();
}

FVector ALxAICharacter::GetCompanionTargetLocation() const
{
	const auto* Attributes = FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const auto* MeshComponent = GetMesh();
	if (Attributes && !Attributes->IsCharacterAlive() && MeshComponent && MeshComponent->IsAnySimulatingPhysics())
	{
		const FVector Center = MeshComponent->IsSimulatingPhysics() ? MeshComponent->GetCenterOfMass() : MeshComponent->Bounds.Origin;
		if (!Center.ContainsNaN()) return Center;
	}
	return GetActorLocation();
}

void ALxAICharacter::RememberSummonAttack()
{
	if (!HasAuthority() || bSummonedCompanion) return;
	InheritedSummonAttacks.Reset();
	/** 同一招可能出现在多个分支中，优先保留原图中首次出现的完整配置。 */
	const auto Remember = [this](FGameplayTag Tag, float RangeMeters, bool bRanged)
	{
		if (!Tag.IsValid() || !FMath::IsFinite(RangeMeters) || RangeMeters <= 0.00f ||
			InheritedSummonAttacks.ContainsByPredicate([Tag](const auto& Row) { return Row.Skill == Tag; })) return;
		InheritedSummonAttacks.Add({Tag, RangeMeters, bRanged});
	};
	if (const auto* Tree = GetCharacterBehaviorTree())
	{
		for (const auto& Node : Tree->BehaviorNodes)
			if (Node.Kind == ELxInstantNodeKind::Command && Node.Command == ELxInstantCommand::AttackSkill)
				Remember(Node.Tag, Node.DistanceMeters, Node.bUseRangedAttackMotion);
	}
	else if (AIBehaviorTreeAsset)
	{
		for (const auto& Node : AIBehaviorTreeAsset->Nodes)
		{
			if (!Node || Node->Kind != ELxAIBehaviorNodeKind::Action) continue;
			if (Node->Action == ELxAIBehaviorAction::MeleeSkill) Remember(Node->SkillItemId, Node->MeleeDistanceMeters, false);
			if (Node->Action == ELxAIBehaviorAction::RangedSkill) Remember(Node->SkillItemId, Node->MaxDistanceMeters, true);
		}
	}
}

ULxEventBehaviorTree* ALxAICharacter::GetCharacterBehaviorTree() const
{
	// 按归属临时切换，不覆盖初始角色配置或剧情指定的运行时树。
	if (bSummonedCompanion)
	{
		if (SummonTreeOverride) return SummonTreeOverride;
		return SummonTree ? SummonTree.Get() : GetMutableDefault<ULxSummonBehaviorTree>();
	}
	if (PartyLeader) return TeammateTree ? TeammateTree.Get() : GetMutableDefault<ULxTeammateBehaviorTree>();
	if (bHasRuntimeBehaviorTree) return RuntimeBehaviorTree;
	if (const auto* Point = GetSpawnPoint(); Point && Point->BossTree) return Point->BossTree;
	return DefaultNpcBehaviorTree ? static_cast<ULxEventBehaviorTree*>(DefaultNpcBehaviorTree.Get()) : InstantCombatTree.Get();
}

bool ALxAICharacter::SetCharacterBehaviorTree(ULxEventBehaviorTree* NewTree)
{
	if (PartyLeader || bSummonedCompanion || Cast<ULxCompanionBehaviorTree>(NewTree)) return false;
	if (!HasAuthority() || !GetWorld() || !GetWorld()->IsGameWorld() || IsActorBeingDestroyed()) return false;
	FText Error;
	if (NewTree && !NewTree->ValidateConfiguration(Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("角色无法切换行为树 %s：%s"), *GetNameSafe(NewTree), *Error.ToString());
		return false;
	}
	GetWorldTimerManager().ClearTimer(PendingBehaviorTreeTimer);
	PendingBehaviorTree = nullptr;
	if (NewTree == GetCharacterBehaviorTree()) return true;
	auto* AIController = Cast<ALxAIController>(GetController());
	if (AIController && AIController->IsUpdatingCharacterBehavior())
	{
		PendingBehaviorTree = NewTree;
		PendingBehaviorTreeTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ApplyPendingBehaviorTree);
		return true;
	}
	RuntimeBehaviorTree = NewTree;
	bHasRuntimeBehaviorTree = true;
	if (AIController) AIController->ReloadCharacterBehavior();
	ForceNetUpdate();
	return true;
}

void ALxAICharacter::ApplyPendingBehaviorTree()
{
	ULxEventBehaviorTree* Tree = PendingBehaviorTree;
	PendingBehaviorTreeTimer.Invalidate();
	SetCharacterBehaviorTree(Tree);
}

bool ALxAICharacter::IsInvulnerable() const
{
	const auto* Tree = Cast<ULxNpcBehaviorTree>(GetCharacterBehaviorTree());
	return (Tree && Tree->bImmuneToDamage) || Super::IsInvulnerable();
}

bool ALxAICharacter::ShouldDeferDeathToBehaviorTree() const
{
	if (PartyLeader || bSummonedCompanion) return false;
	return bEnableAIAutomaticControl && !UsesNpcBehaviorTree() && (GetCharacterBehaviorTree() || AIBehaviorTreeAsset);
}

bool ALxAICharacter::UsesMonsterDeath() const
{
	if (bSummonedCompanion) return false;
	static const FGameplayTag MonsterTag = FGameplayTag::RequestGameplayTag(TEXT("角色.怪物"), false);
	return bUseMonsterDeath || SpawnPoint.IsValid() || GetCharacterIDTag().MatchesTag(MonsterTag);
}

void ALxAICharacter::SetMonsterInfoVisible(bool bVisible)
{
	bMonsterInfoVisible = bVisible;
	TInlineComponentArray<UWidgetComponent*> Widgets(this);
	for (UWidgetComponent* Widget : Widgets)
	{
		if (Cast<ULxAICharacterInfoWidget>(Widget->GetUserWidgetObject())) Widget->SetHiddenInGame(!bVisible);
	}
	RefreshMonsterBehaviorWidget();
}

void ALxAICharacter::SetMonsterBehaviorVisible(bool bVisible)
{
	bShowMonsterBehavior = bVisible;
	RefreshMonsterBehaviorWidget();
}

void ALxAICharacter::SetMonsterBehaviorAction(ELxAIBehaviorAction Action)
{
	if (HasAuthority() && MonsterBehaviorAction != Action)
	{
		MonsterBehaviorAction = Action;
		OnRep_MonsterBehaviorAction();
	}
}

void ALxAICharacter::OnRep_MonsterBehaviorAction()
{
	if (bShowMonsterBehavior) RefreshMonsterBehaviorWidget();
}

void ALxAICharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateMonsterWorldWidgets(DeltaSeconds);
}

UWidgetComponent* ALxAICharacter::CreateMonsterWorldWidget(TSubclassOf<UUserWidget> WidgetClass, FIntPoint DrawSize, float Scale)
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController() || !Player->GetLocalPlayer()) return nullptr;
	UUserWidget* Widget = CreateWidget<UUserWidget>(Player, WidgetClass);
	if (!Widget) return nullptr;

	UWidgetComponent* Component = NewObject<UWidgetComponent>(this);
	Component->SetWidgetSpace(EWidgetSpace::World);
	Component->SetBlendMode(EWidgetBlendMode::Transparent);
	Component->SetDrawSize(FVector2D(DrawSize));
	Component->SetWorldScale3D(FVector(Scale));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCastShadow(false);
	Component->SetWidget(Widget);
	Component->RegisterComponent();
	return Component;
}

void ALxAICharacter::RefreshMonsterBehaviorWidget()
{
	if (!bMonsterWidgetsInitialized || !bUsesMonsterWidgets || GetNetMode() == NM_DedicatedServer) return;
	const bool bShowBehavior = bMonsterInfoVisible;
	if (bShowBehavior && !MonsterBehaviorWidget)
	{
		const TSubclassOf<ULxMonsterBehaviorWidget> WidgetClass = MonsterBehaviorWidgetClass
			? MonsterBehaviorWidgetClass : TSubclassOf<ULxMonsterBehaviorWidget>(ULxMonsterBehaviorWidget::StaticClass());
		MonsterBehaviorWidget = CreateMonsterWorldWidget(WidgetClass, FIntPoint(400, 32), 0.65f);
	}
	if (MonsterBehaviorWidget)
	{
		MonsterBehaviorWidget->SetHiddenInGame(!bShowBehavior);
		if (bShowBehavior)
		{
			if (ULxMonsterBehaviorWidget* Widget = Cast<ULxMonsterBehaviorWidget>(MonsterBehaviorWidget->GetUserWidgetObject()))
			{
				const FText Action = bShowMonsterBehavior
					? ULxAIBehaviorTreeAsset::GetActionLabel(MonsterBehaviorAction) : FText::GetEmpty();
                FString Name = GetCharacterNamingText().ToString();
                if (Name.IsEmpty() || Name == TEXT("默认名称") || Name == TEXT("默认命名"))
                {
                    Name = GetClass()->GetName();
                    Name.RemoveFromEnd(TEXT("_C"));
                    Name.RemoveFromEnd(TEXT("角色"));
                }
                if (FieldEncounter.Tier > 0)
				{
					const TCHAR* Rank = FieldEncounter.bBoss ? TEXT(" 首领") : FieldEncounter.bElite ? TEXT(" 头目") : TEXT("");
					FString Title = FString::Printf(TEXT("%d级%s"), FieldEncounter.Level, Rank);
					if (const auto* Point = GetSpawnPoint())
					{
						const FGameplayTag Profession = Point->GetFieldProfession();
						if (Profession.IsValid()) Title = Profession.GetTagLeafName().ToString() + TEXT(" ") + Title;
					}
					Title += TEXT(" ") + Name;
                    if (!Action.IsEmpty()) Title += TEXT(" ") + Action.ToString();
					Widget->SetBehaviorText(FText::FromString(Title));
				}
				else Widget->SetBehaviorText(FText::FromString(Action.IsEmpty() ? Name : Name + TEXT(" ") + Action.ToString()));
			}
			UpdateMonsterWorldWidgets(0.00f);
		}
	}
}

void ALxAICharacter::MulticastMonsterDamage_Implementation(float Damage, FGameplayTag DamageType, bool bCritical)
{
	if (GetNetMode() == NM_DedicatedServer || (!bUsesMonsterWidgets && !UsesMonsterDeath())) return;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController()) return;

	int32 Slot = DamagePopups.IndexOfByPredicate([](const FDamagePopup& Popup)
	{
		return Popup.AgeSeconds >= DamagePopupLifetimeSeconds;
	});
	if (Slot == INDEX_NONE && DamagePopups.Num() == MaxDamagePopups) Slot = 0;

	FDamagePopup Popup;
	if (Slot == INDEX_NONE)
	{
		const TSubclassOf<ULxMonsterDamageWidget> WidgetClass = MonsterDamageWidgetClass
			? MonsterDamageWidgetClass : TSubclassOf<ULxMonsterDamageWidget>(ULxMonsterDamageWidget::StaticClass());
		Popup.Component = CreateMonsterWorldWidget(WidgetClass, FIntPoint(256, 48), 0.60f);
		if (!Popup.Component.IsValid()) return;
		Popup.Component->SetPivot(FVector2D(0.00, 0.50));
		Popup.Lane = DamagePopups.Num();
	}
	else
	{
		Popup = DamagePopups[Slot];
		DamagePopups.RemoveAt(Slot);
	}

	if (UWidgetComponent* Component = Popup.Component.Get())
	{
		FVector ViewLocation;
		FRotator ViewRotation;
		Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
		const FVector ViewRight = FRotationMatrix(FRotator(0.00, ViewRotation.Yaw, 0.00)).GetUnitAxis(EAxis::Y);
		const float RadiusMeters = GetCapsuleComponent()->GetScaledCapsuleRadius() / MonsterDisplayMetersToCentimeters;
		const float HalfHeightMeters = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / MonsterDisplayMetersToCentimeters;
		const float SideMeters = FMath::Max(0.35f, RadiusMeters) + 0.12f + Popup.Lane * 0.20f;
		const float HeightMeters = HalfHeightMeters * 0.30f - Popup.Lane * 0.22f;
		Popup.Origin = GetActorLocation() + (ViewRight * SideMeters + FVector::UpVector * HeightMeters) * MonsterDisplayMetersToCentimeters;
		Popup.AgeSeconds = 0.00f;
		if (ULxMonsterDamageWidget* Widget = Cast<ULxMonsterDamageWidget>(Component->GetUserWidgetObject()))
		{
			Widget->SetDamage(Damage, DamageType, bCritical);
			Widget->SetRenderOpacity(1.00f);
		}
		Component->SetHiddenInGame(false);
		DamagePopups.Add(Popup);
		UpdateMonsterWorldWidgets(0.00f);
	}
}

void ALxAICharacter::UpdateMonsterWorldWidgets(float DeltaSeconds)
{
	if (GetNetMode() == NM_DedicatedServer || (!bUsesMonsterWidgets && DamagePopups.IsEmpty())) return;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController()) return;

	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	auto FaceCamera = [&ViewLocation, &ViewRotation](UWidgetComponent& Component)
	{
		Component.SetWorldRotation(FaceCameraYaw(Component.GetComponentLocation(), ViewLocation, ViewRotation));
	};
	if (bMonsterInfoVisible)
	{
		const auto* Viewer = Cast<ALxBaseCharacter>(Player->GetPawn());
		const auto* Attributes = Viewer ? Viewer->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
		const bool bFriendly = Attributes && Attributes->GetCharacterFactionRelation(this) == ELxCharacterFactionRelation::Friendly;
		const UWidgetComponent* FirstHealthWidget = nullptr;
		for (const TWeakObjectPtr<UWidgetComponent>& HealthWidget : MonsterHealthWidgets)
		{
			if (UWidgetComponent* Component = HealthWidget.Get())
			{
				if (auto* Widget = Cast<ULxAICharacterInfoWidget>(Component->GetUserWidgetObject()))
					Widget->SetFriendlyHealthBar(bFriendly);
				FaceCamera(*Component);
				if (!FirstHealthWidget) FirstHealthWidget = Component;
			}
		}
		if (MonsterBehaviorWidget)
		{
			FVector Anchor = FirstHealthWidget ? FirstHealthWidget->GetComponentLocation()
				: GetActorLocation() + FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const double BarTop = FirstHealthWidget
				? FirstHealthWidget->GetCurrentDrawSize().Y * FirstHealthWidget->GetPivot().Y * FMath::Abs(FirstHealthWidget->GetComponentScale().Z)
				: 0.00;
			Anchor.Z += BarTop + 0.20f * MonsterDisplayMetersToCentimeters;
			MonsterBehaviorWidget->SetWorldLocation(Anchor);
			FaceCamera(*MonsterBehaviorWidget);
		}
	}

	for (FDamagePopup& Popup : DamagePopups)
	{
		UWidgetComponent* Component = Popup.Component.Get();
		if (!Component || Popup.AgeSeconds >= DamagePopupLifetimeSeconds) continue;
		Popup.AgeSeconds += DeltaSeconds;
		if (Popup.AgeSeconds >= DamagePopupLifetimeSeconds)
		{
			Component->SetHiddenInGame(true);
			continue;
		}
		const float Progress = Popup.AgeSeconds / DamagePopupLifetimeSeconds;
		const float Rise = FMath::InterpEaseOut(0.00f, DamagePopupRiseMeters, Progress, 1.50f);
		Component->SetWorldLocation(Popup.Origin + FVector::UpVector * Rise * MonsterDisplayMetersToCentimeters);
		FaceCamera(*Component);
		if (UUserWidget* Widget = Component->GetUserWidgetObject())
		{
			const float Fade = (DamagePopupLifetimeSeconds - Popup.AgeSeconds)
				/ (DamagePopupLifetimeSeconds - DamagePopupFadeStartSeconds);
			Widget->SetRenderOpacity(FMath::Clamp(Fade, 0.00f, 1.00f));
		}
	}
}

void ALxAICharacter::HandleMonsterDeath()
{
	SetMonsterInfoVisible(false);
	if (!HasAuthority()) return;
	ULxGameplayAudioComponent::Emit(this, ELxGameplaySound::MonsterDeath);
	const auto* Attributes = FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const float StrengthScale = LootReferenceStrength > 0 && Attributes
		? FMath::Clamp(static_cast<float>(Attributes->CalculateTotalStrength()) / LootReferenceStrength, 0.50f, 2.00f) : 1.00f;
	TArray<FLxMonsterDeathLoot> Pool = DeathLoot;
	if (FieldEncounter.Tier > 0)
	{
		// 替换通用金币，保留怪物原有的专属掉落。两条区域奖励均为必掉。
		Pool.RemoveAll([](const FLxMonsterDeathLoot& Drop)
		{
			return Drop.Item.ItemIDTag == LxTag_Item_Material_Currency_Gold;
		});
		Pool.AddDefaulted_GetRef().Item = FLxItemQuote(LxTag_Item_Material_Currency_Gold, FieldEncounter.GetGold());
		Pool.AddDefaulted_GetRef().Item = FLxItemQuote(FieldEncounter.GetMaterial(), FieldEncounter.bElite ? 3 : 1);
	}
	if (auto* Killer = FieldKiller.Get())
	{
		FieldKiller.Reset();
		if (FieldEncounter.Tier > 0)
			if (auto* Data = Killer->FindComponentByClass<ULxCharacterDataTransactionComponent>())
				Data->AddProfessionExperienceByType(ELxProfessionType::Combat, static_cast<float>(FieldEncounter.GetExperience()));
		if (auto* Data = Killer->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			Data->RecordFieldKill(FieldEncounter.Tier, FieldEncounter.bElite, GetQuestMonsterKind());
	}
	FLxMonsterDeathLoot& Crystal = Pool.AddDefaulted_GetRef();
	Crystal.Item = FLxItemQuote(LxRuneEconomy::Crystal(), 2);
	Crystal.Chance = 0.40f;
	const auto& Runes = LxRuneEconomy::Monster();
	const float Chances[] = {0.08f, 0.07f, 0.035f, 0.025f, 0.012f, 0.002f};
	for (int32 Index = 0; Index < Runes.Num(); ++Index)
	{
		auto& Drop = Pool.AddDefaulted_GetRef();
		Drop.Item = FLxItemQuote(LxRuneEconomy::Scroll(Runes[Index]), 1);
		Drop.Chance = Chances[Index];
	}
	const auto RollLocal = [this, StrengthScale, Pool]()
	{
		TArray<FLxItemQuote> Rewards;
		for (const FLxMonsterDeathLoot& Entry : Pool)
		{
			const float Chance = Entry.Chance >= 1.00f ? 1.00f : FMath::Clamp(Entry.Chance * StrengthScale, 0.00f, 1.00f);
			if (Chance > 0.00f && (Chance >= 1.00f || FMath::FRand() < Chance)) Rewards.Add(Entry.Item);
		}
		SpawnMonsterLoot(Rewards);
	};
	auto* Account = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxAccountSyncSubsystem>() : nullptr;
	if (Account && Account->IsAccountOnline())
	{
		auto Rules = MakeShared<FJsonObject>();
		Rules->SetNumberField(TEXT("scale"), StrengthScale);
		TArray<TSharedPtr<FJsonValue>> Items;
		for (const FLxMonsterDeathLoot& Entry : Pool)
		{
			const auto* Info = LxItemConfig::GetItemData(Entry.Item.ItemIDTag);
			if (!Info || Info->ItemCountMax <= 0 || Entry.Item.ItemCount <= 0 || Entry.Chance <= 0.00f) continue;
			auto Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("item"), Entry.Item.ItemIDTag.ToString());
			Item->SetNumberField(TEXT("quantity"), LxItemQuantity::Clamp(Entry.Item.ItemCount));
			Item->SetNumberField(TEXT("chance"), FMath::Clamp(Entry.Chance, 0.00f, 1.00f));
			Items.Add(MakeShared<FJsonValueObject>(Item));
		}
		Rules->SetArrayField(TEXT("items"), MoveTemp(Items));
		if (Account->RequestWorldReward(TEXT("monster"), FGuid::NewGuid().ToString(), Rules,
			[Weak = TWeakObjectPtr<ALxAICharacter>(this), RollLocal](bool bSuccess, TArray<FLxItemQuote> Rewards)
		{
			if (auto* Self = Weak.Get())
			{
				if (bSuccess) Self->SpawnMonsterLoot(Rewards);
				else RollLocal();
			}
		})) return;
	}
	RollLocal();
}

void ALxAICharacter::SpawnMonsterLoot(const TArray<FLxItemQuote>& Rewards)
{
	TArray<FLxItemQuote> Drops;
	for (const FLxItemQuote& Item : Rewards)
	{
		const FLxItemInformationBase* Info = LxItemConfig::GetItemData(Item.ItemIDTag);
		if (!Info || Info->ItemCountMax <= 0 || Item.ItemCount <= 0) continue;

		// 同一物品可由不同掉落条目命中。合并同类时不超出单堆上限。
		int32 Remaining = LxItemQuantity::Clamp(Item.ItemCount);
		for (FLxItemQuote& Drop : Drops)
		{
			if (Drop.ItemIDTag != Item.ItemIDTag || Remaining <= 0) continue;
			const int32 Merged = FMath::Min(Remaining, Info->ItemCountMax - Drop.ItemCount);
			Drop.ItemCount += Merged;
			Remaining -= Merged;
		}
		while (Remaining > 0)
		{
			const int32 StackCount = FMath::Min(Remaining, Info->ItemCountMax);
			Drops.Emplace(Item.ItemIDTag, StackCount);
			Remaining -= StackCount;
		}
	}
	ALxGroundLootActor::QueueDrops(this, Drops);
}

void ALxAICharacter::SetSpawnPoint(ALxAISpawnPointActor* InSpawnPoint)
{
	SpawnPoint = InSpawnPoint;
	if (auto* AI = Cast<ALxAIController>(GetController())) AI->RefreshDecisionSchedule();
	bSpawnedMonster = IsValid(InSpawnPoint);
	bBossSpawn = false;
	OnRep_SpawnPoint();
}

void ALxAICharacter::OnRep_SpawnPoint()
{
	FieldEncounter = {};
	if (const auto* Point = SpawnPoint.Get())
	{
		const bool bElite = Point->MonsterTypes.ContainsByPredicate([this](const FLxAISpawnMonsterType& Type)
		{
			return GetClass() == Type.BossCharacterClass.Get() && Type.BossCharacterClass != Type.NormalCharacterClass;
		});
		if (HasAuthority()) bBossSpawn = bElite || Point->BossTree != nullptr;
		FieldEncounter = FLxFieldEncounter::Resolve(Point->SpawnPointId, Point->GetWorldCenter() / 100.00, bElite, Point->BossTree != nullptr);
		if (FieldEncounter.Tier) bUsesMonsterWidgets = true;
	}
	RefreshMonsterBehaviorWidget();
}

FGameplayTag ALxAICharacter::GetQuestMonsterKind() const
{
	if (QuestMonsterKind.IsValid()) return QuestMonsterKind;
	// 旧蓝图从项目配置继承分类，新蓝图可直接在类默认值中指定。
	for (const UClass* Type = GetClass(); Type && Type != StaticClass(); Type = Type->GetSuperClass())
	{
		FString Tag;
		if (GConfig->GetString(TEXT("QuestMonsterKinds"), *Type->GetPathName(), Tag, GGameIni))
			return FGameplayTag::RequestGameplayTag(FName(*Tag), false);
	}
	const auto Id = GetCharacterIDTag();
	return Id.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("角色.怪物"))) ? Id : FGameplayTag();
}

void ALxAICharacter::RecordFieldKiller(AActor* Source)
{
	if (!HasAuthority() || (!FieldEncounter.Tier && !GetQuestMonsterKind().IsValid())) return;
	// 伙伴保留施术者身份，仅把野外击杀任务和经验记给当前队长。
	auto* Attacker = FLxCompanionCombat::ResolveSource(Source);
	const auto* Ally = Cast<ALxAICharacter>(Attacker);
	FieldKiller = Ally ? Ally->GetPartyLeader() : Cast<ALxPlayerCharacter>(Attacker);
	if (IsValid(Source) && !FieldKiller.IsValid()) FieldKiller = Cast<ALxPlayerCharacter>(Source->GetInstigator());

	if (!FieldEncounter.Tier) return;
	// 部分首领树只进入死亡状态，没有执行“死亡”指令。留出 2.00 秒演出时间后，
	// 仅为仍存活且生命归零的野外怪补走原生命周期，掉落、任务和经验仍统一结算一次。
	FTimerHandle DeathCheck;
	GetWorldTimerManager().SetTimer(DeathCheck, FTimerDelegate::CreateWeakLambda(this, [this, Point = SpawnPoint]()
	{
		auto* Attributes = FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (!Point.IsValid() || SpawnPoint != Point || !Attributes || !Attributes->IsCharacterAlive()) return;
		if (GetCurrentHealthRatio() <= 0.00f) Attributes->SetCharacterDead();
		else FieldKiller.Reset();
	}), 2.00f, false);
}

ALxAISpawnPointActor* ALxAICharacter::GetSpawnPoint() const
{
	return SpawnPoint.Get();
}

void ALxAICharacter::InitialCharacterInformation()
{
	const bool bFirstInitialization = !IsInitialized;
	Super::InitialCharacterInformation();
	RefreshPartyRange();
	if (bFirstInitialization && HasAuthority() && SpawnPoint.IsValid() && FieldEncounter.Level > 0)
	{
		const FGameplayTag Profession = SpawnPoint->GetFieldProfession();
		if (auto* Module = FindComponentByClass<ULxCharacterDataTransactionComponent>(); Module && Profession.IsValid())
			Module->GrantProfession(Profession, FieldEncounter.Level, false);
	}
	if (bFirstInitialization && HasAuthority() && !InitialEquipment.IsEmpty())
	{
		if (ULxCharacterDataTransactionComponent* Equipment = FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			for (const FGameplayTag& ItemTag : InitialEquipment)
			{
				ULxItemBase* Item = ULxItemBase::CreateItemObject(Equipment, FLxItemQuote(ItemTag, 1));
				if (!Item) continue;
				for (ULxItemSlotData* Slot : Equipment->GetEquipmentSlots())
				{
					if (Slot && !Slot->GetItem() && Slot->AcceptsItemType(Item) && Equipment->SetEquipmentItem(Slot, Item)) break;
				}
			}
		}
	}
	if (ULxCharacterDataTransactionComponent* EffectComponent = FindComponentByClass<ULxCharacterDataTransactionComponent>())
	{
		EffectComponent->OnCharacterDamageReceived.RemoveDynamic(this, &ALxAICharacter::HandleAIReceivedDamage);
		EffectComponent->OnCharacterDamageReceived.AddDynamic(this, &ALxAICharacter::HandleAIReceivedDamage);
	}
	BindCharacterInfoWidgets();
}

void ALxAICharacter::HandleAIReceivedDamage(const FLxDamageReceiveResult& DamageReceiveResult, AActor* AttackerActor)
{
	const float Damage = DamageReceiveResult.GetTotalDamageValue();
	const bool bValidDamage = !DamageReceiveResult.bIgnoredDamage && FMath::IsFinite(Damage) && Damage > 0.00f;
	if (bValidDamage && HasAuthority() && UsesMonsterDeath())
	{
		if (FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive())
			ULxGameplayAudioComponent::Emit(this, ELxGameplaySound::MonsterHurt);
		MulticastMonsterDamage(Damage, DamageReceiveResult.PresentationDamageType, DamageReceiveResult.bCriticalHit);
	}

	ALxAIController* AIController = Cast<ALxAIController>(GetController());
	if (!AIController)
	{
		return;
	}
	if (IsValid(AttackerActor) && AttackerActor != this && bValidDamage)
	{
		// 不依赖伤害感知的异步派发，保证低生命决策的这一轮已经有可用逃跑目标。
		AIController->ReportPerceivedTarget(AttackerActor, ELxAIPerceptionSource::Damage, true);
	}
	if (bValidDamage)
	{
		if (IsValid(AttackerActor) && AttackerActor != this)
			if (const auto* Area = DamageReceiveResult.DamageArea.Get()) AIController->NotifyAreaDamage(*Area);
		AIController->NotifyReceivedAttack();
	}
}

void ALxAICharacter::HandleAIAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot)
{
	RefreshCharacterInfoWidgetsHealth();
}

void ALxAICharacter::BindCharacterInfoWidgets()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!bMonsterWidgetsInitialized)
	{
		bMonsterWidgetsInitialized = true;
		bUsesMonsterWidgets = UsesMonsterDeath();
		TInlineComponentArray<UWidgetComponent*> Widgets(this);
		for (UWidgetComponent* Component : Widgets)
		{
			Component->InitWidget();
			if (ULxAICharacterInfoWidget* Widget = Cast<ULxAICharacterInfoWidget>(Component->GetUserWidgetObject()))
			{
				bUsesMonsterWidgets = true;
				Widget->SetHealthOnly();
				Component->SetWidgetSpace(EWidgetSpace::World);
				Component->SetRelativeScale3D(Component->GetRelativeScale3D() * 0.50f);
				MonsterHealthWidgets.Add(Component);
				Component->SetHiddenInGame(!bMonsterInfoVisible);
			}
		}
		if (bUsesMonsterWidgets && MonsterHealthWidgets.IsEmpty())
		{
			if (UWidgetComponent* Health = CreateMonsterWorldWidget(ULxAICharacterInfoWidget::StaticClass(), FIntPoint(120, 10), 0.50f))
			{
				Health->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
				const float HeightMeters = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / MonsterDisplayMetersToCentimeters + 0.15f;
				Health->SetWorldLocation(GetActorLocation() + FVector::UpVector * HeightMeters * MonsterDisplayMetersToCentimeters);
				Health->SetHiddenInGame(!bMonsterInfoVisible);
				MonsterHealthWidgets.Add(Health);
			}
		}
		RefreshMonsterBehaviorWidget();
		UpdateMonsterWorldWidgets(0.00f);
	}

	if (ULxCharacterDataTransactionComponent* AttributeComponent = FindComponentByClass<ULxCharacterDataTransactionComponent>())
	{
		AttributeComponent->OnAttributesUpdated.RemoveAll(this);
		AttributeComponent->OnAttributesUpdated.AddUObject(this, &ALxAICharacter::HandleAIAttributesChanged);
	}

	RefreshCharacterInfoWidgetsHealth();
}

void ALxAICharacter::RefreshCharacterInfoWidgetsHealth() const
{
	TInlineComponentArray<UWidgetComponent*> WidgetComponents(this);
	for (UWidgetComponent* WidgetComponent : WidgetComponents)
	{
		if (!IsValid(WidgetComponent))
		{
			continue;
		}

		WidgetComponent->InitWidget();
		if (ULxAICharacterInfoWidget* CharacterInfoWidget = Cast<ULxAICharacterInfoWidget>(WidgetComponent->GetUserWidgetObject()))
		{
			CharacterInfoWidget->UpdateAIHealthPercent(GetCurrentHealthRatio());
		}
	}
}

ELxAITargetRelation ALxAICharacter::ResolveBaseTargetRelation(const ALxBaseCharacter* InTargetCharacter) const
{
	if (!IsValid(InTargetCharacter) || InTargetCharacter == this)
	{
		return ELxAITargetRelation::Ignore;
	}

	const ULxCharacterDataTransactionComponent* SpecialAttributeComponent = FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!SpecialAttributeComponent)
	{
		return ELxAITargetRelation::Ignore;
	}

	switch (SpecialAttributeComponent->GetCharacterFactionRelation(InTargetCharacter))
	{
	case ELxCharacterFactionRelation::Friendly:
		return ELxAITargetRelation::Assist;
	case ELxCharacterFactionRelation::Hostile:
		return ELxAITargetRelation::Hostile;
	default:
		return ELxAITargetRelation::Ignore;
	}
}

float ALxAICharacter::GetCurrentHealthRatio() const
{
	const ULxCharacterDataTransactionComponent* AttributeComponent = FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const ULxCharacterDataTransactionComponent* AttributeSet = AttributeComponent;
	if (!AttributeSet)
	{
		return 1.0f;
	}

	FLxResourceAttributeData HealthAttribute;
	if (!AttributeSet->GetResourceAttribute(LxTag_Attribute_Resource_Health, HealthAttribute) || HealthAttribute.ValueLimit <= UE_SMALL_NUMBER)
	{
		return 1.0f;
	}
	return FMath::Clamp(HealthAttribute.Value / HealthAttribute.ValueLimit, 0.0f, 1.0f);
}
