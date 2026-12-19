#pragma once

#include "Engine/GameViewportClient.h"
#include "LocalRenderViewport.generated.h"

/** 在指定地图第一次绘制三维世界前完成本地渲染分块，沿用引擎原有的视口和界面流程。 */
UCLASS(Config=Engine,Transient,meta=(DisplayName="场景分块游戏视口"))
class MEADOWSCENES_API ULocalRenderViewport final : public UGameViewportClient
{
    GENERATED_BODY()
public:
    /** 在原生绘制入口检查当前世界的初始分块，等待时仍允许界面和流送更新。 */
    virtual void Draw(FViewport* InViewport,FCanvas* SceneCanvas) override;
private:
    /** 采用首帧分块的地图包名，不加载或引用地图资产。 */
    UPROPERTY(Config) TArray<FName> StartupGridMaps;
    /** 上一次检查的游戏世界，切图时重新准备。 */ TWeakObjectPtr<UWorld> CheckedWorld;
    /** 该世界是否已允许进入常规视口绘制。 */ bool Released=false;
    /** 该世界等待分块时跳过的三维绘制次数。 */ int32 HeldDraws=0;
};
