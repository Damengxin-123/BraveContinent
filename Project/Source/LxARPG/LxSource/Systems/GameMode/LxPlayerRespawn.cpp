#include "LxARPGGameMode.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LandscapeProxy.h"
#include "LxARPG/LxSource/World/AINavigation/LxAIPointActor.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

namespace
{
	/** 复用原角色并同步传送后的朝向和移动状态。 */
	bool MovePlayerToRespawn(ALxPlayerCharacter& Player, const FTransform& Target)
	{
		if (!Player.TeleportTo(Target.GetLocation(), Target.Rotator())) return false;
		Player.GetCharacterMovement()->StopMovementImmediately();
		Player.GetController()->SetControlRotation(Target.Rotator());
		Player.ForceNetUpdate();
		return true;
	}
}

ALxAIPointActor* ALxARPGGameMode::GetDefaultRespawnPoint() const
{
	static const FGameplayTag Id = FGameplayTag::RequestGameplayTag(TEXT("AI.点位.默认复活点"));
	for (TActorIterator<ALxAIPointActor> It(GetWorld()); It; ++It)
		if (It->GetPointId() == Id) return *It;
	return nullptr;
}

bool ALxARPGGameMode::IsOutsidePlayableLand(const FVector& Location) const
{
	if (Location.ContainsNaN()) return true;
	FBox Terrain(ForceInit);
	const double Radius = OffshoreAllowanceMeters * 100.00;
	const double SeaHeight = SeaLevelMeters * 100.00;
	bool NearLand = false;
	// 共用世界坐标里的离岸容差，地下保留块和 Landscape 均可参与陆地判定。
	const auto HasLandNear = [&](const FBox& Bounds, auto&& IsLand)
	{
		if (!Bounds.ExpandBy(Radius).IsInsideOrOnXY(Location)) return false;
		if (IsLand(Location)) return true;
		for (int32 Ring = 1; Ring <= 8; ++Ring)
		{
			const int32 Count = Ring * 8;
			for (int32 Sample = 0; Sample < Count; ++Sample)
			{
				const double Angle = 2.00 * PI * Sample / Count;
				const FVector Offset(FMath::Cos(Angle), FMath::Sin(Angle), 0.00);
				if (IsLand(Location + Offset * (Radius * Ring / 8.00))) return true;
			}
		}
		return false;
	};
	for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
	{
		const FBox Bounds = It->GetProxyBounds();
		if (!Bounds.IsValid) continue;
		Terrain += Bounds;
		if (NearLand) continue;
		/** 检查采样点是否位于当前地形并露出水面。 */
		auto IsLand = [&](const FVector& Sample)
		{
			if (!Bounds.IsInsideOrOnXY(Sample)) return false;
			const TOptional<float> Height = It->GetHeightAtLocation(Sample);
			return Height.IsSet() && Height.GetValue() > SeaHeight;
		};
		NearLand = HasLandNear(Bounds, IsLand);
	}

	// 地下入口和精修河床保留网格分区。仅在 Landscape 无法确认陆地时查这些区块。
	if (Terrain.IsValid && !NearLand)
	{
		UClass* MeshTerrainClass = FindObject<UClass>(nullptr, TEXT("/Script/MeshPartition.CompiledSection"));
		if (MeshTerrainClass)
		{
			for (TActorIterator<AActor> It(GetWorld(), MeshTerrainClass); It; ++It)
			{
				const FBox Bounds = It->GetComponentsBoundingBox();
				if (!Bounds.IsValid || !Bounds.ExpandBy(Radius).IsInsideOrOnXY(Location)) continue;
				TInlineComponentArray<UPrimitiveComponent*> Components(*It);
				const FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayableMeshTerrain), true);
				const auto IsMeshLand = [&](const FVector& Sample)
				{
					if (!Bounds.IsInsideOrOnXY(Sample)) return false;
					const FVector Start(Sample.X, Sample.Y, Bounds.Max.Z + 100.00);
					const FVector End(Sample.X, Sample.Y, FMath::Max(Bounds.Min.Z - 100.00, SeaHeight));
					if (Start.Z <= End.Z) return false;
					for (UPrimitiveComponent* Component : Components)
					{
						FHitResult Hit;
						if (Component->IsQueryCollisionEnabled() && Component->LineTraceComponent(Hit, Start, End, Query)
							&& Hit.ImpactPoint.Z > SeaHeight) return true;
					}
					return false;
				};
				if (HasLandNear(Bounds, IsMeshLand))
				{
					NearLand = true;
					break;
				}
			}
		}
	}
	return Terrain.IsValid && (!NearLand || Location.Z < Terrain.Min.Z || Location.Z > Terrain.Max.Z + HeightAllowanceMeters * 100.00);
}

FTransform ALxARPGGameMode::GetRespawnTransform(const ACharacter* Character) const
{
	const ALxAIPointActor* Point = GetDefaultRespawnPoint();
	check(Point);
	const double HalfHeight = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.00;
	return FTransform(Point->GetActorRotation(), Point->GetActorLocation() + FVector::UpVector * (HalfHeight + 3.00));
}

bool ALxARPGGameMode::RecoverPlayer(ALxPlayerCharacter* Player)
{
	if (!Player || !Player->IsPlayerControlled() || !GetDefaultRespawnPoint()) return false;
	return MovePlayerToRespawn(*Player, GetRespawnTransform(Player));
}

void ALxARPGGameMode::HandlePlayerDeath(AController* DeadPlayer)
{
	auto* Controller = Cast<ALxPlayerController>(DeadPlayer);
	auto* Player = Controller ? Cast<ALxPlayerCharacter>(Controller->GetPawn()) : nullptr;
	const auto* Attributes = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!bShowingMainMenu && Attributes && !Attributes->IsCharacterAlive()) Controller->BeginPlayerRespawn(Player);
}

bool ALxARPGGameMode::TryRespawnPlayer(ALxPlayerCharacter* Player)
{
	if (bShowingMainMenu || !Player || !Player->HasAuthority() || !Player->IsPlayerControlled()) return false;
	auto* Transaction = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Transaction || Transaction->IsCharacterAlive()) return false;
	FLxResourceAttributeData Health;
	if (!Transaction->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)) return false;

	if (GetDefaultRespawnPoint())
	{
		if (!RecoverPlayer(Player)) return false;
	}
	else
	{
		// 未配置专用点位的关卡使用它自己的玩家出生点。
		const AActor* Start = FindPlayerStart(Player->GetController());
		if (!IsValid(Start) || !MovePlayerToRespawn(*Player, Start->GetActorTransform())) return false;
	}
	Transaction->SetCharacterAlive();
	Transaction->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, Health.ValueLimit}});
	Player->SetCharacterState(ELxCharacterState::Idle);
	return true;
}
