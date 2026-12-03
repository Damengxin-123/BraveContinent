#pragma once

#include "BraveContinentGameMode.h"
#include "CrowdPlaygroundGameMode.generated.h"

class UUserWidget;

/** 试玩关卡复用冒险角色和输入，并加载专用的性能监测界面。 */
UCLASS(Blueprintable, HideCategories = (Input, Movement, Collision, Rendering, HLOD),
	meta = (DisplayName = "群体试玩规则"))
class ACrowdPlaygroundGameMode : public ABraveContinentGameMode
{
	GENERATED_BODY()

protected:
	/** 本地玩家就绪后，实例化由蓝图布局的帧率界面。 */
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

	/** 由试玩规则蓝图指定的帧率界面类。 */
	UPROPERTY(EditDefaultsOnly, Category = "试玩界面", meta = (DisplayName = "帧率界面"))
	TSubclassOf<UUserWidget> FrameRateWidgetClass;
};
