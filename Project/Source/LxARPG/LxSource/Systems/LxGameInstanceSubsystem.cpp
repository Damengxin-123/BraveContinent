// Fill out your copyright notice in the Description page of Project Settings.


#include "LxGameInstanceSubsystem.h"
#include "DatabaseSystem/LxGameDataTablesManager.h"
#include "LxARPG/LxSource/Core/Tools/LxString.h"
#include "SettingSystem/LxGameSettings.h"
#include "StaticDataSystem/LxGlobalStaticDataManager.h"
#include "NavigationSystem/LxAINavigationRegistry.h"
#include "SaveSystem/LxSaveManager.h"
#include "SaveSystem/LxSaveComponentBase.h"
#include "WorldInfo/LxWorldInfoManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "MainMenu/LxAccountSyncSubsystem.h"

ULxGameInstanceSubsystem* ULxGameInstanceSubsystem::GetInstance(const UWorld* InWorldPtr)
{
	if (!InWorldPtr)
	{
		return nullptr;
	}
	if (UGameInstance* GI = InWorldPtr->GetGameInstance())
	{
		return GI->GetSubsystem<ULxGameInstanceSubsystem>();
	}
	return nullptr;
}

void ULxGameInstanceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LoadDataTables();
	InitializeGlobalStaticDataManager();
	AINavigationRegistry = NewObject<ULxAINavigationRegistry>(this, TEXT("AI导航注册表"));
	SaveManager = NewObject<ULxSaveManager>(this, TEXT("存档管理模块"));
	const ULxGameSettings* Settings = GetDefault<ULxGameSettings>();
	const FString& SaveSlot = IsRunningDedicatedServer() ? Settings->DedicatedWorldSaveSlot : Settings->SaveSlotName;
	SaveManager->Initialize(SaveSlot, Settings->SaveUserIndex);
	WorldInfoManager = NewObject<ULxWorldInfoManager>(this, TEXT("游戏世界信息管理器"));
	WorldInfoManager->Initialize(SaveManager);
	WorldTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ThisClass::HandleWorldBeginTearDown);
	LevelRemovedHandle = FWorldDelegates::PreLevelRemovedFromWorld.AddUObject(this, &ThisClass::HandleLevelRemovedFromWorld);
	RequestLoadSave();
}

void ULxGameInstanceSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(WorldTearDownHandle);
	FWorldDelegates::PreLevelRemovedFromWorld.Remove(LevelRemovedHandle);
	PerformSave(true);
	if (WorldInfoManager)
	{
		WorldInfoManager->Deinitialize();
		WorldInfoManager = nullptr;
	}
	SaveManager = nullptr;
	if (AINavigationRegistry)
	{
		AINavigationRegistry->Deinitialize();
		AINavigationRegistry = nullptr;
	}
	if (GlobalStaticDataManager)
	{
		GlobalStaticDataManager->Deinitialize();
		GlobalStaticDataManager = nullptr;
	}
	m_vGameDataManager = nullptr;

	Super::Deinitialize();
}

const ULxGameDataTablesManager* ULxGameInstanceSubsystem::GetGameDataManager() const
{
	return m_vGameDataManager;
}

bool ULxGameInstanceSubsystem::RequestLoadSave()
{
	// 账号模式由认证后的主菜单创建账号专属会话，禁止预加载旧单槽进度。
	if (!SaveManager || bSaveOperationInProgress || ULxAccountSyncSubsystem::IsLoginRequired())
	{
		return false;
	}
	TGuardValue<bool> OperationGuard(bSaveOperationInProgress, true);
	OnLoadSaveRequested.Broadcast();
	const bool bSuccess = SaveManager->LoadSave();
	OnLoadSaveFinished.Broadcast(bSuccess);
	return bSuccess;
}

bool ULxGameInstanceSubsystem::RequestSaveGame()
{
	return PerformSave(false);
}

bool ULxGameInstanceSubsystem::PerformSave(bool bCacheOnly)
{
	if (!SaveManager || SaveManager->IsReadOnly() || bSaveOperationInProgress)
	{
		return false;
	}
	TGuardValue<bool> OperationGuard(bSaveOperationInProgress, true);
	OnSaveGameRequested.Broadcast();
	const bool bSuccess = bCacheOnly ? SaveManager->SaveCachedData() : SaveManager->SaveAll();
	OnSaveGameFinished.Broadcast(bSuccess);
	return bSuccess;
}

void ULxGameInstanceSubsystem::HandleWorldBeginTearDown(UWorld* World)
{
	if (World && World->IsGameWorld() && World->GetGameInstance() == GetGameInstance() && SaveManager && !SaveManager->IsReadOnly())
	{
		SaveManager->CacheWorldBeforeCleanup(World);
		PerformSave(true);
	}
}

void ULxGameInstanceSubsystem::HandleLevelRemovedFromWorld(ULevel* Level, UWorld* World)
{
	if (World && World->IsGameWorld() && World->GetGameInstance() == GetGameInstance() && SaveManager && !SaveManager->IsReadOnly())
	{
		SaveManager->CacheWorldBeforeCleanup(World, Level);
	}
}

ULxGlobalStaticDataManager* ULxGameInstanceSubsystem::GetGlobalStaticDataManager() const
{
	return GlobalStaticDataManager;
}

void ULxGameInstanceSubsystem::SetSessionSaveManager(ULxSaveManager* InManager)
{
	if (InManager && !bSaveOperationInProgress)
	{
		SaveManager = InManager;
		if (WorldInfoManager) WorldInfoManager->Initialize(InManager);
		// 登录可能晚于关卡开始。让已运行的地图对象绑定账号地图档，后加载的对象仍由自身登记。
		UWorld* World = GetGameInstance()->GetWorld();
		if (World && World->IsGameWorld() && World->GetNetMode() != NM_Client)
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				AActor* Actor = *It;
				if (!Actor->HasActorBegunPlay() || !Actor->HasAuthority()) continue;
				TInlineComponentArray<ULxSaveComponentBase*> Components(Actor);
				for (ULxSaveComponentBase* Component : Components)
					if (Component->HasBegunPlay() && !Component->IsPlayerSaveComponent() && Component->GetSaveID().IsValid())
						Component->InitializeSaveComponent();
			}
	}
}

ULxAINavigationRegistry* ULxGameInstanceSubsystem::GetAINavigationRegistry() const
{
	return AINavigationRegistry;
}

void ULxGameInstanceSubsystem::InitializeGlobalStaticDataManager()
{
	GlobalStaticDataManager = NewObject<ULxGlobalStaticDataManager>(this, TEXT("全局静态数据管理器"));
	GlobalStaticDataManager->Initialize(m_vGameDataManager.Get());
}

void ULxGameInstanceSubsystem::LoadDataTables()
{
	// 创建表格管理器 GameDataTablesManagerObject
	if (const ULxGameSettings* Settings = GetDefault<ULxGameSettings>())
	{
		// 游戏实例创建时引擎模块已就绪，此时再加载表格蓝图及其玩法资产。
		if (UClass* ManagerClass = Settings->GameDataTablesManagerClass.LoadSynchronous())
		{
			m_vGameDataManager = NewObject<ULxGameDataTablesManager>(this, ManagerClass);
		}
		else
		{
			ERROR_TO_SCREEN("LoadDataTables error! GameDataTablesManagerClass is null!");
		}
	}
	
	if (m_vGameDataManager)
	{
		m_vGameDataManager->LoadDataTables();
	}
}
