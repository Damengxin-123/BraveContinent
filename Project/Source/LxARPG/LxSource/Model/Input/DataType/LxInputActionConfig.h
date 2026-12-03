#pragma once

#include "CoreMinimal.h"
#include "LxInputData.h"
#include "LxInputReceiveInterface.h"

class UInputAction;
class APlayerController;

namespace LxInputActionConfig
{
	/** 判断配置表中的操作是否可由玩家改键，排除视角、连续轴和显式锁定的操作。 */
	LXARPG_API bool IsUserRemappableAction(ELxInputActionID InputActionID);
	/** 仅接受键盘和鼠标的离散按键；Esc 保留给菜单和取消捕获使用。 */
	LXARPG_API bool IsSupportedUserKey(const FKey& Key);
	/** 按需补充冲刺与后撤的默认按键，保留数据表与玩家改键。 */
	LXARPG_API void EnsureDefaultMovementInputActions();
	/** 兼容旧模块的默认冲刺绑定入口。 */
	inline void EnsureDefaultSprintInputActionInfo() { EnsureDefaultMovementInputActions(); }
	LXARPG_API void ClearInputActionConfig();
	LXARPG_API void SetInputActionInfo(const FLxInputActionInfo& InInputActionInfo);

	LXARPG_API const FLxInputActionInfo* GetInputActionInfo(ELxInputActionID InInputActionID);
	LXARPG_API const TMap<ELxInputActionID, FLxInputActionInfo>& GetInputActionInfoMap();

	LXARPG_API FName GetInputActionName(ELxInputActionID InInputActionID);

	LXARPG_API void SetInputActionObject(ELxInputActionID InInputActionID, UInputAction* InInputAction);
	LXARPG_API ELxInputActionID GetInputActionIDByAction(const UInputAction* InInputAction);

	LXARPG_API void RegisterInputReceive(ELxInputActionID InInputActionID, TScriptInterface<ILxInputReceiveInterface> InRegisterObj);
	LXARPG_API void UnregisterInputReceive(ELxInputActionID InInputActionID, const UObject* InRegisterObj);

	LXARPG_API void SendInputEvent(ELxInputActionID InInputActionID, FLxInputValue& InInputValue, const APlayerController* SourcePlayerController);
}
