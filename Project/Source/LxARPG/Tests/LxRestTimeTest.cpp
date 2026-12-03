#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "LxSource/Systems/SaveSystem/LxGameSaveData.h"
#include "LxSource/Systems/SaveSystem/LxSaveManager.h"
#include "LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

/** 验证休息倍率不会叠加或写入存档，以及最后一人离座后恢复原流速。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxRestTimeTest, "BraveContinent.Interaction.RestTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxRestTimeTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	AActor* First = World->SpawnActor<AActor>();
	AActor* Second = World->SpawnActor<AActor>();
	World->SetBegunPlay(true);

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
	Instance->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#endif
