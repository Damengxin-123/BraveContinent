#if WITH_DEV_AUTOMATION_TESTS
#include "LxSource/Systems/WorldInfo/LxLocalWeather.h"
#include "Misc/AutomationTest.h"

/** 验证同一存档时刻可重建移动云带，外海始终保持晴朗。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLxLocalWeatherTest,"BraveContinent.World.LocalWeather",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLxLocalWeatherTest::RunTest(const FString& Parameters)
{
	TArray<FLxWeatherFront> First, Later, Restored;
	LxWeather::Evaluate(12345,28800.00,28800.00,First);
	TestTrue(TEXT("开始时渐入"),First.Num()==1 && First[0].Strength.Cloud==0.00f);
	LxWeather::Evaluate(12345,28800.00,31500.00,Later);
	LxWeather::Evaluate(12345,28800.00,31500.00,Restored);
	if (!TestTrue(TEXT("恢复活动天气区域"),Later.Num()>0 && Later.Num()==Restored.Num())) return false;
	TestTrue(TEXT("云团已移动"),!First.IsEmpty() && First[0].Center!=Later[0].Center);
	TestEqual(TEXT("冻结重载后云团中心"),Later[0].Center,Restored[0].Center);
	TestEqual(TEXT("冻结重载后云量"),Later[0].Strength.Cloud,Restored[0].Strength.Cloud);
	TestTrue(TEXT("云团中心有云"),LxWeather::Sample(Later,Later[0].Center).Cloud>0.00f);
	TestEqual(TEXT("远海无云"),LxWeather::Sample(Later,FVector2D(-50000,-50000)).Cloud,0.00f);
	return true;
}
#endif
