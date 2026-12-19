#include "LxManagedControlModules.h"
#include "LxCharacterMovementControlComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "Net/UnrealNetwork.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/Model/Buff/DataType/LxBuff.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "LxARPG/LxSource/Systems/WorldInfo/LxWorldInfoManager.h"
#include "LxARPG/LxSource/World/AISpawn/LxSceneSpawner.h"
#include "EngineUtils.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
void ULxManagedLocomotionModule::Initialize()
{
	RefreshRuntimeBodyNavigation();
	RefreshMovementSettings();
}

void ULxManagedLocomotionModule::Advance(float DeltaTime)
{
	auto* LocalOwnerCharacter = GetCharacterOwner();
	auto* Data = Transaction();
	if (LocalOwnerCharacter && LocalOwnerCharacter->IsPlayerControlled() && (TerrainEffectsCheckRemaining -= DeltaTime) <= 0.00f)
	{
		TerrainEffectsCheckRemaining = 0.20f;
		bool bActive = false;
		if (Data && Data->HasEquippedItem(TEXT("物品.装备.饰品.戒指.守灯人指环")))
		{
			if (!PatrolRegion.IsValid())
			{
				for (TActorIterator<ALxSceneSpawner> It(GetWorld()); It; ++It)
				{
					if ((*It)->GetCityVolumes().IsEmpty()) continue;
					PatrolRegion = *It;
					break;
				}
			}
			if (const auto* Region = PatrolRegion.Get()) bActive = !Region->IsInsideCity(LocalOwnerCharacter->GetActorLocation());
		}
		const auto* Game = ULxGameInstanceSubsystem::GetInstance(GetWorld());
		const auto* Weather = Game ? Game->GetWorldInfoManager() : nullptr;
		const FVector2D LocationMeters = FVector2D(LocalOwnerCharacter->GetActorLocation()) / 100.00;
		bool bCold = Weather && Weather->GetLocalWeather(LocationMeters).Snow >= 0.65f;
		if (bCold)
		{
			TArray<ULxBuff*> ActiveBuffs;
			if (Data) Data->GetActiveBuffs(ActiveBuffs);
			bCold = !ActiveBuffs.ContainsByPredicate([](ULxBuff* Buff)
			{
				return Buff && Buff->ItemIDTag().GetTagName() == TEXT("物品.buff.冰霜抗性");
			});
		}
		if (bPatrolSpeedActive != bActive || bSevereSnowSlow != bCold)
		{
			bPatrolSpeedActive = bActive;
			bSevereSnowSlow = bCold;
			RefreshMovementSettings();
		}
	}
	if (bSprintRequested && LocalOwnerCharacter && LocalOwnerCharacter->HasAuthority()
		&& (!LocalOwnerCharacter->IsPlayerControlled() || !Manager()->IsAlive()))
	{
		SetSprintRequested(false);
	}
	const UCapsuleComponent* CapsuleComponent = LocalOwnerCharacter ? LocalOwnerCharacter->GetCapsuleComponent() : nullptr;
	if (!LocalOwnerCharacter || !CapsuleComponent)
	{
		return;
	}

	float CurrentRadius = 0.0f;
	float CurrentHalfHeight = 0.0f;
	CapsuleComponent->GetScaledCapsuleSize(CurrentRadius, CurrentHalfHeight);
	const bool bOwnerScaleChanged = !LocalOwnerCharacter->GetActorScale3D().Equals(
		LastNavigationOwnerScale, KINDA_SMALL_NUMBER);
	const bool bCapsuleSizeChanged = !FMath::IsNearlyEqual(CurrentRadius, RuntimeNavigationAgentRadius * 100.00f, 0.51f) ||
		!FMath::IsNearlyEqual(CurrentHalfHeight * 2.0f, RuntimeNavigationAgentHeight * 100.00f, 0.51f);
	if (bOwnerScaleChanged || bCapsuleSizeChanged)
	{
		RefreshRuntimeBodyNavigation();
	}
}

void ULxManagedLocomotionModule::RefreshRuntimeBodyNavigation()
{
	auto* LocalOwnerCharacter = GetCharacterOwner();
	if (!LocalOwnerCharacter)
	{
		return;
	}

	LastNavigationOwnerScale = LocalOwnerCharacter->GetActorScale3D();
	if (const USkeletalMeshComponent* MeshComponent = LocalOwnerCharacter->GetMesh())
	{
		const FBoxSphereBounds MeshBounds = MeshComponent->CalcBounds(MeshComponent->GetComponentTransform());
		RuntimeMeshBoundsSize = (MeshBounds.BoxExtent * 2.00).GridSnap(1.00) * 0.01;
	}
	else
	{
		RuntimeMeshBoundsSize = FVector::ZeroVector;
	}

	UCapsuleComponent* CapsuleComponent = LocalOwnerCharacter->GetCapsuleComponent();
	if (!CapsuleComponent)
	{
		RuntimeNavigationAgentRadius = 0.0f;
		RuntimeNavigationAgentHeight = 0.0f;
		return;
	}

	float CapsuleHalfHeight = 0.0f;
	CapsuleComponent->GetScaledCapsuleSize(RuntimeNavigationAgentRadius, CapsuleHalfHeight);
	RuntimeNavigationAgentRadius = FMath::RoundToFloat(RuntimeNavigationAgentRadius) * 0.01f;
	RuntimeNavigationAgentHeight = FMath::RoundToFloat(CapsuleHalfHeight * 2.00f) * 0.01f;
	if (UCharacterMovementComponent* MovementComponent = LocalOwnerCharacter->GetCharacterMovement())
	{
		// 角色在场景中的整体缩放可能不同于蓝图默认值，确保导航代理使用缩放后的实际胶囊体尺寸。
		MovementComponent->UpdateNavAgent(*CapsuleComponent);
	}
}

void ULxManagedLocomotionModule::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxManagedLocomotionModule, bSprintRequested);
	DOREPLIFETIME(ULxManagedLocomotionModule, MovementConfig);
}

bool ULxManagedLocomotionModule::SetMovementConfig(const FLxAIMovementConfig& InConfig)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	FText Error;
	if (!InConfig.ValidateConfiguration(Error)) return false;
	MovementConfig = InConfig;
	RefreshMovementSettings();
	return true;
}

ELxCharacterMotionType ULxManagedLocomotionModule::GetRequestedMovementGait() const
{
	const ELxCharacterMotionType Motion = Transaction() ? Transaction()->GetRequestedBehaviorMotionType() : ELxCharacterMotionType::None;
	if (Motion == ELxCharacterMotionType::None)
		return bSprintRequested ? ELxCharacterMotionType::MediumMove : ELxCharacterMotionType::Move;
	return Motion == ELxCharacterMotionType::Move || Motion == ELxCharacterMotionType::Run
		? Motion : ELxCharacterMotionType::MediumMove;
}

float ULxManagedLocomotionModule::GetMovementSpeedMultiplier() const
{
	return MovementConfig.GetSpeedMultiplier(GetRequestedMovementGait()) * (Transaction() ? Transaction()->GetActionMovementFactor() : 1.00f)
		* (bPatrolSpeedActive ? 1.08f : 1.00f) * (bSevereSnowSlow ? 0.75f : 1.00f);
}

float ULxManagedLocomotionModule::GetHighSpeedThreshold() const
{
	const auto* Values = Transaction();
	FLxScalarAttributeData BaseSpeed;
	const float BaseMeters = Values && Values->GetScalarAttribute(LxTag_Attribute_Action_BaseMovementSpeed, BaseSpeed)
		? BaseSpeed.Value : 6.0f;
	// 阈值不乘速度加成，否则Buff加速时阈值也同步抬高，将无法触发高速动画。
	return FMath::RoundToFloat(FMath::Max(0.00f, BaseMeters) * MovementConfig.GetSpeedMultiplier(ELxCharacterMotionType::Run) * 100.00f) * 0.01f;
}

ELxCharacterMotionType ULxManagedLocomotionModule::ResolveGroundMotionType(float HorizontalSpeed) const
{
	if (HorizontalSpeed > GetHighSpeedThreshold()) return ELxCharacterMotionType::Run;
	return GetRequestedMovementGait();
}

void ULxManagedLocomotionModule::RefreshMovementSettings()
{
	ApplySpeed();
	if (auto* T = Transaction()) T->RefreshBaseBehaviorState();
}

void ULxManagedLocomotionModule::SetSprintRequested(bool bRequested)
{
	const auto* Character = GetCharacterOwner();
	if (!Character || (!Character->HasAuthority() && !Character->IsLocallyControlled())) return;
	if (bRequested && !Manager()->IsAlive()) bRequested = false;
	if (bSprintRequested == bRequested) return;
	bSprintRequested = bRequested;
	OnRep_SprintRequested();
	if (!Character->HasAuthority()) Manager()->ServerSetSprintRequested(bRequested);
}

void ULxManagedLocomotionModule::OnRep_SprintRequested()
{
	RefreshMovementSettings();
}

void ULxManagedLocomotionModule::ApplySpeed() const
{
	auto* Character = GetCharacterOwner();
	auto* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !Manager()->bInitialized) return;
	const auto* T = Transaction();
	FLxScalarAttributeData Speed, Bonus;
	const float Base = T && T->GetScalarAttribute(LxTag_Attribute_Action_BaseMovementSpeed, Speed) ? Speed.Value : 6.00f;
	const float Extra = T && T->GetScalarAttribute(LxTag_Attribute_Action_MovementSpeedBonus, Bonus) ? Bonus.Value : 0.00f;
	const auto* Restriction = Character->FindComponentByClass<ULxSkillMovementRestriction>();
	// 基础上限按米保留两位小数。引擎内部最后乘动作比例，避免奇数厘米速度在半速时向上偏移。
	const float Gait = MovementConfig.GetSpeedMultiplier(GetRequestedMovementGait());
	const float BaseLimit = FMath::Max(0.00f, Base * (1.00f + Extra)) * Gait
		* (bPatrolSpeedActive ? 1.08f : 1.00f) * (bSevereSnowSlow ? 0.75f : 1.00f)
		* (Restriction ? Restriction->GetFactor() : 1.00f);
	Movement->MaxWalkSpeed = FMath::RoundToFloat(BaseLimit * 100.00f) * (Transaction() ? Transaction()->GetActionMovementFactor() : 1.00f);
}
