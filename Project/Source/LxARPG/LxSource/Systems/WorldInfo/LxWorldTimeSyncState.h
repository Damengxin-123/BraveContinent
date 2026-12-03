#pragma once

#include "CoreMinimal.h"
#include "LxWorldTimeSaveData.h"
#include "LxWorldTimeSyncState.generated.h"

/** 主机发布的世界时钟锚点；时间单位为秒，网络数值保留两位小数。 */
USTRUCT()
struct FLxWorldTimeSyncState
{
	GENERATED_BODY()
	/** 主机地图的历法时间与基础流速。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="世界信息|联机", DisplayName="主机世界时间")
	FLxWorldTimeSaveData WorldTime;
	/** 采样时的服务器世界秒数，负数表示尚未收到有效快照。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="世界信息|联机", DisplayName="服务器采样秒数")
	double ServerWorldSeconds = -1.00;
	/** 已合并测试倍率、暂停和只读状态的实际推进速度。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="世界信息|联机", DisplayName="有效时间流速")
	double EffectiveTimeScale = 0.00;
	/** 主机手动暂停历法的状态。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="世界信息|联机", DisplayName="主机时间暂停")
	bool bPaused = false;
};
