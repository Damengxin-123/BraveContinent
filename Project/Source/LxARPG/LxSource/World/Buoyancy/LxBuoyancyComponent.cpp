#include "LxBuoyancyComponent.h"
#include "LxARPG/LxSource/World/Ocean/LxWaterSurfaceProvider.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"

ULxBuoyancyComponent::ULxBuoyancyComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

double ULxBuoyancyComponent::SubmergedSphereVolume(double Radius, double Depth)
{
    if (!FMath::IsFinite(Radius) || !FMath::IsFinite(Depth) || Radius <= 0.0) return 0.0;
    const double H = FMath::Clamp(Depth,0.0,2.0*Radius);
    return PI * H * H * (Radius - H / 3.0);
}

void ULxBuoyancyComponent::SanitizeSettings()
{
    for (FLxBuoyancyPoint& Point : Points)
    {
        if (Point.PositionMeters.ContainsNaN()) Point.PositionMeters = FVector::ZeroVector;
        for (int32 Axis=0; Axis<3; ++Axis) Point.PositionMeters[Axis] = FMath::RoundToDouble(Point.PositionMeters[Axis]*100.0)/100.0;
        Point.RadiusMeters = FMath::IsFinite(Point.RadiusMeters) ? FMath::Clamp(FMath::RoundToFloat(Point.RadiusMeters*100.0f)/100.0f,0.01f,100.00f) : 0.50f;
    }
    WaterDensity = FMath::IsFinite(WaterDensity) ? FMath::Clamp(WaterDensity,1.00f,2000.00f) : 1025.00f;
    DampingRatio = FMath::IsFinite(DampingRatio) ? FMath::Clamp(DampingRatio,0.00f,2.00f) : 0.80f;
    HorizontalDrag = FMath::IsFinite(HorizontalDrag) ? FMath::Clamp(HorizontalDrag,0.00f,10.00f) : 0.45f;
    AngularDrag = FMath::IsFinite(AngularDrag) ? FMath::Clamp(AngularDrag,0.00f,10.00f) : 0.60f;
}

void ULxBuoyancyComponent::BeginPlay()
{
    Super::BeginPlay();
    SanitizeSettings();
    if (!PhysicsBody.IsValid()) SetPhysicsBody(Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent()));
    RefreshOceans();
}

#if WITH_EDITOR
void ULxBuoyancyComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    SanitizeSettings();
    Super::PostEditChangeProperty(Event);
}
#endif

void ULxBuoyancyComponent::SetPhysicsBody(UPrimitiveComponent* Body)
{
    PhysicsBody = Body;
}

void ULxBuoyancyComponent::SetOcean(AActor* Ocean)
{
    OceanOverride = Ocean;
    RefreshOceans();
}

void ULxBuoyancyComponent::SetBuoyancyEnabled(bool bEnabled)
{
    bBuoyancyEnabled = bEnabled;
    if (bEnabled && PhysicsBody.IsValid()) PhysicsBody->WakeAllRigidBodies();
    if (!bEnabled) { SubmergedRatio = 0.00f; UpdateWaterState(false); }
}

void ULxBuoyancyComponent::RefreshOceans()
{
    for (const auto& Ocean : Oceans) if (Ocean.IsValid()) RemoveTickPrerequisiteActor(Ocean.Get());
    Oceans.Reset();
    if (IsValid(OceanOverride)) Oceans.Add(OceanOverride);
    else if (GetWorld()) for (TActorIterator<AActor> It(GetWorld()); It; ++It) if (LxWaterSurface::Supports(*It)) Oceans.Add(*It);
    for (const auto& Ocean : Oceans) if (Ocean.IsValid()) AddTickPrerequisiteActor(Ocean.Get());
    RefreshSeconds = 1.00f;
}

void ULxBuoyancyComponent::UpdateWaterState(bool bWet)
{
    if (bIsInWater != bWet) { bIsInWater = bWet; OnWaterStateChanged.Broadcast(bWet); }
}

void ULxBuoyancyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    UPrimitiveComponent* Body = PhysicsBody.Get();
    if (!GetWorld() || !GetWorld()->IsGameWorld() || !bBuoyancyEnabled || !Body || !Body->IsSimulatingPhysics() || Points.IsEmpty())
    {
        SubmergedRatio = 0.00f;
        UpdateWaterState(false);
        return;
    }
    RefreshSeconds -= DeltaTime;
    if (RefreshSeconds <= 0.00f) RefreshOceans();
    const double Mass = FMath::Max(double(Body->GetMass()),0.01);
    const double Gravity = FMath::Abs(double(GetWorld()->GetGravityZ())) / 100.0;
    const FTransform Transform = Body->GetComponentTransform();
    // 球体不支持椭球体积；非均匀缩放按最小轴保守估算，正式船只保持单位缩放。
    const double Scale = Transform.GetScale3D().GetAbsMin();
    double TotalVolume = 0.0, WetVolume = 0.0;
    for (const FLxBuoyancyPoint& Point : Points)
    {
        const double Radius = FMath::Max(0.01,double(Point.RadiusMeters)*Scale);
        const double Volume = SubmergedSphereVolume(Radius,2.0*Radius);
        TotalVolume += Volume;
        const FVector Position = Transform.TransformPosition(Point.PositionMeters*100.0);
        FLxOceanSurfaceSample Surface;
        bool bFound = false;
        for (const auto& Ocean : Oceans)
        {
            FLxOceanSurfaceSample Candidate;
            if (Ocean.IsValid() && LxWaterSurface::Sample(Ocean.Get(),Position/100.0,Candidate) && (!bFound || Candidate.HeightMeters>Surface.HeightMeters))
            { Surface = Candidate; bFound = true; }
        }
        const double Depth = bFound ? Surface.HeightMeters - Position.Z/100.0 + Radius : 0.0;
        const double Submerged = SubmergedSphereVolume(Radius,Depth);
        WetVolume += Submerged;
        if (bDrawDebugPoints) DrawDebugSphere(GetWorld(),Position,Radius*100.0,12,Submerged>0.0 ? FColor::Cyan : FColor::Silver,false,0.0f);
        if (Submerged <= 0.0) continue;
        const double Wet = Submerged / Volume;
        const FVector Velocity = Body->GetPhysicsLinearVelocityAtPoint(Position)/100.0;
        const double Waterline = FMath::Clamp(Depth-Radius,-Radius,Radius);
        const double Stiffness = WaterDensity*Gravity*PI*FMath::Max(0.0,Radius*Radius-Waterline*Waterline);
        const double Damping = 2.0*DampingRatio*FMath::Sqrt(Stiffness*Mass/Points.Num());
        const double Lift = WaterDensity*Gravity*Submerged;
        // 阻尼仅消耗相对水面升降速度；限制瞬时阻尼，避免深潜时产生过大拉力。
        const double DampingForce = FMath::Clamp(-Damping*(Velocity.Z-Surface.VerticalSpeedMeters),-Lift,Lift*2.0);
        FVector ForceNewtons(-Velocity.X,-Velocity.Y,0.0);
        ForceNewtons *= Mass/Points.Num()*HorizontalDrag*Wet;
        ForceNewtons.Z = Lift+DampingForce;
        // UE 力使用千克·厘米/秒²，只在施力边界由牛顿转换。
        Body->AddForceAtLocation(ForceNewtons*100.0,Position);
    }
    SubmergedRatio = TotalVolume>0.0 ? float(WetVolume/TotalVolume) : 0.00f;
    UpdateWaterState(WetVolume>0.0);
    if (bIsInWater)
    {
        Body->WakeAllRigidBodies();
        Body->AddTorqueInRadians(-Body->GetPhysicsAngularVelocityInRadians()*AngularDrag*SubmergedRatio,NAME_None,true);
    }
}
