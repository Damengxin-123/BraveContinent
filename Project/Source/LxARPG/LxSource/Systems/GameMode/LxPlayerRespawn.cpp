#include "LxARPGGameMode.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LandscapeProxy.h"
#include "LxARPG/LxSource/World/AINavigation/LxAIPointActor.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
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
		NearLand = IsLand(Location);
		if (NearLand || !Bounds.ExpandBy(Radius).IsInsideOrOnXY(Location)) continue;
		// 等距检查附近陆地，最后一圈采样恰好落在配置的容差半径上。
		for (int Ring = 1; Ring <= 8 && !NearLand; ++Ring)
		{
			const int Count = Ring * 8;
			for (int I = 0; I < Count && !NearLand; ++I)
			{
				const double Angle = UE_TWO_PI * I / Count;
				NearLand = IsLand(Location + Radius * Ring / 8.00 * FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0));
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
	const auto* Attributes = Player ? Player->GetCharacterAttributeComponent() : nullptr;
	if (!bShowingMainMenu && Attributes && !Attributes->IsCharacterAlive()) Controller->BeginPlayerRespawn(Player);
}

bool ALxARPGGameMode::TryRespawnPlayer(ALxPlayerCharacter* Player)
{
	if (bShowingMainMenu || !Player || !Player->HasAuthority() || !Player->IsPlayerControlled()) return false;
	auto* Attributes = Player->GetCharacterAttributeComponent();
	if (!Attributes || Attributes->IsCharacterAlive()) return false;
	FLxResourceAttributeData Health;
	const auto* Set = Attributes->GetRuntimeAttributeSet();
	if (!Set || !Set->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)) return false;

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
	Attributes->SetCharacterAlive();
	Attributes->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, Health.ValueLimit}});
	Player->SetCharacterState(ELxCharacterState::Idle);
	return true;
}
