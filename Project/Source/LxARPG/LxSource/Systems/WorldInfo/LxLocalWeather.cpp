#include "LxLocalWeather.h"

namespace
{
	/** 来自正式地形高程的安全陆地区域，圆盘内始终高于海平面。 */
	const FVector4 Sites[] = {
// 白石城中心的内陆街区，活动圆盘完整位于海岸以内。
		FVector4{290.00, -2940.00, 110.00, 111.00},
#include "LxWeatherLand.inl"
	};

	/** 在连续区间内平滑从零升至一。 */
	double Ramp(double Start, double End, double Value)
	{
		const double T = FMath::Clamp((Value - Start) / (End - Start), 0.00, 1.00);
		return T*T*(3.00-2.00*T);
	}
	/** 在白石城实际岸线内平滑裁剪降水；保留城区之外的海面。 */
	double HarborLandWeight(FVector2D Position)
	{
		static constexpr const char* Rows[] = {
#include "LxHarborWeatherLand.inl"
		};
		const FVector2D Grid = (Position-FVector2D(-510.00,-3740.00))/20.00;
		const int32 X = FMath::FloorToInt(Grid.X), Y = FMath::FloorToInt(Grid.Y);
		if (X < 0 || Y < 0 || X >= 80 || Y >= 80) return 0.00;
		const double U = Ramp(0.00,1.00,Grid.X-X), V = Ramp(0.00,1.00,Grid.Y-Y);
		return FMath::Lerp(FMath::Lerp(double(Rows[Y][X]-'0'),double(Rows[Y][X+1]-'0'),U),
			FMath::Lerp(double(Rows[Y+1][X]-'0'),double(Rows[Y+1][X+1]-'0'),U),V);
	}
}

void LxWeather::Evaluate(int32 Seed, double StartSeconds, double Now, TArray<FLxWeatherFront>& Out)
{
	Out.Reset();
	if (!Seed || Now < StartSeconds) return;
	constexpr double Interval = 2400.00;
	const double Elapsed = Now - StartSeconds;
	const int64 Latest = static_cast<int64>(FMath::Min(1.0e15, FMath::FloorToDouble(Elapsed / Interval)));
	for (int64 Slot = FMath::Max<int64>(0, Latest - 4); Slot <= Latest; ++Slot)
	{
		FRandomStream Random(HashCombine(GetTypeHash(Seed), GetTypeHash(Slot)));
		const FVector4 Site = Sites[Slot % 16 == 0 ? 0 : Random.RandRange(0, UE_ARRAY_COUNT(Sites)-1)];
		const double Lifetime = Random.FRandRange(6000.00f, 9600.00f);
		const double Age = (Elapsed - Slot*Interval) / Lifetime;
		if (Age < 0.00 || Age >= 1.00) continue;
		const double Angle = Random.FRandRange(0.00f, 2.00f*PI);
		const FVector2D Heading(FMath::Cos(Angle), FMath::Sin(Angle));
		const double Peak = Random.FRandRange(0.40f, 1.00f);
		const double BirthDay = FMath::Fmod((StartSeconds+Slot*Interval)/86400.00, 360.00);
		const int32 Season = static_cast<int32>(BirthDay/90.00);
		const double Blend = Ramp(80.00, 90.00, FMath::Fmod(BirthDay,90.00));
		constexpr double Wet[] = {0.76,0.83,0.34,0.65};
		constexpr double Snow[] = {0.08,0.00,0.03,0.90};
		constexpr double Storm[] = {0.22,0.65,0.10,0.06};
		const int32 Next = (Season+1)%4;
		const bool bWet = Random.FRand() < FMath::Lerp(Wet[Season],Wet[Next],Blend);
		const bool bSnow = Random.FRand() < FMath::Lerp(Snow[Season],Snow[Next],Blend);
		const bool bStorm = Random.FRand() < FMath::Lerp(Storm[Season],Storm[Next],Blend);
		const double Cloud = Peak*Ramp(0.00,0.22,Age)*(1.00-Ramp(0.72,1.00,Age));
		const double Precip = bWet ? Peak*Ramp(0.25,0.43,Age)*(1.00-Ramp(0.67,0.88,Age)) : 0.00;
		FLxWeatherFront& Front = Out.AddDefaulted_GetRef();
		// 横向弧度模拟风向缓慢转变，整条轨迹连同外缘均留在陆地圆盘内。
		const FVector2D Side(-Heading.Y,Heading.X);
		const double Bend = Random.FRandRange(-0.18f,0.18f);
		const double Travel = Age*PI;
		Front.Center = FVector2D(Site.X,Site.Y) + Site.Z*(Heading*((Age-0.50)*1.08) + Side*(Bend*FMath::Sin(Travel)));
		const FVector2D WindHeading = (Heading*1.08 + Side*(Bend*PI*FMath::Cos(Travel))).GetSafeNormal();
		Front.bHarbor = Site == Sites[0];
		Front.Radius = Front.bHarbor ? 690.00f : Site.Z*0.45;
		Front.CloudHeight = 10000.00f;
		Front.TerrainHeightMeters = Front.bHarbor ? 6.00f : Site.W-95.00;
		Front.Strength.Cloud = Cloud;
		// 云团仍由高空风平流；地面降雨可处于静风、微风或强风中。
		const double SurfaceWindFactor = bWet ? Ramp(0.30,0.75,Random.FRand()) : 1.00;
		Front.Strength.Wind = WindHeading*(SurfaceWindFactor*Cloud*(3.00+Peak*8.00));
		Front.Strength.Rain = bSnow ? 0.00 : Precip;
		Front.Strength.Snow = bSnow ? Precip : 0.00;
		if (bStorm && bWet && !bSnow && Age > 0.15 && Age < 0.68)
			Front.Strength.Thunderstorm = static_cast<float>(Precip);
		const double Pulse = FMath::Fmod(Age*Lifetime, 640.00);
		if (bStorm && bWet && Age > 0.15 && Age < 0.68)
			Front.Strength.Lightning = Cloud * Ramp(0.00,5.00,Pulse)*(1.00-Ramp(5.00,24.00,Pulse));
	}
}

FLxLocalWeather LxWeather::Sample(TConstArrayView<FLxWeatherFront> Fronts, FVector2D LocationMeters)
{
	FLxLocalWeather Result;
	for (const FLxWeatherFront& Front : Fronts)
	{
		if (Front.Radius <= 0.00f) continue;
		const double Distance = FVector2D::Distance(Front.Center,LocationMeters)/Front.Radius;
		if (Distance >= 1.00) continue;
		const double Land = Front.bHarbor ? HarborLandWeight(LocationMeters) : 1.00;
		const double Cover = Land*(1.00-Ramp(0.20,1.00,Distance));
		const double Wet = Land*(1.00-Ramp(0.10,0.78,Distance));
		Result.Cloud = FMath::Max(Result.Cloud, float(Front.Strength.Cloud*Cover));
		Result.Rain = FMath::Max(Result.Rain, float(Front.Strength.Rain*Wet));
		Result.Snow = FMath::Max(Result.Snow, float(Front.Strength.Snow*Wet));
		Result.Lightning = FMath::Max(Result.Lightning, float(Front.Strength.Lightning*Cover));
		Result.Thunderstorm = FMath::Max(Result.Thunderstorm, float(Front.Strength.Thunderstorm*Wet));
		Result.Wind += Front.Strength.Wind*Cover;
	}
	return Result;
}
