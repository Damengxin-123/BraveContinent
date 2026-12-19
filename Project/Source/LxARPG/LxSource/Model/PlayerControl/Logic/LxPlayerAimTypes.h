#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillCastContext.h"
#include "LxPlayerAimTypes.generated.h"

/** 玩家瞄准状态变化事件。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxPlayerAimingStateChanged, bool);

/** 玩家瞄准结果，记录准星检测点和技能从释放点出发的真实方向。 */
USTRUCT(BlueprintType, DisplayName="玩家瞄准结果")
struct FLxPlayerAimResult
{
	GENERATED_BODY()

	/** 相机准星射线起点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="相机射线起点")
	FVector CameraRayStart = FVector::ZeroVector;

	/** 相机准星射线方向。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="相机射线方向")
	FVector CameraRayDirection = FVector::ForwardVector;

	/** 准星检测得到的世界位置，未命中时为最大瞄准距离处。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="瞄准位置")
	FVector AimLocation = FVector::ZeroVector;

	/** 技能实际释放点，通常来自角色手部、武器 Socket 或角色前方偏移。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="技能释放点")
	FVector ReleaseLocation = FVector::ZeroVector;

	/** 技能从释放点指向瞄准位置的真实移动方向。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="技能方向")
	FVector SkillDirection = FVector::ForwardVector;

	/** 准星检测命中的对象。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="瞄准目标")
	TObjectPtr<AActor> TargetActor = nullptr;

	/** 准星检测是否命中了阻挡物。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="玩家|瞄准", DisplayName="命中阻挡")
	bool bBlockingHit = false;
};

/** 玩家技能释放点或技能方向发生变化时广播最新瞄准结果。 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnLxPlayerAimResultChanged, const FLxPlayerAimResult&);
