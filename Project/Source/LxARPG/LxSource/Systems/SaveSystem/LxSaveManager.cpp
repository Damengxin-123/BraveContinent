#include "LxSaveManager.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Engine/Level.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "LxGameSaveData.h"
#include "LxSaveComponentBase.h"
#include "LxCharacterPresentation.h"
#include "LxSaveFile.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** 在组件指定的独立索引空间中查询记录，避免不同业务对象同标签时串档。 */
	bool HasSaveRecord(const ULxGameSaveData* Data, const FGameplayTag& SaveID, ELxSaveRecordType RecordType)
	{
		switch (RecordType)
		{
		case ELxSaveRecordType::Player:
			return Data->Players.Contains(SaveID);
		case ELxSaveRecordType::Interaction:
			return Data->Interactions.Contains(SaveID);
		case ELxSaveRecordType::AISpawnPoint:
			return Data->SpawnPoints.Contains(SaveID);
		default:
			return false;
		}
	}

}

void ULxSaveManager::Initialize(const FString& InSlotName, int32 InUserIndex)
{
	if (!bLoaded)
	{
		SlotName = InSlotName;
		UserIndex = FMath::Max(0, InUserIndex);
	}
}

bool ULxSaveManager::InitializeSession(const ULxGameSaveData* InData, FLxPersistSaveSession InWriter)
{
	if (bLoaded || !RegisteredComponents.IsEmpty() || !InData || !InWriter.IsBound()) return false;
	SaveData = DuplicateObject(InData, this);
	SessionWriter = MoveTemp(InWriter);
	bLoaded = true;
	OnSaveDataReady.Broadcast();
	return true;
}

bool ULxSaveManager::ReplaceSession(const ULxGameSaveData* InData, bool bRestoreWorld)
{
	if (!bReadOnly || !bLoaded || !SessionWriter.IsBound() || !InData) return false;
	// 切档前采集回滚快照；它只用于内存恢复，不提交到存档缓存或磁盘。
	TArray<TStrongObjectPtr<ULxGameSaveData>> RollbackData;
	TArray<TWeakObjectPtr<ULxSaveComponentBase>> RollbackComponents;
	if (bRestoreWorld)
	{
		for (const FRegisteredComponent& Entry : RegisteredComponents)
		{
			ULxSaveComponentBase* Component = Entry.Component.Get();
			if (!Component || Component->IsPlayerSaveComponent()) continue;
			TStrongObjectPtr<ULxGameSaveData> Snapshot(NewObject<ULxGameSaveData>(this));
			if (!Component->CaptureSaveData(Snapshot.Get())) return false;
			RollbackComponents.Add(Component);
			RollbackData.Add(MoveTemp(Snapshot));
		}
	}
	TStrongObjectPtr<ULxGameSaveData> PreviousData(SaveData);
	SaveData = DuplicateObject(InData, this);
	bDirty = false;
	bRestoreFailed = false;
	FailedCaptureComponents.Reset();
	const TArray<FRegisteredComponent> Components = RegisteredComponents;
	for (const FRegisteredComponent& Entry : Components)
	{
		ULxSaveComponentBase* Component = Entry.Component.Get();
		if (!Component) continue;
		if (Component->IsPlayerSaveComponent())
		{
			// 角色由新会话重新创建，不允许旧角色继续参与另一角色档的采集。
			Component->DetachFromSaveManager();
			UnregisterComponent(Component);
		}
		else if (bRestoreWorld && !Component->RestoreSessionState(SaveData))
		{
			bRestoreFailed = true;
			UE_LOG(LogTemp, Error, TEXT("地图单位原地恢复失败：%s。"), *Entry.SaveID.ToString());
		}
	}
	RegisteredComponents.RemoveAll([](const FRegisteredComponent& Entry) { return !Entry.Component.IsValid(); });
	if (bRestoreFailed)
	{
		for (int32 Index = 0; Index < RollbackComponents.Num(); ++Index)
		{
			if (ULxSaveComponentBase* Component = RollbackComponents[Index].Get())
			{
				if (!Component->RestoreSaveData(RollbackData[Index].Get()))
					UE_LOG(LogTemp, Error, TEXT("地图单位回滚失败：%s，继续保持只读保护。"), *Component->GetSaveID().ToString());
			}
		}
		SaveData = PreviousData.Get();
	}
	if (!bRestoreFailed) OnSaveDataReady.Broadcast();
	return !bRestoreFailed;
}

bool ULxSaveManager::LoadSave()
{
	if (bLoaded)
	{
		return true;
	}
	if (SlotName.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("存档加载失败：存档槽名称不能为空。"));
		return false;
	}
	if (UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
	{
		SaveData = Cast<ULxGameSaveData>(LxSaveFile::Read(SlotName, UserIndex));
		if (!SaveData || SaveData->FormatVersion != 1)
		{
			SaveData = nullptr;
			UE_LOG(LogTemp, Error, TEXT("存档加载失败：%s 损坏或版本不兼容，已禁止自动覆盖。"), *SlotName);
			return false;
		}
	}
	else
	{
		SaveData = NewObject<ULxGameSaveData>(this);
	}
	bLoaded = true;
	OnSaveDataReady.Broadcast();
	return true;
}

FString ULxSaveManager::GetRestoreFailureDescription() const
{
	TArray<FString> Reasons;
	if (bRestoreFailed) Reasons.Add(TEXT("地图切档恢复未完成"));
	for (const auto& Group : FailedRestoreRecords)
		for (const FGameplayTag& ID : Group.Value) Reasons.Add(ID.ToString());
	Reasons.Sort();
	return FString::Join(Reasons, TEXT("、"));
}

bool ULxSaveManager::SaveAll()
{
	if (bReadOnly || HasRestoreFailures()) return false;
	UWorld* PlayerWorld = GetWorld();
	if (!PlayerWorld) for (const FRegisteredComponent& Entry : RegisteredComponents)
		if (Entry.Component.IsValid()) { PlayerWorld = Entry.Component->GetWorld(); break; }
	if (PlayerWorld && !CachePlayerLocations(PlayerWorld)) return false;
	// 复制弱引用列表，避免业务回调注销组件时使遍历失效。
	const TArray<FRegisteredComponent> Components = RegisteredComponents;
	bool bCapturedAll = true;
	for (const FRegisteredComponent& Entry : Components)
	{
		if (!Entry.Component.IsValid())
		{
			FailedCaptureComponents.Add(Entry.Component);
			UE_LOG(LogTemp, Error, TEXT("对象存档采集失败：%s 的组件已失效，禁止保存不完整进度。"), *Entry.SaveID.ToString());
			bCapturedAll = false;
		}
		else if (!CacheComponent(Entry.Component.Get()))
		{
			bCapturedAll = false;
		}
	}
	return bCapturedAll && SaveCachedData();
}

bool ULxSaveManager::SaveCachedData()
{
	if (bReadOnly || HasRestoreFailures() || !bLoaded || !SaveData)
	{
		return false;
	}
	if (!FailedCaptureComponents.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("存档保存失败：仍有 %d 个对象未成功采集，保留磁盘原文件。"), FailedCaptureComponents.Num());
		return false;
	}
	OnCollectWorldInfo.Broadcast();
	if (!bDirty)
	{
		return true;
	}
	if (SessionWriter.IsBound() ? !SessionWriter.Execute(SaveData) : !LxSaveFile::Write(SaveData, SlotName, UserIndex))
	{
		UE_LOG(LogTemp, Error, TEXT("存档写入失败：%s，内存缓存仍然保留。"), *SlotName);
		return false;
	}
	bDirty = false;
	return true;
}

bool ULxSaveManager::RegisterComponent(ULxSaveComponentBase* Component)
{
	if (!bLoaded || !SaveData || !IsValid(Component) || !Component->GetOwner() || !Component->GetOwner()->HasAuthority()
		|| (bReadOnly && (!SessionWriter.IsBound() || Component->IsPlayerSaveComponent())))
	{
		return false;
	}
	const FGameplayTag ID = Component->GetSaveID();
	const ELxSaveRecordType RecordType = Component->GetSaveRecordType();
	if (!ID.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("存档对象 %s 没有配置ID标签，跳过注册。"), *GetNameSafe(Component->GetOwner()));
		return false;
	}
	RegisteredComponents.RemoveAll([](const FRegisteredComponent& Entry) { return !Entry.Component.IsValid(); });
	for (const FRegisteredComponent& Entry : RegisteredComponents)
	{
		if (Entry.Component == Component)
		{
			return Entry.SaveID == ID && Entry.RecordType == RecordType;
		}
		if (Entry.SaveID == ID && Entry.RecordType == RecordType)
		{
			UE_LOG(LogTemp, Error, TEXT("存档ID冲突：%s，拒绝注册 %s。请给每个对象配置唯一标签。"), *ID.ToString(), *GetNameSafe(Component->GetOwner()));
			return false;
		}
	}
	const bool bHasRecord = HasSaveRecord(SaveData, ID, RecordType);
	if (bHasRecord && !Component->RestoreSaveData(SaveData))
	{
		if (SessionWriter.IsBound()) FailedRestoreRecords.FindOrAdd(RecordType).Add(ID);
		UE_LOG(LogTemp, Error, TEXT("存档对象恢复失败：%s，保留已有记录且停止采集该对象。"), *ID.ToString());
		return false;
	}
	FRegisteredComponent& Entry = RegisteredComponents.AddDefaulted_GetRef();
	Entry.Component = Component;
	Entry.SaveID = ID;
	Entry.RecordType = RecordType;
	// 只解除当前身份的注册恢复失败，其他失败对象与切档事务保护继续保留。
	if (TSet<FGameplayTag>* FailedIDs = FailedRestoreRecords.Find(RecordType))
	{
		FailedIDs->Remove(ID);
		if (FailedIDs->IsEmpty()) FailedRestoreRecords.Remove(RecordType);
	}
	return true;
}

void ULxSaveManager::UnregisterComponent(ULxSaveComponentBase* Component)
{
	RegisteredComponents.RemoveAll([Component](const FRegisteredComponent& Entry) { return !Entry.Component.IsValid() || Entry.Component == Component; });
}

bool ULxSaveManager::CacheComponent(ULxSaveComponentBase* Component)
{
	if (bReadOnly || !bLoaded || !SaveData || !IsValid(Component))
	{
		return false;
	}
	const FRegisteredComponent* Entry = RegisteredComponents.FindByPredicate(
		[Component](const FRegisteredComponent& Candidate) { return Candidate.Component == Component; });
	if (!Entry)
	{
		return false;
	}
	// 业务回调可能注销组件，因此在回调前复制身份，不保留注册数组中的地址。
	const FGameplayTag SaveID = Entry->SaveID;
	const ELxSaveRecordType RecordType = Entry->RecordType;
	const TWeakObjectPtr<ULxSaveComponentBase> ComponentKey(Component);
	if (SaveID != Component->GetSaveID() || RecordType != Component->GetSaveRecordType())
	{
		FailedCaptureComponents.Add(ComponentKey);
		UE_LOG(LogTemp, Error, TEXT("对象存档采集失败：%s 的身份在注册后发生变化，保留此前缓存。"), *SaveID.ToString());
		return false;
	}
	// 先在独立快照中执行业务采集，避免回调先修改缓存再返回失败时污染原记录。
	TStrongObjectPtr<ULxGameSaveData> CapturedData(NewObject<ULxGameSaveData>(this));
	if (!Component->CaptureSaveData(CapturedData.Get())
		|| !HasSaveRecord(CapturedData.Get(), SaveID, RecordType))
	{
		FailedCaptureComponents.Add(ComponentKey);
		UE_LOG(LogTemp, Error, TEXT("对象存档采集失败：%s，保留此前缓存并禁止保存不完整进度。"), *SaveID.ToString());
		return false;
	}
	switch (RecordType)
	{
	case ELxSaveRecordType::Player:
		SaveData->Players.Add(SaveID, MoveTemp(CapturedData->Players.FindChecked(SaveID)));
		break;
	case ELxSaveRecordType::Interaction:
		SaveData->Interactions.Add(SaveID, MoveTemp(CapturedData->Interactions.FindChecked(SaveID)));
		break;
	case ELxSaveRecordType::AISpawnPoint:
		SaveData->SpawnPoints.Add(SaveID, MoveTemp(CapturedData->SpawnPoints.FindChecked(SaveID)));
		break;
	default:
		return false;
	}
	FailedCaptureComponents.Remove(ComponentKey);
	bDirty = true;
	return true;
}

bool ULxSaveManager::CacheWorldBeforeCleanup(UWorld* World, ULevel* Level)
{
	const TArray<FRegisteredComponent> Components = RegisteredComponents;
	bool bCapturedAll = bReadOnly || CachePlayerLocations(World, Level);
	for (const FRegisteredComponent& Entry : Components)
	{
		ULxSaveComponentBase* Component = Entry.Component.Get();
		if (Component && Component->GetWorld() == World && (!Level || (Component->GetOwner() && Component->GetOwner()->GetLevel() == Level)))
		{
			if (!CacheComponent(Component))
			{
				bCapturedAll = false;
			}
			UnregisterComponent(Component);
		}
	}
	return bCapturedAll;
}

bool ULxSaveManager::CacheWorldTime(const FLxWorldTimeSaveData& InTime)
{
	if (bReadOnly || HasRestoreFailures() || !bLoaded || !SaveData || !InTime.IsValid()) return false;
	if (SaveData->WorldTime.TotalGameSeconds != InTime.TotalGameSeconds || SaveData->WorldTime.TimeScale != InTime.TimeScale
		|| SaveData->WorldTime.WeatherSeed != InTime.WeatherSeed || SaveData->WorldTime.WeatherStart != InTime.WeatherStart)
	{
		SaveData->WorldTime = InTime;
		LxWeather::Evaluate(InTime.WeatherSeed, InTime.WeatherStart, InTime.TotalGameSeconds, SaveData->WeatherFronts);
		bDirty = true;
	}
	return true;
}

bool ULxSaveManager::CachePlayerLocation(APlayerController* Controller)
{
	if (bReadOnly || HasRestoreFailures() || !bLoaded || !SaveData || !Controller || !Controller->HasAuthority() || !Controller->GetPawn()) return false;
	const auto* Player = Cast<ALxPlayerController>(Controller); const bool bHost = LxWorldSave::IsHostController(Controller);
	const FGuid Index = Player ? Player->GetSessionCharacterIndex() : FGuid();
	FLxPlayerLogoutLocation Location;
	const APawn* Pawn = Controller->GetPawn();
	const auto* Rest = Pawn->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	const FTransform Transform = Rest ? Rest->GetStandingTransformForSave() : Pawn->GetActorTransform();
	if (!Location.Capture(Transform, LxCharacterPresentation::GetLevelPath(Controller->GetWorld()))
		|| !SaveData->WorldState.RecordPlayerLocation(Index, bHost, Location)) return false;
	bDirty = true; return true;
}

bool ULxSaveManager::CachePlayerLocations(UWorld* World, ULevel* Level)
{
	if (!World) return true;
	bool bSuccess = true;
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get(); APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (Pawn && Pawn->HasAuthority() && (!Level || Pawn->GetLevel() == Level)) bSuccess &= CachePlayerLocation(Controller);
	}
	return bSuccess;
}
