#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxCharacterComponentBase.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerMoveInputModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxPlayerControlComponent.generated.h"

/** 仅发布本地动作及其输入值。 */
DECLARE_MULTICAST_DELEGATE_TwoParams(FLxControlInput, ELxInputActionID, FLxInputValue);
/** 玩家输入源，接收器由各业务组件持有。 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), Blueprintable, DisplayName="玩家控制输入组件")
class LXARPG_API ULxPlayerControlComponent : public ULxCharacterComponentBase
{
	GENERATED_BODY()
public:
	/** 输入源的功能标识。 */
	virtual ELxCharacterFeature GetCharacterFeature() const override { return ELxCharacterFeature::PlayerInput; }
	/** 按动作去重注册。 */
	void Listen(ELxInputActionID Action);
	/** 只向本地控制的角色发布输入。 */
	virtual void HandleInputValue(ELxInputActionID Action, FLxInputValue Value) override;
	/** 解除全局输入监听。 */
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** 供业务模块订阅的输入事件。 */
	FLxControlInput OnInput;
private:
	/** 本组件注册过的动作。 */
	TSet<ELxInputActionID> Actions;
};
