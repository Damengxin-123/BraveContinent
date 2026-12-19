#include "LxARPG.h"
#include "LxSource/Systems/DedicatedAccounts/LxDedicatedAccounts.h"
#include "Modules/ModuleManager.h"
#include "LxRoadLampsComponent.h"
#include "LxSource/World/MagicLamp/LxLampScheduleComponent.h"
#include "GameFramework/Actor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Development/LxSmokeTests.h"
#endif

/** 独立运行模块；BraveContinent 继续作为唯一主游戏模块。 */
class FLxARPGModule : public FDefaultModuleImpl
{
public:
    /** 编辑器开发构建允许显式启动隔离联机验收，普通游戏目标不依赖测试目录。 */
    virtual void StartupModule() override
    {
        FDefaultModuleImpl::StartupModule();
        LampClockHandle=ULxRoadLampsComponent::OnClockRequested().AddStatic(&BindLampClock);
#if WITH_DEV_AUTOMATION_TESTS
        LxSmokeTests::Initialize();
#endif
    }
    /** 热卸载时解除道路插件的调度入口。 */
    virtual void ShutdownModule() override
    {
        LxDedicatedAccounts::Stop();
        ULxRoadLampsComponent::OnClockRequested().Remove(LampClockHandle);
        FDefaultModuleImpl::ShutdownModule();
    }
private:
    /** 模块生命周期内的道路昼夜请求句柄。 */
    FDelegateHandle LampClockHandle;
    /** 每条道路保留一个渐变组件，昼夜切换由城市统一通知。 */
    static void BindLampClock(ULxRoadLampsComponent* Lamps)
    {
        AActor* Road=Lamps->GetOwner();
        auto* Schedule=NewObject<ULxLampScheduleComponent>(Road,NAME_None,RF_Transient);
        Road->AddInstanceComponent(Schedule);
        Schedule->OnBrightnessChanged.AddUObject(Lamps,&ULxRoadLampsComponent::SetBrightness);
        Schedule->RegisterComponent();
        Lamps->SetBrightness(Schedule->GetBrightnessAlpha());
    }
};
IMPLEMENT_MODULE(FLxARPGModule, LxARPG);
