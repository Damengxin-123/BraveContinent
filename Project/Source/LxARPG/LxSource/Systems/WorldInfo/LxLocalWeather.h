#pragma once
#include "CoreMinimal.h"
#include "LxLocalWeather.generated.h"

/** 指定地点实际接收到的风、云、降水与闪电。 */
USTRUCT(BlueprintType, meta=(DisplayName="局部天气"))
struct LXARPG_API FLxLocalWeather
{
	GENERATED_BODY()
	/** 水平风速（米每秒）。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="水平风速（米每秒）")
	FVector2D Wind = FVector2D::ZeroVector;
	/** 云量。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="云量")
	float Cloud = 0.00f;
	/** 雨强。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="雨强")
	float Rain = 0.00f;
	/** 雪强。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="雪强")
	float Snow = 0.00f;
	/** 闪电亮度。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="闪电亮度")
	float Lightning = 0.00f;
	/** 雷雨前沿的持续强度，不依赖两次闪电之间的瞬时亮度。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="雷暴强度")
	float Thunderstorm = 0.00f;
};

/** 世界快照中的活动天气区域，位置以米计。 */
USTRUCT(BlueprintType, meta=(DisplayName="天气区域"))
struct LXARPG_API FLxWeatherFront
{
	GENERATED_BODY()
	/** 区域中心（米）。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="区域中心（米）")
	FVector2D Center = FVector2D::ZeroVector;
	/** 云团半径（米）。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="云团半径（米）")
	float Radius = 0.00f;
	/** 港区降水使用陆海遮罩。 */
	UPROPERTY(SaveGame)
	bool bHarbor = false;
	/** 主关卡体积云底标高。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="云底标高（米）")
	float CloudHeight = 0.00f;
	/** 地形采样得到的参考标高，供远处地表尚未流送时放置水雾。 */
	float TerrainHeightMeters = 0.00f;
	/** 中心天气。 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="世界信息|天气", DisplayName="中心天气")
	FLxLocalWeather Strength = {};
};

/** 依据世界标识与历法锚点重建当前活动区域，支持暂停及跨天跳时。 */
namespace LxWeather
{
	/** 输出此刻的移动天气区域。 */
	void Evaluate(int32 Seed, double StartSeconds, double Now, TArray<FLxWeatherFront>& Out);
	/** 在指定世界米制坐标混合活动区域。 */
	FLxLocalWeather Sample(TConstArrayView<FLxWeatherFront> Fronts, FVector2D LocationMeters);
}
