#include "LxPlayerController.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/UI/MainMenu/LxPauseMenuWidget.h"
#include "LxARPG/LxSource/World/Ocean/LxWaterSurfaceProvider.h"
#include "WaterBodyActor.h"

namespace
{
	/** 附近落点搜索的引擎单位换算，厘米每米。 */
	constexpr double UnitsPerMeter = 100.00;

	/** 在当前区域的可行走表面中查找胶囊不重叠且高于实际水面的落点。 */
	TOptional<FVector> FindUnstuckLocation(ALxPlayerCharacter& Player)
	{
		const FVector Origin = Player.GetActorLocation();
		if (Origin.ContainsNaN()) return {};
		UWorld& World = *Player.GetWorld();
		const UCapsuleComponent& Capsule = *Player.GetCapsuleComponent();
		const UCharacterMovementComponent& Movement = *Player.GetCharacterMovement();
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(LxFindUnstuckGround), false, &Player);
		const FCollisionResponseParams Response(Capsule.GetCollisionResponseToChannels());
		const FCollisionShape Shape = Capsule.GetCollisionShape(2.00);
		const double HalfHeight = Capsule.GetScaledCapsuleHalfHeight();
		const double Radius = Capsule.GetScaledCapsuleRadius();
		// 先搜索同一层，再向高处找地面。深处落点仍限制在当前位置附近的水平范围。
		const FVector2D BandsMeters[] = {{3.00, -14.00}, {18.00, 3.00}, {75.00, 18.00},
			{-14.00, -65.00}, {300.00, 75.00}, {-65.00, -150.00}, {1200.00, 300.00}};
		const double RingsMeters[] = {0.00, 2.00, 4.00, 8.00, 15.00, 25.00, 40.00};
		const double KillZ = World.GetWorldSettings()->KillZ;
		TArray<AWaterBody*> NearbyWater;
		for (TActorIterator<AWaterBody> It(&World); It; ++It)
		{
			if (It->GetComponentsBoundingBox(true).ExpandBy(40.00 * UnitsPerMeter).IsInsideOrOnXY(Origin))
				NearbyWater.Add(*It);
		}

		for (const FVector2D& Band : BandsMeters)
		{
			TOptional<FVector> Best;
			double BestDistanceSquared = TNumericLimits<double>::Max();
			for (const double Ring : RingsMeters)
			{
				const int32 Steps = Ring == 0.00 ? 1 : 8;
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					const double Angle = UE_TWO_PI * Step / Steps;
					const FVector Offset = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.00) * (Ring * UnitsPerMeter);
					FHitResult Hit;
					if (!World.LineTraceSingleByChannel(Hit, Origin + Offset + FVector::UpVector * (Band.X * UnitsPerMeter),
						Origin + Offset + FVector::UpVector * (Band.Y * UnitsPerMeter),
						Capsule.GetCollisionObjectType(), Query, Response)
						|| !Movement.IsWalkable(Hit) || Hit.ImpactPoint.Z <= KillZ
						|| Cast<APawn>(Hit.GetActor()) || LxWaterSurface::Supports(Hit.GetActor())) continue;

					// 球形胶囊底部在斜坡上需要额外高度，避免落点刚好和上坡侧相交。
					const double SlopeClearance = Radius * (1.00 / FMath::Max(0.10, Hit.ImpactNormal.Z) - 1.00);
					const FVector Destination = Hit.ImpactPoint + FVector::UpVector * (HalfHeight + SlopeClearance + 5.00);
					const double DistanceSquared = FVector::DistSquared(Destination, Origin);
					if (DistanceSquared < FMath::Square(0.50 * UnitsPerMeter) || DistanceSquared >= BestDistanceSquared
						|| World.OverlapBlockingTestByChannel(Destination, Player.GetActorQuat(), Capsule.GetCollisionObjectType(),
							Shape, Query, Response)) continue;

					FLxOceanSurfaceSample Surface;
					if (NearbyWater.ContainsByPredicate([&](AWaterBody* Water)
					{
						return LxWaterSurface::Sample(Water, Hit.ImpactPoint / UnitsPerMeter, Surface)
							&& Surface.HeightMeters >= Hit.ImpactPoint.Z / UnitsPerMeter;
					})) continue;

					BestDistanceSquared = DistanceSquared;
					Best = Destination;
				}
			}
			if (Best.IsSet()) return Best;
		}
		return {};
	}
}

bool ALxPlayerController::RequestUnstuck()
{
	if (!IsLocalController() || !PauseMenuWidget || !GetPawn() || IsAwaitingRespawn() || bUnstuckRequestPending) return false;
	bUnstuckRequestPending = true;
	UnstuckRequestMenu = PauseMenuWidget;
	ServerRequestUnstuck(GetPawn());
	return true;
}

void ALxPlayerController::ServerRequestUnstuck_Implementation(APawn* ExpectedPawn)
{
	auto* CurrentCharacter = Cast<ALxPlayerCharacter>(GetPawn());
	auto* Transaction = CurrentCharacter ? CurrentCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	const auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>();
	if (!CurrentCharacter || CurrentCharacter != ExpectedPawn || !Transaction || !Transaction->IsCharacterAlive()
		|| (Mode && Mode->IsShowingMainMenu()))
	{
		ClientFinishUnstuck(false);
		return;
	}

	const TOptional<FVector> Destination = FindUnstuckLocation(*CurrentCharacter);
	if (!Destination.IsSet())
	{
		ClientFinishUnstuck(false);
		return;
	}
	if (Transaction->IsResting()) Transaction->StopRest();
	if (!CurrentCharacter->TeleportTo(Destination.GetValue(), CurrentCharacter->GetActorRotation()))
	{
		ClientFinishUnstuck(false);
		return;
	}
	UCharacterMovementComponent& Movement = *CurrentCharacter->GetCharacterMovement();
	Movement.StopMovementImmediately();
	Movement.SetMovementMode(MOVE_Falling);
	Movement.ForceClientAdjustment();
	CurrentCharacter->ForceNetUpdate();
	ClientFinishUnstuck(true);
}

void ALxPlayerController::ClientFinishUnstuck_Implementation(bool bSucceeded)
{
	if (!bUnstuckRequestPending) return;
	bUnstuckRequestPending = false;
	ULxPauseMenuWidget* RequestMenu = UnstuckRequestMenu.Get();
	UnstuckRequestMenu.Reset();
	if (RequestMenu && RequestMenu == PauseMenuWidget) RequestMenu->HandleUnstuckResult(bSucceeded);
}
