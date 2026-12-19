#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"

/** 自动化用例专用的角色内部访问，避免在正式玩家类上公开模块指针。 */
struct FLxCharacterTestAccess
{
	/** 获取用于模拟瞄准输入的模块。 */
	static ULxPlayerAimModule* Aim(const ALxPlayerCharacter* Player)
	{
		const auto* Combat = Player ? Player->FindComponentByClass<ULxCharacterCombatManagementComponent>() : nullptr;
		return Combat ? Combat->AimModule.Get() : nullptr;
	}

	/** 获取用于模拟交互操作的会话。 */
	static ULxPlayerInteractionModule* Interaction(const ALxPlayerCharacter* Player)
	{
		return Player ? Player->GetPlayerInteractionComponent() : nullptr;
	}

	/** 校验制造模块的实际归属。 */
	static ULxManagedManufacturingModule* Manufacturing(const ALxPlayerCharacter* Player)
	{
		return Player ? Player->GetItemManufacturingComponent() : nullptr;
	}
};
#endif
