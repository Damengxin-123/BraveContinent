#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "BCPlayerUISubsystem.generated.h"

class ABCCharacter;
class UBCStatusWidget;
class UBCCharacterPanelWidget;

/** 每个本地玩家拥有自己的根界面，避免跨世界或换角色时共享引用。 */
UCLASS(meta=(DisplayName="本地玩家界面服务"))
class BRAVECONTINENT_API UBCPlayerUISubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()
public:
	/** 创建或复用界面并绑定当前角色，重复调用不会创建多份。 */
	void AttachPlayer(APlayerController* Controller, ABCCharacter* Character);
	/** 控制器结束时释放根界面与订阅。 */
	void ReleasePlayer();
	/** 数据面板统一显示入口。 */
	void SetDetailsVisible(bool bVisible);
	/** 窗口打开后把键盘焦点交给角色面板。 */
	void FocusCharacterPanel();
	/** 本地玩家退出时回收界面。 */
	virtual void Deinitialize() override;
private:
	/** 常驻界面实例，布局由蓝图子类提供。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCStatusWidget> StatusWidget;
	/** 可交互的角色业务面板，布局由蓝图提供。 */
	UPROPERTY(Transient)
	TObjectPtr<UBCCharacterPanelWidget> CharacterPanel;
	/** 当前本地控制器，供首次打开时创建面板。 */
	TWeakObjectPtr<APlayerController> BoundController;
	/** 当前角色，延迟创建面板时也能立即查询数据。 */
	TWeakObjectPtr<ABCCharacter> BoundCharacter;
};
