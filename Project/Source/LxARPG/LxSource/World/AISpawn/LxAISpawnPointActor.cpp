#include "LxAISpawnPointActor.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxSource/World/InteractionObjects/LxChestInteractionActor.h"
#include "LxSource/World/InteractionObjects/LxInteractiveUnitComponent.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxSource/Model/Interaction/Logic/LxTreasureChestInteractionComponent.h"
#include "LxARPG/LxSource/World/Spawn/LxActorSpawnQueueSubsystem.h"
#include "LxFieldEncounter.h"
#include "LxARPG/LxSource/UI/Minimap/LxMinimapSubsystem.h"
#include "LxSource/World/AINavigation/LxAIPointActor.h"

#include "Components/ArrowComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "LxSource/Player/Controllers/LxAIController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "Misc/ScopeExit.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "Engine/GameInstance.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxAISpawnPointSaveComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxAISpawnPointSaveData.h"

namespace LxAISpawnPrivate
{
	/** 手动标记的测试营地沿用面板数量，并允许在编辑器中直接预览。 */
	const FName TestCampTag(TEXT("测试刷怪点"));

	/** 限制单点总数，避免错误配置或损坏存档引起无界创建。 */
	constexpr int32 MaximumPopulation = 4096;
	/** 每只怪物在碰撞阻挡时有限次重新选点。 */
	constexpr int32 PlacementAttempts = 12;

	/** 拒绝不能实例化的角色类，允许蓝图角色及其派生类型。 */
	bool IsSpawnableClass(const UClass* CharacterClass)
	{
		return IsValid(CharacterClass) && CharacterClass->IsChildOf(ALxAICharacter::StaticClass())
			&& !CharacterClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists);
	}

	/** 将编辑器中的百分比转为安全概率，非有限值视为禁用。 */
	double Probability(float Percent)
	{
		return FMath::IsFinite(Percent) ? FMath::Clamp(static_cast<double>(Percent) / 100.0, 0.0, 1.0) : 0.0;
	}
}

ALxAISpawnPointActor::ALxAISpawnPointActor()
{
	PrimaryActorTick.bCanEverTick = false;
	// 场景中的客户端副本使用模拟角色，避免非复制 Actor 在客户端也具有 Authority 而重复刷怪。
	bReplicates = true;
	SetReplicateMovement(false);
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("场景根"));
	SetRootComponent(SceneRoot);
	RangeMarker = CreateDefaultSubobject<USphereComponent>(TEXT("活动范围"));
	RangeMarker->SetupAttachment(SceneRoot);
	RangeMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RangeMarker->SetGenerateOverlapEvents(false);
	RangeMarker->bDrawOnlyIfSelected = false;
	RangeMarker->SetAbsolute(false, false, true);
	RangeMarker->SetLineThickness(3.0f);
	DirectionMarker = CreateDefaultSubobject<UArrowComponent>(TEXT("刷怪箭头"));
	DirectionMarker->SetupAttachment(SceneRoot);
	DirectionMarker->ArrowSize = 3.0f;
	DirectionMarker->ArrowLength = 140.0f;
	DirectionMarker->SetAbsolute(false, false, true);
	LabelMarker = CreateDefaultSubobject<UTextRenderComponent>(TEXT("刷怪标记"));
	LabelMarker->SetupAttachment(SceneRoot);
	LabelMarker->SetRelativeLocation(FVector(0.0, 0.0, 180.0));
	LabelMarker->SetAbsolute(false, false, true);
	LabelMarker->SetWorldSize(70.0f);
	LabelMarker->SetHorizontalAlignment(EHTA_Center);
	LabelMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SaveComponent = CreateDefaultSubobject<ULxAISpawnPointSaveComponent>(TEXT("刷怪存档"));
	RefreshMarker();
}

void ALxAISpawnPointActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshMarker();
}

void ALxAISpawnPointActor::RefreshMarker()
{
	// 专用服可能剔除用于预览的可视组件，刷怪逻辑只使用点位和范围数据。
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!IsValid(RangeMarker) || !IsValid(DirectionMarker) || !IsValid(LabelMarker)) return;

	RangeMarker->ShapeColor = MarkerColor;
	RangeMarker->SetSphereRadius(GetRangeRadiusCentimeters(), false);
	RangeMarker->MarkRenderStateDirty();
	DirectionMarker->SetArrowColor(MarkerColor);
	LabelMarker->SetTextRenderColor(MarkerColor);
	LabelMarker->SetText(FText::FromString(SpawnPointId.IsValid()
		? FString::Printf(TEXT("固定刷怪点\n%s"), *SpawnPointId.ToString()) : TEXT("固定刷怪点（未设置ID）")));
	for (USceneComponent* Marker : {static_cast<USceneComponent*>(RangeMarker),
		static_cast<USceneComponent*>(DirectionMarker), static_cast<USceneComponent*>(LabelMarker)})
	{
		Marker->SetVisibility(true);
		Marker->SetHiddenInGame(bHideMarkerInGame);
	}
}

FGameplayTag ALxAISpawnPointActor::GetFieldProfession() const
{
	for (const FName& Tag : Tags)
		if (Tag.ToString().StartsWith(TEXT("职业.怪物."))) return FGameplayTag::RequestGameplayTag(Tag, false);
	return {};
}

void ALxAISpawnPointActor::BeginPlay()
{
	Super::BeginPlay();
	RefreshMarker();
	const FVector CenterMeters = GetWorldCenter() / 100.00;
	const auto Field = FLxFieldEncounter::Resolve(SpawnPointId, CenterMeters);
	if (Field.Tier > 0)
	{
		if (auto* Map = GetWorld()->GetSubsystem<ULxMinimapSubsystem>())
			Map->SetFieldTitle(SpawnPointId.GetTagName(), CenterMeters, Field.GetRegionTitle());
		// 只调整新补充的群体，旧档已经记录的活怪及首领倒计时照常恢复。
		if (!BossTree && !ActorHasTag(LxAISpawnPrivate::TestCampTag))
		{
			BaseMonsterCount = FMath::Min(BaseMonsterCount, Field.Tier == 1 ? 3 : 4);
			CheckIntervalSeconds = FMath::Min(CheckIntervalSeconds, 180.00f);
		}
	}
	if (!HasAuthority()) return;
	if (!SpawnPointId.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("固定刷怪点 %s 未设置标签ID，本次运行不保存此点。"), *GetPathName());
	}
	CheckPopulation();
}

void ALxAISpawnPointActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Map = GetWorld()->GetSubsystem<ULxMinimapSubsystem>())
		Map->SetFieldTitle(SpawnPointId.GetTagName(), FVector::ZeroVector, FText::GetEmpty());
	if (auto* Scheduler = GetWorld()->GetSubsystem<ULxWorldScheduler>())
	{
		Scheduler->Cancel(PopulationTimer);
		Scheduler->Cancel(DecisionJob);
		Scheduler->Regions().Forget(HeatWatch);
	}
	HeatWatch = DecisionJob = PopulationTimer = 0;
	NextIdleDecision = 0.00;
	DecisionPeriod = 0.00;
	IdlePeriod = 0.10;
	DecisionMembers.Reset();
	if (SaveComponent)
	{
		SaveComponent->CacheSaveData();
		SaveComponent->DetachFromSaveManager();
	}
	bPopulationReady = false;
	PendingNewMonsters = 0;
	bSceneSpawnAllowed = false;
	NextScenePopulationCheckTime = 0.0;
	// 流式卸载与退出由所属关卡清理角色；手动删除点位时同步删除其怪物。
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		DestroyMonsters(SpawnedMonsters);
	}
	Super::EndPlay(EndPlayReason);
}

float ALxAISpawnPointActor::GetRangeRadiusCentimeters() const
{
	return FMath::IsFinite(RangeRadiusMeters) ? FMath::Max(0.0f, RangeRadiusMeters) * 100.0f : 0.0f;
}

bool ALxAISpawnPointActor::IsLivingMember(const ALxAICharacter* Character) const
{
	if (!IsValid(Character) || Character->IsActorBeingDestroyed() || Character->GetSpawnPoint() != this
		|| Character->GetWorld() != GetWorld() || Character->GetCurrentHealthRatio() <= 0.0f)
	{
		return false;
	}
	const ULxCharacterDataTransactionComponent* Attributes = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	return !Attributes || Attributes->IsCharacterAlive();
}

TArray<ALxAICharacter*> ALxAISpawnPointActor::GetLivingMonsters() const
{
	TArray<ALxAICharacter*> Result;
	for (const TWeakObjectPtr<ALxAICharacter>& WeakCharacter : SpawnedMonsters)
	{
		if (ALxAICharacter* Character = WeakCharacter.Get(); IsLivingMember(Character)) Result.Add(Character);
	}
	return Result;
}

int32 ALxAISpawnPointActor::GetCurrentMonsterCount() const
{
	return GetLivingMonsters().Num();
}

int32 ALxAISpawnPointActor::SelectMonsterTypeIndex(const TArray<FLxAISpawnMonsterType>& Types, float ChanceRoll)
{
	// 第 i 项首个命中的概率为 p_i * 前面各项失败概率之积。归一化后等价于跳过整轮未命中。
	TArray<double, TInlineAllocator<16>> Weights;
	double Remaining = 1.0;
	double Total = 0.0;
	for (const FLxAISpawnMonsterType& Type : Types)
	{
		const double Chance = LxAISpawnPrivate::IsSpawnableClass(Type.NormalCharacterClass)
			? LxAISpawnPrivate::Probability(Type.SpawnProbabilityPercent) : 0.0;
		const double Weight = Remaining * Chance;
		Weights.Add(Weight);
		Total += Weight;
		Remaining *= 1.0 - Chance;
	}
	if (Total <= 0.0 || !FMath::IsFinite(ChanceRoll)) return INDEX_NONE;
	double Cursor = FMath::Clamp(static_cast<double>(ChanceRoll), 0.0, 1.0) * Total;
	int32 LastEligible = INDEX_NONE;
	for (int32 Index = 0; Index < Weights.Num(); ++Index)
	{
		if (Weights[Index] <= 0.0) continue;
		LastEligible = Index;
		if (Cursor < Weights[Index]) return Index;
		Cursor -= Weights[Index];
	}
	return LastEligible;
}

void ALxAISpawnPointActor::TrackDecision(ALxAIController* Controller, bool bActive)
{
	auto* Queue = GetWorld() ? GetWorld()->GetSubsystem<ULxWorldScheduler>() : nullptr;
	if (!Queue) return;
	if (bActive) DecisionMembers.Add(Controller);
	else DecisionMembers.Remove(Controller);
	if (DecisionMembers.IsEmpty())
	{
		Queue->Cancel(DecisionJob);
		Queue->Regions().Forget(HeatWatch);
		DecisionJob = HeatWatch = 0;
		NextIdleDecision = 0.00;
		DecisionPeriod = 0.00;
		IdlePeriod = ULxWorldScheduler::Slice;
		return;
	}
	if (!bActive) return;
	if (!HeatWatch)
		HeatWatch = Queue->Regions().Watch(this, GetWorldCenter(), GetRangeRadiusCentimeters() / 100.00,
			FLxHeatChanged::CreateUObject(this, &ThisClass::OnHeatChanged));
	SetDecisionPeriod(ULxWorldScheduler::Slice);
}

void ALxAISpawnPointActor::SetDecisionPeriod(double Seconds)
{
	if (DecisionMembers.IsEmpty() || Seconds == DecisionPeriod) return;
	auto* Queue = GetWorld()->GetSubsystem<ULxWorldScheduler>();
	if (!Queue) return;
	if (DecisionJob) Queue->Change(DecisionJob, Seconds);
	else DecisionJob = Queue->Add(this, FSimpleDelegate::CreateUObject(this, &ThisClass::DispatchDecisions),
		Seconds, ELxWork::Critical);
	DecisionPeriod = Seconds;
}

void ALxAISpawnPointActor::OnHeatChanged(ELxHeat Heat)
{
	NextIdleDecision = 0.00;
	switch (Heat)
	{
	case ELxHeat::Near: IdlePeriod = ULxWorldScheduler::Slice; break;
	case ELxHeat::Normal: IdlePeriod = 0.50; break;
	case ELxHeat::Far: IdlePeriod = 2.00; break;
	case ELxHeat::Sleeping: IdlePeriod = 0.00; break;
	}
	// 升频立即排期；降频由下一轮检查所有成员，避免中断营地外的追击。
	if (IdlePeriod > 0.00 && (DecisionPeriod == 0.00 || DecisionPeriod > IdlePeriod))
		SetDecisionPeriod(IdlePeriod);
}

void ALxAISpawnPointActor::DispatchDecisions()
{
	const double Now = GetWorld()->GetTimeSeconds();
	// 同频时跟随组时钟；升频后仍按原相位检查空闲成员，避免帧长抖动造成跳轮。
	const bool bCheckIdle = IdlePeriod > 0.00 && (DecisionPeriod >= IdlePeriod || Now + UE_KINDA_SMALL_NUMBER >= NextIdleDecision);
	if (bCheckIdle)
	{
		if (NextIdleDecision <= 0.00 || DecisionPeriod >= IdlePeriod) NextIdleDecision = Now + IdlePeriod;
		else NextIdleDecision += IdlePeriod * (1.00 + FMath::FloorToDouble(FMath::Max(0.00, Now - NextIdleDecision) / IdlePeriod));
	}
	const auto Batch = DecisionMembers.Array();
	bool bUrgent = false;
	for (auto Weak : Batch)
	{
		ALxAIController* AI = Weak.Get();
		if (!AI || AI->DecisionPoint.Get() != this)
		{
			DecisionMembers.Remove(Weak);
			continue;
		}
		const bool bFast = AI->NeedsFastDecision();
		bUrgent |= bFast;
		if (bFast || bCheckIdle) AI->DispatchDecision(bFast);
	}
	if (DecisionMembers.IsEmpty()) TrackDecision(nullptr, false);
	else SetDecisionPeriod(bUrgent ? ULxWorldScheduler::Slice : IdlePeriod);
}

void ALxAISpawnPointActor::ScheduleNextCheck()
{
	if (!HasAuthority() || IsActorBeingDestroyed() || (!HasActorBegunPlay() && !IsActorBeginningPlay())) return;
	// 存档恢复受阻时按一秒重试，不必等待普通补怪的完整间隔。
	const bool bTestPreview = ActorHasTag(LxAISpawnPrivate::TestCampTag) && IsBossPreviewWithoutSave();
	const float Delay = BossTree || (!bPopulationReady && !bTestPreview) || !PendingPopulation.IsEmpty() || !CanSpawnNewMonsters() ? 1.00f
		: PendingNewMonsters > 0 ? 5.00f
		: FMath::IsFinite(CheckIntervalSeconds) ? FMath::Max(0.1f, CheckIntervalSeconds) : 600.00f;
	if (bManagedBySceneSpawner)
	{
		NextScenePopulationCheckTime = GetWorld()->GetTimeSeconds() + Delay;
		return;
	}
	auto* Scheduler = GetWorld()->GetSubsystem<ULxWorldScheduler>();
	Scheduler->Cancel(PopulationTimer);
	PopulationTimer = Scheduler->Add(this, FSimpleDelegate::CreateUObject(this, &ThisClass::CheckPopulation), Delay, ELxWork::Scene, false);
}

void ALxAISpawnPointActor::UpdateSceneSpawnPermission(bool bAllowed)
{
	if (!HasAuthority() || !bManagedBySceneSpawner || !HasActorBegunPlay() || IsActorBeingDestroyed()) return;
	if (bSceneSpawnAllowed != bAllowed)
	{
		bSceneSpawnAllowed = bAllowed;
		// 暂停时取消本轮剩余请求；恢复可见时继续遵守已经排定的数量检查时间。
		if (!bAllowed) PendingNewMonsters = 0;
	}
	if ((bAllowed || !bPopulationReady) && !bSpawnQueued && GetWorld()->GetTimeSeconds() >= NextScenePopulationCheckTime)
	{
		CheckPopulation();
	}
}

void ALxAISpawnPointActor::QueueSpawn()
{
	if (bSpawnQueued || !HasAuthority() || IsActorBeingDestroyed() || (!HasActorBegunPlay() && !IsActorBeginningPlay())
		|| (bManagedBySceneSpawner && !bSceneSpawnAllowed)) return;
	if (auto* Queue = GetWorld()->GetSubsystem<ULxActorSpawnQueueSubsystem>())
	{
		bSpawnQueued = Queue->Enqueue([Weak = TWeakObjectPtr<ALxAISpawnPointActor>(this)](UWorld&)
		{
			if (auto* Point = Weak.Get())
			{
				Point->bSpawnQueued = false;
				Point->ProcessQueuedSpawn();
			}
		});
		if (bSpawnQueued)
		{
			if (auto* Scheduler = GetWorld()->GetSubsystem<ULxWorldScheduler>()) Scheduler->Cancel(PopulationTimer);
		}
	}
}

bool ALxAISpawnPointActor::IsBossPreviewWithoutSave() const
{
	if ((!BossTree && !ActorHasTag(LxAISpawnPrivate::TestCampTag) && !SpawnPointId.ToString().StartsWith(TEXT("AI.刷怪点.勇者大陆."))) || !GetWorld() || GetWorld()->WorldType != EWorldType::PIE) return false;
	const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	const auto* Manager = Global ? Global->GetSaveManager() : nullptr;
	return Manager && Manager->IsReadOnly() && !Manager->IsSaveLoaded() && CanSpawnNewMonsters();
}

bool ALxAISpawnPointActor::CanSpawnNewMonsters() const
{
	if (!HasActiveSpawnQuest()) return false;
	if (bOnlySpawnAtNight)
	{
		const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld());
		const auto* Time = Global ? Global->GetWorldInfoManager() : nullptr;
		if (!Time || !Time->IsNightTime()) return false;
	}
	const ALxARPGGameMode* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>();
	const ULxMainMenuSubsystem* Menu = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULxMainMenuSubsystem>() : nullptr;
	if (Menu && Menu->IsEnteringGame()) return false;
	if (GetWorld()->WorldType == EWorldType::PIE && ActorHasTag(LxAISpawnPrivate::TestCampTag)) return true;
	return !Mode || !Mode->IsShowingMainMenu();
}

bool ALxAISpawnPointActor::HasActiveSpawnQuest() const
{
	if (!ActivationQuestSeriesId.IsValid() && !ActivationQuestId.IsValid()) return true;
	if (!ActivationQuestSeriesId.IsValid() || !ActivationQuestId.IsValid() || !GetWorld()) return false;

	// 仅对配置了任务的点检查附近角色，距离在世界坐标边界由米转换为厘米。
	constexpr double ActivationRadiusMeters = 75.00;
	const double RadiusSquared = FMath::Square(ActivationRadiusMeters * 100.00);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const auto* Player = Controller ? Cast<ALxPlayerCharacter>(Controller->GetPawn()) : nullptr;
		if (!Player || FVector::DistSquared2D(Player->GetActorLocation(), GetWorldCenter()) > RadiusSquared) continue;
		const auto* Data = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
		if (Data && Data->GetQuestState(ActivationQuestSeriesId, ActivationQuestId) == ELxQuestRuntimeState::InProgress)
			return true;
	}
	return false;
}

void ALxAISpawnPointActor::CheckPopulation()
{
	if (!HasAuthority() || !GetWorld() || (!HasActorBegunPlay() && !IsActorBeginningPlay())
		|| IsActorBeingDestroyed() || bUpdatingPopulation) return;
	if (!bManagedBySceneSpawner) RefreshMarker();
	if (!bPopulationReady)
	{
		// 有标签却无法恢复时保留旧档，待导航或存档管理器准备好后再次尝试。
		bPopulationReady = !SpawnPointId.IsValid() || (SaveComponent && SaveComponent->InitializeSaveComponent());
		if ((!bPopulationReady && !IsBossPreviewWithoutSave()) || bRestoredPopulation)
		{
			if (bPopulationReady && !PendingPopulation.IsEmpty()) QueueSpawn();
			else ScheduleNextCheck();
			return;
		}
	}
	if (bManagedBySceneSpawner && !bSceneSpawnAllowed) return;
	// 菜单背景同样可以兑现旧档；未完成前不参与普通概率补怪。
	if (!PendingPopulation.IsEmpty())
	{
		QueueSpawn();
		return;
	}
	if (PendingNewMonsters > 0)
	{
		if (CanSpawnNewMonsters()) QueueSpawn();
		else ScheduleNextCheck();
		return;
	}
	SpawnedMonsters.RemoveAll([](const TWeakObjectPtr<ALxAICharacter>& Character) { return !Character.IsValid(); });
	if (CanSpawnNewMonsters())
	{
		if (BossTree)
		{
			const double Now = GetWorld()->GetTimeSeconds();
			if (GetCurrentMonsterCount() > 0) bBossWasAlive = true;
			else
			{
				if (bBossWasAlive)
				{
					BossDueAt = Now + BossRespawnSeconds;
					bBossWasAlive = false;
				}
				if (Now >= BossDueAt) PendingNewMonsters = 1;
			}
		}
		else
		{
			const int32 TargetCount = FMath::Clamp(BaseMonsterCount, 0, LxAISpawnPrivate::MaximumPopulation);
			PendingNewMonsters = FMath::Max(0, TargetCount - GetCurrentMonsterCount());
		}
	}
	if (PendingNewMonsters > 0) QueueSpawn();
	else ScheduleNextCheck();
}

void ALxAISpawnPointActor::ProcessQueuedSpawn()
{
	if (!HasAuthority() || !HasActorBegunPlay() || IsActorBeingDestroyed()
		|| (bManagedBySceneSpawner && !bSceneSpawnAllowed)) return;
	if (!HasActiveSpawnQuest())
	{
		ScheduleNextCheck();
		return;
	}
	// 入队会清除检查定时器。预览切换到角色存档时，必须等存档就绪后重新入队。
	if (!bPopulationReady && !IsBossPreviewWithoutSave())
	{
		ScheduleNextCheck();
		return;
	}
	TGuardValue<bool> UpdatingGuard(bUpdatingPopulation, true);
	if (!PendingPopulation.IsEmpty())
	{
		if (SpawnSavedMonster() && !PendingPopulation.IsEmpty()) QueueSpawn();
		else ScheduleNextCheck();
		return;
	}
	if (PendingNewMonsters <= 0) return;
	if (CanSpawnNewMonsters())
	{
		const int32 TypeIndex = SelectMonsterTypeIndex(MonsterTypes, FMath::FRand());
		if (MonsterTypes.IsValidIndex(TypeIndex))
		{
			const FLxAISpawnMonsterType Type = MonsterTypes[TypeIndex];
			const auto Field = FLxFieldEncounter::Resolve(SpawnPointId, GetWorldCenter() / 100.00);
			const float Chance = Field.BossChance >= 0.00f ? Field.BossChance : LxAISpawnPrivate::Probability(Type.BossUpgradeProbabilityPercent);
			const bool bCanUpgrade = LxAISpawnPrivate::IsSpawnableClass(Type.BossCharacterClass);
			bool bBoss = bCanUpgrade && (BossTree || FMath::FRand() < Chance);
			if (Field.BossChance < 0.00f && Field.Tier && !BossTree && bCanUpgrade)
			{
				// 第一片草地不刷头目，其他群体至多一只；固定营地在有空位时优先补头目。
				const bool bHasElite = GetLivingMonsters().ContainsByPredicate([](const ALxAICharacter* Member)
				{
					return Member->GetFieldEncounter().bElite;
				});
				bBoss = Field.Level > 1 && !bHasElite && (Field.bEliteCamp || bBoss);
			}
			if (ALxAICharacter* Character = SpawnMonster(bBoss ? Type.BossCharacterClass : Type.NormalCharacterClass))
			{
				SpawnedMonsters.Add(Character);
				if (BossTree)
				{
					bBossWasAlive = true;
					BossDueAt = -1.00;
					if (IsValid(BossChest))
					{
						for (auto* Feature : BossChest->InteractionFunctions->GetInteractionFeatures())
						{
							if (auto* Chest = Cast<ULxTreasureChestInteractionComponent>(Feature))
							{
								Chest->ResetForBossSpawn();
								break;
							}
						}
					}
				}
				if (--PendingNewMonsters > 0) QueueSpawn();
				else ScheduleNextCheck();
				return;
			}
			// 导航暂未就绪或落点阻塞时保留本轮缺额，稍后重新排队。
			ScheduleNextCheck();
			return;
		}
	}
	// 无有效类型或当前已退出玩法时结束本轮检查。
	PendingNewMonsters = 0;
	ScheduleNextCheck();
}

ALxAICharacter* ALxAISpawnPointActor::SpawnMonster(TSubclassOf<ALxAICharacter> CharacterClass, FString* OutFailure, bool* bOutWaitingForNavigation)
{
	if (bOutWaitingForNavigation) *bOutWaitingForNavigation = false;
	if (!GetWorld() || !HasAuthority() || !LxAISpawnPrivate::IsSpawnableClass(CharacterClass)) return nullptr;
	const ALxAICharacter* Defaults = CharacterClass->GetDefaultObject<ALxAICharacter>();
	const bool bBossVariant = MonsterTypes.ContainsByPredicate([CharacterClass](const FLxAISpawnMonsterType& Type)
	{
		return Type.BossCharacterClass == CharacterClass && Type.NormalCharacterClass != CharacterClass;
	});
	const float Scale = BossTree || bBossVariant ? BossScale : 1.00f;
	const float HalfHeight = Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * Scale;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	ANavigationData* NavData = bSpawnOnNavigation && Navigation
		? Navigation->GetNavDataForProps(Defaults->GetNavAgentPropertiesRef(), GetWorldCenter()) : nullptr;
	if (bSpawnOnNavigation && !NavData)
	{
		if (bOutWaitingForNavigation) *bOutWaitingForNavigation = true;
		if (OutFailure) *OutFailure = TEXT("角色对应的导航数据尚未就绪");
		return nullptr;
	}
	int32 ProjectionFailures = 0, ReachabilityFailures = 0, SpawnFailures = 0, ValidationFailures = 0;
	for (int32 Attempt = 0; Attempt < LxAISpawnPrivate::PlacementAttempts; ++Attempt)
	{
		FVector Location = GetWorldCenter();
		if (bSpawnOnNavigation)
		{
			FNavLocation Center;
			FNavLocation Destination;
			if (!Navigation->ProjectPointToNavigation(Location, Center, FVector(100.0, 100.0, 500.0), NavData))
			{
				++ProjectionFailures;
				continue;
			}
			if (!Navigation->GetRandomReachablePointInRadius(Center.Location, GetRangeRadiusCentimeters(), Destination, NavData)
				|| FVector::DistSquared2D(Destination.Location, GetWorldCenter()) > FMath::Square(GetRangeRadiusCentimeters()))
			{
				++ReachabilityFailures;
				continue;
			}
			Location = Destination.Location;
		}
		else
		{
			const float Angle = FMath::FRand() * 2.0f * PI;
			const float Radius = FMath::Sqrt(FMath::FRand()) * GetRangeRadiusCentimeters();
			Location += FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0);
		}
		Location.Z += HalfHeight + 2.0f;
		const FTransform SpawnTransform(GetActorRotation(), Location, FVector(Scale));
		FActorSpawnParameters Parameters;
		Parameters.Owner = this;
		Parameters.OverrideLevel = GetLevel();
		Parameters.bDeferConstruction = true;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		ALxAICharacter* Character = GetWorld()->SpawnActor<ALxAICharacter>(CharacterClass, SpawnTransform, Parameters);
		if (!Character) { ++SpawnFailures; continue; }
		Character->SetSpawnPoint(this);
		if (BossTree && BossHome) Character->PerformanceHomePoint = BossHome;
		UGameplayStatics::FinishSpawningActor(Character, SpawnTransform);
		if (IsLivingMember(Character) && FVector::DistSquared2D(Character->GetActorLocation(), GetWorldCenter())
			<= FMath::Square(GetRangeRadiusCentimeters()) + UE_KINDA_SMALL_NUMBER) return Character;
		++ValidationFailures;
		DestroyMonsters({Character});
		// 本帧已经运行过一次角色初始化，下一次调度再尝试完整构造。
		break;
	}
	if (bOutWaitingForNavigation) *bOutWaitingForNavigation = bSpawnOnNavigation
		&& ProjectionFailures + ReachabilityFailures == LxAISpawnPrivate::PlacementAttempts;
	if (OutFailure) *OutFailure = FString::Printf(
		TEXT("落点尝试%d次：中心导航投射失败%d次，可达点失败%d次，碰撞或生成失败%d次，存活或范围检查失败%d次；中心（米）=(%.2f, %.2f, %.2f)"),
		ProjectionFailures + ReachabilityFailures + SpawnFailures + ValidationFailures,
		ProjectionFailures, ReachabilityFailures, SpawnFailures, ValidationFailures,
		GetWorldCenter().X / 100.0, GetWorldCenter().Y / 100.0, GetWorldCenter().Z / 100.0);
	return nullptr;
}


bool ALxAISpawnPointActor::SpawnSavedMonster()
{
	TArray<TWeakObjectPtr<ALxAICharacter>> PreviouslyColliding;
	if (bReplacingPopulation)
	{
		// 旧群体仅在首次尝试的落点检查期间暂时让出碰撞空间。
		for (const TWeakObjectPtr<ALxAICharacter>& WeakCharacter : SpawnedMonsters)
		{
			if (ALxAICharacter* Character = WeakCharacter.Get(); Character && Character->GetActorEnableCollision())
			{
				PreviouslyColliding.Add(WeakCharacter);
				Character->SetActorEnableCollision(false);
			}
		}
	}
	ON_SCOPE_EXIT
	{
		for (const TWeakObjectPtr<ALxAICharacter>& WeakCharacter : PreviouslyColliding)
			if (ALxAICharacter* Character = WeakCharacter.Get()) Character->SetActorEnableCollision(true);
	};

	FLxAISpawnPopulationEntry& Entry = PendingPopulation[0];
	FString Failure;
	bool bWaitingForNavigation = false;
	ALxAICharacter* Character = SpawnMonster(Entry.CharacterClass.LoadSynchronous(), &Failure, &bWaitingForNavigation);
	if (!Character)
	{
		if (bWaitingForNavigation)
		{
			UE_LOG(LogTemp, Verbose, TEXT("刷怪点等待导航：%s，角色=%s；%s。待生成数量完整保留。"),
				*SpawnPointId.ToString(), *Entry.CharacterClass.ToString(), *Failure);
		}
		else
		{
			bPendingPopulationFailed = true;
			UE_LOG(LogTemp, Warning, TEXT("刷怪点角色恢复失败：%s，角色=%s；%s。禁止提交不完整存档。"),
				*SpawnPointId.ToString(), *Entry.CharacterClass.ToString(), *Failure);
		}
		return false;
	}
	if (bReplacingPopulation)
	{
		DestroyMonsters(SpawnedMonsters);
		SpawnedMonsters.Reset();
		bReplacingPopulation = false;
	}
	SpawnedMonsters.Add(Character);
	if (--Entry.Count == 0) PendingPopulation.RemoveAt(0);
	if (PendingPopulation.IsEmpty()) bPendingPopulationFailed = false;
	return true;
}

void ALxAISpawnPointActor::DestroyMonsters(const TArray<TWeakObjectPtr<ALxAICharacter>>& Characters)
{
	for (const TWeakObjectPtr<ALxAICharacter>& WeakCharacter : Characters)
	{
		if (ALxAICharacter* Character = WeakCharacter.Get(); IsValid(Character) && Character->GetSpawnPoint() == this)
		{
			AController* Controller = Character->GetController();
			Character->SetSpawnPoint(nullptr);
			Character->Destroy();
			if (IsValid(Controller)) Controller->Destroy();
		}
	}
}

bool ALxAISpawnPointActor::CapturePopulation(FLxAISpawnPointSaveRecord& OutRecord) const
{
	if (!HasAuthority() || bUpdatingPopulation || bPendingPopulationFailed) return false;
	FLxAISpawnPointSaveRecord Record;
	Record.SaveID = SpawnPointId;
	Record.Population = PendingPopulation;
	if (BossTree && GetCurrentMonsterCount() == 0)
		Record.BossWaitSeconds = bBossWasAlive ? BossRespawnSeconds :
			(BossDueAt >= 0.00 ? FMath::Max(0.00, BossDueAt - GetWorld()->GetTimeSeconds()) : -1.00);
	if (bReplacingPopulation)
	{
		// 新档恢复前，旧群体仍在场景中，但它们不属于本次存档。
		OutRecord = MoveTemp(Record);
		return true;
	}
	for (ALxAICharacter* Character : GetLivingMonsters())
	{
		const TSoftClassPtr<ALxAICharacter> CharacterClass(Character->GetClass());
		FLxAISpawnPopulationEntry* Entry = Record.Population.FindByPredicate(
			[&CharacterClass](const FLxAISpawnPopulationEntry& Item) { return Item.CharacterClass == CharacterClass; });
		if (!Entry)
		{
			Entry = &Record.Population.AddDefaulted_GetRef();
			Entry->CharacterClass = CharacterClass;
		}
		++Entry->Count;
	}
	OutRecord = MoveTemp(Record);
	return true;
}

bool ALxAISpawnPointActor::RestorePopulation(const FLxAISpawnPointSaveRecord& Record)
{
	if (!HasAuthority() || !GetWorld() || bUpdatingPopulation || Record.SaveID != SpawnPointId) return false;
	TGuardValue<bool> UpdatingGuard(bUpdatingPopulation, true);
	int64 Total = 0;
	for (const FLxAISpawnPopulationEntry& Entry : Record.Population)
	{
		Total += Entry.Count;
		if (Entry.Count < 0 || Total > LxAISpawnPrivate::MaximumPopulation || Entry.CharacterClass.IsNull())
		{
			UE_LOG(LogTemp, Warning, TEXT("刷怪点恢复拒绝：%s，存档数量或角色路径无效。"), *SpawnPointId.ToString());
			return false;
		}
		UClass* CharacterClass = Entry.CharacterClass.LoadSynchronous();
		if (!LxAISpawnPrivate::IsSpawnableClass(CharacterClass))
		{
			UE_LOG(LogTemp, Warning, TEXT("刷怪点恢复拒绝：%s，角色类不可实例化：%s。"), *SpawnPointId.ToString(), *Entry.CharacterClass.ToString());
			return false;
		}
	}
	bBossWasAlive = BossTree && Total > 0;
	BossDueAt = BossTree && Record.BossWaitSeconds >= 0.00f ? GetWorld()->GetTimeSeconds() + Record.BossWaitSeconds : -1.00;
	PendingPopulation = Record.Population;
	PendingPopulation.RemoveAll([](const FLxAISpawnPopulationEntry& Entry) { return Entry.Count == 0; });
	PendingNewMonsters = 0;
	bPendingPopulationFailed = false;
	bRestoredPopulation = true;
	bReplacingPopulation = !PendingPopulation.IsEmpty() && !SpawnedMonsters.IsEmpty();
	if (PendingPopulation.IsEmpty())
	{
		DestroyMonsters(SpawnedMonsters);
		SpawnedMonsters.Reset();
		ScheduleNextCheck();
	}
	else
	{
		QueueSpawn();
	}
	return true;
}
