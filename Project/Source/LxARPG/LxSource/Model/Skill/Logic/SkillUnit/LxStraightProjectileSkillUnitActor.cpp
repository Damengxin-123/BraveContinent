#include "LxStraightProjectileSkillUnitActor.h"

#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillLifeComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnitComponent/LxSkillMovementComponent.h"

ALxStraightProjectileSkillUnitActor::ALxStraightProjectileSkillUnitActor()
{
}

bool ALxStraightProjectileSkillUnitActor::FindVisualThreat(const UCapsuleComponent& Target, FVector& OutDodgeDirection) const
{
	if (!IsSkillUnitActive() || !MovementComponent || !IsValid(ProjectileCollisionComponent)) return false;
	const FVector Velocity = MovementComponent->GetCurrentVelocity();
	const double Speed = Velocity.Size();
	if (Speed <= KINDA_SMALL_NUMBER) return false;
	const FVector Position = ProjectileCollisionComponent->GetComponentLocation();
	const FVector Center = Target.GetComponentLocation();
	const FVector Direction = Velocity / Speed;
	const double ForwardDistance = FVector::DotProduct(Center - Position, Direction);
	if (ForwardDistance <= 0.00) return false;

	const USphereComponent* Sphere = Cast<USphereComponent>(ProjectileCollisionComponent);
	const double ProjectileRadius = Sphere ? Sphere->GetScaledSphereRadius() : ProjectileCollisionComponent->Bounds.SphereRadius;
	const double Reach = Target.GetScaledCapsuleRadius() + ProjectileRadius;
	const FVector CapsuleAxis = Target.GetUpVector() * (Target.GetScaledCapsuleHalfHeight() - Target.GetScaledCapsuleRadius());
	// 只需要计算足以通过目标胶囊的线段，并以当前剩余射程和寿命为上限。
	double Distance = ForwardDistance + Reach + CapsuleAxis.Size();
	if (ProjectileSpec.MaxFlightDistance > 0.00f)
		Distance = FMath::Min(Distance, ProjectileSpec.MaxFlightDistance * 100.00 * (1.00 - MovementComponent->GetMovementProgress()));
	const double RemainingSeconds = LifeComponent ? LifeComponent->GetRemainingDuration() : -1.00;
	if (RemainingSeconds >= 0.00) Distance = FMath::Min(Distance, RemainingSeconds * Speed);
	if (Distance <= 0.00) return false;

	FVector NearestFlight, NearestCapsule;
	FMath::SegmentDistToSegmentSafe(Position, Position + Direction * Distance, Center - CapsuleAxis, Center + CapsuleAxis,
		NearestFlight, NearestCapsule);
	if (FVector::DistSquared(NearestFlight, NearestCapsule) > FMath::Square(Reach)) return false;

	OutDodgeDirection = FVector::CrossProduct(FVector::UpVector, Direction).GetSafeNormal2D();
	if (FVector::DotProduct(Center - Position, OutDodgeDirection) < 0.00) OutDodgeDirection *= -1.00;
	return true;
}
