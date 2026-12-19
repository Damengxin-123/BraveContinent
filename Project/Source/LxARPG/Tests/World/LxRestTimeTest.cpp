#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "LxSource/Systems/WorldInfo/LxWorldScheduler.h"
#include "GameFramework/WorldSettings.h"
#include "LxSource/World/MagicLamp/LxLampScheduleComponent.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

/** 验证休息倍率不会叠加或写入存档，以及最后一人离座后恢复原流速。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxRestTimeTest, "BraveContinent.Interaction.RestTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxRestTimeTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	{
		TGuardValue<FString> Slot(GetMutableDefault<ULxGameSettings>()->SaveSlotName,
			TEXT("TimeTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
		Instance->InitializeStandalone();
	}
	UWorld* World = Instance->GetWorld();
	AActor* First = World->SpawnActor<AActor>();
	AActor* Second = World->SpawnActor<AActor>();
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (!World->HasBegunPlay()) World->GetWorldSettings()->NotifyBeginPlay();

	TStrongObjectPtr<ULxSaveManager> Saves(NewObject<ULxSaveManager>(Instance.Get()));
	TestTrue(TEXT("创建内存时钟存档"), Saves->InitializeSession(NewObject<ULxGameSaveData>(Saves.Get()),
		FLxPersistSaveSession::CreateLambda([](const ULxGameSaveData*) { return true; })));
	TStrongObjectPtr<ULxWorldInfoManager> Clock(NewObject<ULxWorldInfoManager>(Instance.Get()));
	Clock->Initialize(Saves.Get());
	const double InitialSeconds = Clock->GetWorldTime().TotalGameSeconds;
	const double BaseScale = Clock->GetWorldTime().TimeScale;

	TestTrue(TEXT("开启休息加速"), Clock->SetRestTimeAcceleration(First, true));
	Clock->Tick(1.00f);
	TestEqual(TEXT("休息时按基础流速的 500% 推进"), Clock->GetWorldTime().TotalGameSeconds, InitialSeconds + BaseScale * 5.00);
	TestTrue(TEXT("第二位玩家开启休息加速"), Clock->SetRestTimeAcceleration(Second, true));
	Clock->Tick(1.00f);
	TestEqual(TEXT("两个休息会话共用一个倍率"), Clock->GetWorldTime().TotalGameSeconds, InitialSeconds + BaseScale * 10.00);
	Clock->SetRestTimeAcceleration(First, false);
	Clock->SetRestTimeAcceleration(Second, false);
	Clock->Tick(1.00f);
	TestEqual(TEXT("全部退出后恢复基础流速"), Clock->GetWorldTime().TotalGameSeconds, InitialSeconds + BaseScale * 11.00);
	TestEqual(TEXT("基础流速保持可存档"), Clock->GetWorldTime().TimeScale, BaseScale);

	Clock->Deinitialize();

	// 用当前独立世界的实际时钟验证跳时、暂停和昼夜切换。
	auto* Global = Instance->GetSubsystem<ULxGameInstanceSubsystem>();
	Global->SetSessionSaveManager(Saves.Get());
	auto* Calendar = Global->GetWorldInfoManager();
	auto* Scheduler = World->GetSubsystem<ULxWorldScheduler>();
	Calendar->SetTimeOfDayHours(12.00);
	const double Noon = Calendar->GetWorldTime().TotalGameSeconds;
	Scheduler->Tick(0.10f);
	TestTrue(TEXT("统一入口只推进一次历法"), FMath::IsNearlyEqual(
		Calendar->GetWorldTime().TotalGameSeconds, Noon + 0.10 * BaseScale, 0.00001));
	Calendar->SetTimePaused(true);
	const double Paused = Calendar->GetWorldTime().TotalGameSeconds;
	Scheduler->Tick(0.10f);
	TestEqual(TEXT("暂停历法时不再推进"), Calendar->GetWorldTime().TotalGameSeconds, Paused);
	auto* Lamp = NewObject<ULxLampScheduleComponent>(First);
	Lamp->RegisterComponent();
	TestEqual(TEXT("白天新加载灯组保持关闭"), Lamp->GetBrightnessAlpha(), 0.00f);
	int32 Switches = 0;
	const auto Listener = Calendar->OnDayNightChanged.AddLambda([&] { ++Switches; });
	Calendar->SetTimeOfDayHours(18.00);
	Lamp->TickComponent(2.00f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("城市通知灯组渐亮"), Lamp->GetBrightnessAlpha(), 1.00f);
	Calendar->SetTimeOfDayHours(19.00);
	Calendar->SetTotalGameSeconds(Calendar->GetWorldTime().TotalGameSeconds + 3.00 * 86400.00);
	TestEqual(TEXT("夜间跨日跳时不会重放开关"), Switches, 1);
	Calendar->SetTimeOfDayHours(6.00);
	TestEqual(TEXT("清晨六点切回日间"), Switches, 2);
	Lamp->TickComponent(2.00f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("清晨渐灭并停止动画"), Lamp->GetBrightnessAlpha(), 0.00f);
	TestFalse(TEXT("灯组不再逐帧更新"), Lamp->IsComponentTickEnabled());
	Calendar->OnDayNightChanged.Remove(Listener);
	World->EndPlay(EEndPlayReason::Quit);
	Instance->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
