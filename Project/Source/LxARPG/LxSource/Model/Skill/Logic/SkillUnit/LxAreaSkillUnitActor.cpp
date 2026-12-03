#include "LxAreaSkillUnitActor.h"

#include "Components/PrimitiveComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillDetectionComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillLifeComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillTriggerComponent.h"

ALxAreaSkillUnitActor::ALxAreaSkillUnitActor()
{
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	TriggerComponent = CreateDefaultSubobject<ULxSkillTriggerComponent>(TEXT("TriggerComponent"));
	LifeComponent = CreateDefaultSubobject<ULxSkillLifeComponent>(TEXT("LifeComponent"));
}

void ALxAreaSkillUnitActor::InitializeAreaEffect(const FLxSkillAreaEffectSpec& InAreaEffectSpec)
{
	AreaEffectSpec = InAreaEffectSpec;
	RefreshSkillUnitOverlapEventSources();

	if (LifeComponent)
	{
		FLxSkillLifeSpec LifeSpec = SkillUnitSpec.LifeSpec;
		LifeSpec.Duration = AreaEffectSpec.Duration;
		LifeComponent->SetLifeSpec(LifeSpec);
	}
}

TArray<UPrimitiveComponent*> ALxAreaSkillUnitActor::GetAreaDetectionCollisionComponents() const
{
	return GetSkillUnitOverlapEventSources();
}

bool ALxAreaSkillUnitActor::FindVisualRetreat(const UCapsuleComponent& Target, FVector& OutDestination, bool bConfirmedHit) const
{
	if (!bConfirmedHit && !IsSkillUnitActive()) return false;
	const FVector Origin = GetActorLocation();
	const FVector Center = Target.GetComponentLocation();
	const double Scale = GetVisualCoverageScale();
	const FVector SampleCenter = Origin + (Center - Origin) / Scale;
	const double TargetRadius = Target.GetScaledCapsuleRadius();
	const FCollisionShape SampleCapsule = FCollisionShape::MakeCapsule(
		TargetRadius / Scale, Target.GetScaledCapsuleHalfHeight() / Scale);
	const FBox SampleBounds = FBox::BuildAABB(SampleCenter,
		FVector(TargetRadius, TargetRadius, Target.GetScaledCapsuleHalfHeight()) / Scale);
	FBox Envelope(ForceInit);
	bool bCovered = bConfirmedHit;
	for (const UPrimitiveComponent* Volume : GetAreaDetectionCollisionComponents())
	{
		if (!IsValid(Volume) || !Volume->IsRegistered()) continue;
		const FBox VolumeBounds = Volume->Bounds.GetBox();
		Envelope += VolumeBounds;
		// 先用包围盒剔除，再测试此技能自身的判定形状。
		if (!bCovered && VolumeBounds.Intersect(SampleBounds))
			bCovered = Volume->OverlapComponent(SampleCenter, Target.GetComponentQuat(), SampleCapsule);
	}
	if (!bCovered) return false;

	const FVector AreaCenter = Envelope.IsValid ? Origin + (Envelope.GetCenter() - Origin) * Scale : Origin;
	FVector Away = (Center - AreaCenter).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = -Target.GetForwardVector().GetSafeNormal2D();
	constexpr double ClearanceCm = 35.00;
	const double SafeDistance = Envelope.IsValid ? Envelope.GetExtent().Size2D() * Scale + TargetRadius + ClearanceCm : 190.00;
	OutDestination = AreaCenter + Away * SafeDistance;
	if (bConfirmedHit && FVector::DotProduct(OutDestination - Center, Away) < ClearanceCm)
		OutDestination = Center + Away * 190.00;
	OutDestination.Z = Center.Z;
	return true;
}

void ALxAreaSkillUnitActor::ApplySkillUnitSpecToComponents()
{
	Super::ApplySkillUnitSpecToComponents();

	if (LifeComponent)
	{
		FLxSkillLifeSpec LifeSpec = SkillUnitSpec.LifeSpec;
		LifeSpec.Duration = AreaEffectSpec.Duration;
		LifeComponent->SetLifeSpec(LifeSpec);
	}
}

void ALxAreaSkillUnitActor::BindSkillUnitComponentEvents()
{
	Super::BindSkillUnitComponentEvents();

	if (DetectionComponent)
	{
		if (!DetectionComponent->OnDetectionResult.IsBoundToObject(this))
		{
			DetectionComponent->OnDetectionResult.AddUObject(this, &ALxAreaSkillUnitActor::HandleAreaDetectionResult);
		}
	}
}

void ALxAreaSkillUnitActor::HandleLifeStateChanged(ELxSkillAbilityComponentState OldState, ELxSkillAbilityComponentState NewState)
{
	Super::HandleLifeStateChanged(OldState, NewState);

	if (NewState == ELxSkillAbilityComponentState::Finished)
	{
		Destroy();
	}
}

bool ALxAreaSkillUnitActor::ShouldProcessAreaDetectionResult(const FLxSkillDetectionResult& DetectionResult) const
{
	return DetectionResult.EventType != ELxSkillDetectionEventType::OverlapEnd;
}

void ALxAreaSkillUnitActor::ScanCurrentAreaTargets()
{
	const TArray<UPrimitiveComponent*> CollisionComponents = GetAreaDetectionCollisionComponents();
	if (CollisionComponents.IsEmpty() || !DetectionComponent)
	{
		return;
	}

	TArray<AActor*> OverlappingActors;
	for (UPrimitiveComponent* CollisionComponent : CollisionComponents)
	{
		if (!IsValid(CollisionComponent))
		{
			continue;
		}
		// 刚生成的范围单元可能尚未完成本帧重叠刷新，扫描前主动同步物理重叠状态。
		CollisionComponent->UpdateOverlaps();
		TArray<AActor*> ComponentOverlappingActors;
		CollisionComponent->GetOverlappingActors(ComponentOverlappingActors);
		for (AActor* OverlappingActor : ComponentOverlappingActors)
		{
			OverlappingActors.AddUnique(OverlappingActor);
		}
	}
	DetectionComponent->PublishManualDetectionResult(OverlappingActors);
}

void ALxAreaSkillUnitActor::HandleAreaDetectionResult(const FLxSkillDetectionResult& DetectionResult)
{
	if (DetectionResult.EventType == ELxSkillDetectionEventType::OverlapBegin)
	{
		OnTargetEnterArea.Broadcast(this, DetectionResult);
	}
	else if (DetectionResult.EventType == ELxSkillDetectionEventType::OverlapEnd)
	{
		OnTargetLeaveArea.Broadcast(this, DetectionResult);
	}

	if (TriggerComponent && ShouldProcessAreaDetectionResult(DetectionResult))
	{
		TriggerComponent->HandleDetectionResult(DetectionResult);
	}
}
