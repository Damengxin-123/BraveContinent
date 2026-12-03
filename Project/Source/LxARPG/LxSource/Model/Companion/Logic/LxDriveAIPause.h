#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"

class AAIController;
class APawn;
class UBrainComponent;
class UPathFollowingComponent;

/** 服务端临时交出 AI 控制权，保留控制器、行为树实例和仍有效的导航请求。 */
struct LXARPG_API FLxDriveAIPause
{
	/** 暂停当前控制器。同一次驾驶中控制器发生变化时也可以再次调用。 */
	void Pause(AActor* DrivenActor);

	/** 只释放本次驾驶取得的暂停状态。 */
	void Resume();

private:
	/** 驾驶期间原控制器所控制的对象。 */
	TWeakObjectPtr<APawn> DrivenPawn;
	/** 暂停的控制器，不延长对象生命周期。 */
	TWeakObjectPtr<AAIController> Controller;
	/** 由本次驾驶暂停的引擎行为树。 */
	TWeakObjectPtr<UBrainComponent> Brain;
	/** 由本次驾驶暂停的导航组件。 */
	TWeakObjectPtr<UPathFollowingComponent> Path;
	/** 只恢复同一条导航请求。 */
	FAIRequestID MoveId;
	/** 驾驶前是否开启控制器逐帧更新。 */
	bool bRestoreControllerTick = false;
};
