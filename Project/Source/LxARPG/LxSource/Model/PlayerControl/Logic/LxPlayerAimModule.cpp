#include "LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxSource/Player/Characters/LxAICharacter.h"

#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

void ULxPlayerAimModule::InitializeModule(ULxPlayerControlComponent* InOwnerComponent)
{
	Super::InitializeModule(InOwnerComponent);
	CacheOwnerReferences();
	RegisterInputActionReceive(AimInputActionID);
}

void ULxPlayerAimModule::ShutdownModule()
{
	SetAiming(false);
	AimResultUpdateRequestCount = 0;
	TrackedAimFlow.Reset();
	OwnerPlayerCharacter = nullptr;
	CachedCameraBoom = nullptr;
	CachedFollowCamera = nullptr;
	Super::ShutdownModule();
}

void ULxPlayerAimModule::TickModule(float DeltaTime)
{
	if (!OwnerPlayerCharacter)
	{
		CacheOwnerReferences();
	}

	if (!OwnerPlayerCharacter || !OwnerPlayerCharacter->IsLocallyControlled())
	{
		SetAiming(false);
		return;
	}

	if (bIsAiming && !CanEnterAiming()) SetAiming(false);
	UpdateAimCamera(DeltaTime);

	if (bIsAiming || AimResultUpdateRequestCount > 0)
	{
		FLxPlayerAimResult NewAimResult;
		if (CalculateTrackedAimResult(NewAimResult))
		{
			const bool bAimChanged = !CurrentAimResult.ReleaseLocation.Equals(NewAimResult.ReleaseLocation, 0.1f)
				|| !CurrentAimResult.SkillDirection.Equals(NewAimResult.SkillDirection, 0.0001f)
				|| !CurrentAimResult.AimLocation.Equals(NewAimResult.AimLocation, 0.1f)
				|| CurrentAimResult.TargetActor != NewAimResult.TargetActor;
			CurrentAimResult = NewAimResult;
			if (bAimChanged)
			{
				OnAimResultChanged.Broadcast(CurrentAimResult);
			}
		}
	}
}

void ULxPlayerAimModule::HandleInputValue(ELxInputActionID InInputActionID, FLxInputValue InValue)
{
	if (InInputActionID != AimInputActionID) return;

	auto* Equipment = OwnerPlayerCharacter ? OwnerPlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
	if (!InValue.m_blValue)
	{
		SetAiming(false);
		if (bShieldBlockInputActive && Equipment) Equipment->SetBlocking(false);
		bShieldBlockInputActive = false;
	}
	else if (Equipment && Equipment->HasShield() && !Equipment->HasBow())
	{
		SetAiming(false);
		bShieldBlockInputActive = true;
		Equipment->SetBlocking(true);
	}
	else
	{
		SetAiming(true);
	}
}

bool ULxPlayerAimModule::CanEnterAiming() const
{
	const auto* Character = OwnerPlayerCharacter.Get();
	if (!Character || !Character->IsLocallyControlled() || !Cast<APlayerController>(Character->GetController())) return false;
	const auto* Data = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	return Data && Data->IsCharacterAlive() && !Data->IsResting() && (Data->HasBow() || !Data->HasShield());
}

void ULxPlayerAimModule::SetAiming(bool bNewAiming)
{
	if (bNewAiming && !CanEnterAiming()) return;
	if (bIsAiming == bNewAiming)
	{
		return;
	}

	bIsAiming = bNewAiming;
	if (!OwnerPlayerCharacter)
	{
		CacheOwnerReferences();
	}

	if (OwnerPlayerCharacter)
	{
		if (ULxCharacterDataTransactionComponent* BehaviorControlComponent =
			OwnerPlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			if (bIsAiming)
			{
				BehaviorControlComponent->AddBehaviorState(LxTag_CharacterState_Combat_Aiming);
			}
			else
			{
				BehaviorControlComponent->RemoveBehaviorState(LxTag_CharacterState_Combat_Aiming);
			}
		}
	}

	if (bIsAiming)
	{
		CalculateAimResult(CurrentAimResult);
	}

	OnAimingStateChanged.Broadcast(bIsAiming);
	if (OwnerPlayerCharacter)
		if (auto* Data = OwnerPlayerCharacter->FindComponentByClass<ULxCharacterDataTransactionComponent>())
			Data->OnAimingStateChanged.Broadcast(bIsAiming);
	BroadcastModuleDataChanged();
}

bool ULxPlayerAimModule::CalculateAimResult(FLxPlayerAimResult& OutAimResult) const
{
	OutAimResult = FLxPlayerAimResult();

	FVector RayStart;
	FVector RayDirection;
	if (!ResolveCameraRay(RayStart, RayDirection))
	{
		return false;
	}

	OutAimResult.CameraRayStart = RayStart;
	OutAimResult.CameraRayDirection = RayDirection;

	const auto* Player = OwnerPlayerCharacter.Get();
	const FVector RayEnd = RayStart + RayDirection * MaxAimDistance * (Player ? Player->GetWildSenseMultiplier() : 1.00f);
	const UWorld* World = GetWorld();
	if (!World)
	{
		OutAimResult.AimLocation = RayEnd;
	}
	else
	{
		FHitResult HitResult;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(LxPlayerAimTrace), true);
		if (const ALxPlayerCharacter* PlayerCharacter = OwnerPlayerCharacter.Get())
		{
			QueryParams.AddIgnoredActor(PlayerCharacter);
		}

		const bool bHit = World->LineTraceSingleByChannel(
			HitResult,
			RayStart,
			RayEnd,
			AimTraceChannel,
			QueryParams);

		OutAimResult.bBlockingHit = bHit;
		OutAimResult.AimLocation = bHit ? HitResult.ImpactPoint : RayEnd;
		OutAimResult.TargetActor = bHit ? HitResult.GetActor() : nullptr;
	}

	OutAimResult.ReleaseLocation = GetSkillReleasePoint();
	OutAimResult.SkillDirection = (OutAimResult.AimLocation - OutAimResult.ReleaseLocation).GetSafeNormal();
	if (OutAimResult.SkillDirection.IsNearlyZero())
	{
		OutAimResult.SkillDirection = RayDirection;
	}

	return true;
}

void ULxPlayerAimModule::SetTrackedAimFlow(ULxSkillFlowAsset* Flow)
{
	TrackedAimFlow = Flow && Flow->Nodes.ContainsByPredicate([](const ULxSkillFlowNode* Node)
	{
		return Node && (Node->UsesMonsterTarget() || Node->RequiresSummonTarget());
	}) ? Flow : nullptr;
}

bool ULxPlayerAimModule::CalculateTrackedAimResult(FLxPlayerAimResult& Result) const
{
	if (!CalculateAimResult(Result)) return false;
	if (const auto* Flow = TrackedAimFlow.Get()) ResolveMonsterSkillAim(Result, Flow->Nodes);
	return true;
}

void ULxPlayerAimModule::ResolveMonsterSkillAim(FLxPlayerAimResult& Result,
	const TArray<TObjectPtr<ULxSkillFlowNode>>& Nodes) const
{
	const auto* Player = GetPlayerCharacter();
	if (!Player || !Player->IsLocallyControlled() || !GetWorld()) return;
	double BeastRange = 0.00, CorpseRange = 0.00;
	bool bCommandEnemy = false;
	for (const auto& Node : Nodes)
	{
		if (!Node) continue;
		bCommandEnemy |= Node->RequiresSummonTarget();
		if (!Node->UsesMonsterTarget() || !FMath::IsFinite(Node->CompanionRangeMeters)) continue;
		double& Range = Node->Kind == ELxSkillFlowNodeKind::RaiseMonster ? CorpseRange : BeastRange;
		Range = FMath::Max(Range, Node->CompanionRangeMeters * 100.00);
	}
	const float WildSense = Player->GetWildSenseMultiplier();
	const double MaxRange = bCommandEnemy ? MaxAimDistance * WildSense : FMath::Max(BeastRange * WildSense, CorpseRange);
	if (MaxRange <= 0.00) return;

	const FVector Origin = Player->GetActorLocation();
	const FVector Start = Result.CameraRayStart;
	const FVector Direction = Result.CameraRayDirection;
	// 原准星遇到场景阻挡即截断。优先保留有效的精确命中。
	const double Length = FMath::Min(FVector::Distance(Start, Result.AimLocation), FVector::Distance(Start, Origin) + MaxRange);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(LxMonsterSkillAim), false, Player);
	/** 比较实际角色或布娃娃位置，分别从镜头和角色检查可见性。 */
	const auto CanSelect = [&](const ALxBaseCharacter* Target, const FVector& Contact)
	{
		if (!IsValid(Target)) return false;
		const auto* AI = Cast<ALxAICharacter>(Target);
		const bool bCorpse = AI && CorpseRange > 0.00 && AI->CanRaiseAsSummon();
		const bool bEnemy = bCommandEnemy && Target->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()
			&& !Target->IsHidden() && !Target->IsInvulnerable() && (!AI || AI->GetCurrentHealthRatio() > 0.00f)
			&& Player->FindComponentByClass<ULxCharacterDataTransactionComponent>()->GetCharacterFactionRelation(Target) == ELxCharacterFactionRelation::Hostile;
		const double Range = bEnemy ? MaxAimDistance * WildSense : bCorpse ? CorpseRange
			: AI && BeastRange > 0.00 && AI->IsTameableBeast() ? BeastRange * WildSense : 0.00;
		if (Range <= 0.00) return false;
		const FVector Position = bCorpse ? AI->GetCompanionTargetLocation() : Target->GetActorLocation();
		if (FVector::DistSquared(Position, Origin) > FMath::Square(Range)
			|| (!bEnemy && !bCorpse && FVector::DotProduct(Position - Origin, Direction.GetSafeNormal2D()) < 0.00)) return false;
		FCollisionQueryParams Sight = Query;
		Sight.AddIgnoredActor(Target);
		return !GetWorld()->LineTraceTestByChannel(Start, Contact, ECC_Visibility, Sight)
			&& !GetWorld()->LineTraceTestByChannel(Origin, Position, ECC_Visibility, Sight);
	};
	if (auto* Direct = Cast<ALxBaseCharacter>(Result.TargetActor))
	{
		if (CanSelect(Direct, Result.AimLocation)) return;
		Result.TargetActor = nullptr;
	}
	// 活角色胶囊和尸体网格可能都忽略可见性通道。只考虑准星 0.15 米以内的实体表面。
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Direction * Length, FQuat::Identity,
		Objects, FCollisionShape::MakeSphere(0.15f * 100.00f), Query);
	for (const FHitResult& Hit : Hits)
	{
		auto* Target = Cast<ALxBaseCharacter>(Hit.GetActor());
		const double Depth = FVector::DotProduct(Hit.ImpactPoint - Start, Direction);
		if (Depth <= 0.00 || Depth > Length || !CanSelect(Target, Hit.ImpactPoint)) continue;
		Result.TargetActor = Target;
		Result.AimLocation = Hit.ImpactPoint;
		Result.SkillDirection = (Hit.ImpactPoint - Result.ReleaseLocation).GetSafeNormal();
		if (Result.SkillDirection.IsNearlyZero()) Result.SkillDirection = Direction;
		Result.bBlockingHit = true;
		break;
	}
}

FLxSkillCastContext ULxPlayerAimModule::MakeAimSkillCastContext(UObject* SourceObject)
{
	const ALxPlayerCharacter* PlayerCharacter = OwnerPlayerCharacter.Get();
	if (!PlayerCharacter)
	{
		PlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	}

	FLxSkillCastContext CastContext;
	CastContext.WorldContextObject = const_cast<ULxPlayerAimModule*>(this);
	CastContext.CasterActor = const_cast<ALxPlayerCharacter*>(PlayerCharacter);
	CastContext.SourceObject = SourceObject;

	if (PlayerCharacter)
	{
		CastContext.InstigatorController = PlayerCharacter->GetController();
	}

	FLxPlayerAimResult AimResult;
	if (CalculateAimResult(AimResult))
	{
		if (const auto* Item = Cast<ULxSkillItem>(SourceObject))
			if (const auto* Flow = Item->GetSkillItemInformation().SkillFlow.Get())
				ResolveMonsterSkillAim(AimResult, Flow->Nodes);
		CastContext.TargetActor = AimResult.TargetActor;
		CastContext.AimLocation = AimResult.AimLocation;
		CastContext.bHasAimLocation = true;
		CastContext.AimDirection = AimResult.SkillDirection;
		CastContext.bHasAimDirection = true;
		CastContext.SpawnTransform = FTransform(AimResult.SkillDirection.Rotation(), AimResult.ReleaseLocation);
	}
	else
	{
		const FVector ReleaseLocation = GetSkillReleasePoint();
		const FVector FallbackDirection = PlayerCharacter
			? PlayerCharacter->GetActorForwardVector()
			: FVector::ForwardVector;

		CastContext.AimDirection = FallbackDirection;
		CastContext.bHasAimDirection = true;
		CastContext.SpawnTransform = FTransform(FallbackDirection.Rotation(), ReleaseLocation);
	}

	return CastContext;
}

void ULxPlayerAimModule::AddAimResultUpdateRequest()
{
	AimResultUpdateRequestCount = FMath::Max(0, AimResultUpdateRequestCount) + 1;
}

void ULxPlayerAimModule::RemoveAimResultUpdateRequest()
{
	AimResultUpdateRequestCount = FMath::Max(0, AimResultUpdateRequestCount - 1);
}

FVector ULxPlayerAimModule::GetSkillReleasePoint() const
{
	const ALxPlayerCharacter* PlayerCharacter = OwnerPlayerCharacter.Get();
	if (!PlayerCharacter)
	{
		PlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	}

	if (!PlayerCharacter)
	{
		return FVector::ZeroVector;
	}

	return PlayerCharacter->GetSkillReleaseAnchorTransform().GetLocation();

}

void ULxPlayerAimModule::CacheOwnerReferences()
{
	OwnerPlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	if (!OwnerPlayerCharacter)
	{
		CachedCameraBoom = nullptr;
		CachedFollowCamera = nullptr;
		return;
	}

	CachedCameraBoom = OwnerPlayerCharacter->GetCameraBoom();
	CachedFollowCamera = OwnerPlayerCharacter->GetFollowCamera();

	if (CachedCameraBoom && NormalCameraArmLength <= 0.f)
	{
		NormalCameraArmLength = CachedCameraBoom->TargetArmLength;
		NormalCameraSocketOffset = CachedCameraBoom->SocketOffset;
	}
}

bool ULxPlayerAimModule::ResolveCameraRay(FVector& OutRayStart, FVector& OutRayDirection) const
{
	const ALxPlayerCharacter* PlayerCharacter = OwnerPlayerCharacter.Get();
	if (!PlayerCharacter)
	{
		PlayerCharacter = Cast<ALxPlayerCharacter>(GetOwner());
	}

	// 远程角色由施放上下文同步落点，服务端没有该玩家实际渲染的镜头。
	const auto* PlayerController = PlayerCharacter && PlayerCharacter->IsLocallyControlled()
		? Cast<APlayerController>(PlayerCharacter->GetController()) : nullptr;
	if (!PlayerController) return false;

	int32 ViewportSizeX = 0;
	int32 ViewportSizeY = 0;
	PlayerController->GetViewportSize(ViewportSizeX, ViewportSizeY);
	if (ViewportSizeX > 0 && ViewportSizeY > 0
		&& PlayerController->DeprojectScreenPositionToWorld(
			ViewportSizeX * 0.5f, ViewportSizeY * 0.5f, OutRayStart, OutRayDirection))
	{
		OutRayDirection = OutRayDirection.GetSafeNormal();
		return !OutRayDirection.IsNearlyZero();
	}

	const UCameraComponent* CameraComponent = CachedFollowCamera.Get();
	if (!CameraComponent)
	{
		CameraComponent = PlayerCharacter->GetFollowCamera();
	}

	if (!CameraComponent)
	{
		return false;
	}

	OutRayStart = CameraComponent->GetComponentLocation();
	OutRayDirection = CameraComponent->GetForwardVector().GetSafeNormal();
	return !OutRayDirection.IsNearlyZero();
}

void ULxPlayerAimModule::UpdateAimCamera(float DeltaTime)
{
	if (!bAdjustCameraWhileAiming)
	{
		return;
	}

	if (!CachedCameraBoom)
	{
		CacheOwnerReferences();
	}

	if (!CachedCameraBoom)
	{
		return;
	}

	if (NormalCameraArmLength <= 0.f)
	{
		NormalCameraArmLength = CachedCameraBoom->TargetArmLength;
		NormalCameraSocketOffset = CachedCameraBoom->SocketOffset;
	}

	const float TargetArmLength = bIsAiming ? AimCameraArmLength : NormalCameraArmLength;
	const FVector TargetSocketOffset = bIsAiming ? AimCameraSocketOffset : NormalCameraSocketOffset;

	CachedCameraBoom->TargetArmLength = FMath::FInterpTo(
		CachedCameraBoom->TargetArmLength,
		TargetArmLength,
		DeltaTime,
		AimCameraInterpSpeed);
	CachedCameraBoom->SocketOffset = FMath::VInterpTo(
		CachedCameraBoom->SocketOffset,
		TargetSocketOffset,
		DeltaTime,
		AimCameraInterpSpeed);
}
