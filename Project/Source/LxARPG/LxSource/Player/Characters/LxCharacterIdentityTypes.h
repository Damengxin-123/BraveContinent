#pragma once

#include "CoreMinimal.h"
#include "LxCharacterIdentityTypes.generated.h"

/** 角色明确配置的性别；未配置时不根据名字或外观猜测。 */
UENUM(BlueprintType, meta=(DisplayName="角色性别"))
enum class ELxCharacterGender : uint8
{
	Unknown UMETA(DisplayName="未设置"),
	Male UMETA(DisplayName="男性"),
	Female UMETA(DisplayName="女性")
};
