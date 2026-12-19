#include "LxRainInteraction.h"
#include "LxWorldInfoManager.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

ALxRainShelter::ALxRainShelter()
{
	Cover=CreateDefaultSubobject<UBoxComponent>(TEXT("遮雨盒"));
	SetRootComponent(Cover);
	Cover->SetBoxExtent(FVector(150,100,8));
	Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cover->SetCanEverAffectNavigation(false);
}

double LxRain::SurfaceHeight(UWorld& World,FVector Point,FVector2D Slope,const TArray<TWeakObjectPtr<ALxRainShelter>>& Shelters)
{
	const FVector Up(Slope.X,Slope.Y,1);
	const FVector Start=Point+Up*10000.00, End=Point-Up*1800.00;
	static const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic)|ECC_TO_BITFIELD(ECC_WorldDynamic));
	FHitResult Hit;
	double Height=-1.e9;
	if (World.LineTraceSingleByObjectType(Hit,Start,End,Objects,FCollisionQueryParams(SCENE_QUERY_STAT(RainExposure),true)))
		Height=Hit.ImpactPoint.Z;
	for (const auto& Weak : Shelters)
	{
		const ALxRainShelter* Shelter=Weak.Get();
		if (!Shelter) continue;
		const auto* Box=Shelter->Cover.Get();
		const FTransform Transform=Box->GetComponentTransform();
		const FVector A=Transform.InverseTransformPosition(Start), B=Transform.InverseTransformPosition(End);
		const FVector Extent=Box->GetUnscaledBoxExtent();
		FVector Contact,Normal;
		float Time;
		if (FMath::LineExtentBoxIntersection(FBox(-Extent,Extent),A,B,FVector::ZeroVector,Contact,Normal,Time))
			Height=FMath::Max(Height,Transform.TransformPosition(Contact).Z);
	}
	return Height;
}

ALxRainPuddle::ALxRainPuddle()
{
	PrimaryActorTick.bCanEverTick=true;
	PrimaryActorTick.TickInterval=0.12f;
	Surface=CreateDefaultSubobject<UDecalComponent>(TEXT("地面积水"));
	SetRootComponent(Surface);
	Surface->DecalSize=FVector(12,150,150);
	Surface->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/项目内容/环境/天气/石板积水.石板积水"));
	Surface->SetDecalMaterial(Mat.Object);
}

void ALxRainPuddle::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode()==NM_DedicatedServer) { SetActorTickEnabled(false); return; }
	Surface->SetWorldRotation(FRotator(-90,0,0));
	const float Radius=FMath::Clamp(RadiusMeters,0.30f,6.00f)*100.00f;
	Surface->DecalSize=FVector(12,Radius*1.10f,Radius*1.10f);
	Material=Surface->CreateDynamicMaterialInstance();
	const FVector P=GetActorLocation();
	if (Material) Material->SetVectorParameterValue(TEXT("Patch"),FLinearColor(P.X,P.Y,Radius,0));
}

void ALxRainPuddle::Footstep(FVector Location)
{
	if (Material && Water>0.04f)
		Material->SetVectorParameterValue(TEXT("Impact"),FLinearColor(Location.X,Location.Y,GetWorld()->GetTimeSeconds(),1));
}

void ALxRainPuddle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* Systems=ULxGameInstanceSubsystem::GetInstance(GetWorld());
	const auto* Clock=Systems?Systems->GetWorldInfoManager():nullptr;
	if (!Clock || !Material) return;
	const FVector P=GetActorLocation();
	const auto Weather=Clock->GetLocalWeather(FVector2D(P.X,P.Y)/100.00);
	float Rain=Weather.Rain;
	if (Rain>0.001f)
	{
		TArray<TWeakObjectPtr<ALxRainShelter>> Covers;
		for (TActorIterator<ALxRainShelter> It(GetWorld());It;++It) Covers.Add(*It);
		if (LxRain::SurfaceHeight(*GetWorld(),P,-Weather.Wind/12.00,Covers)>P.Z+12.00) Rain=0.00f;
	}
	Wetness=FMath::Clamp(Wetness+(Rain*.13f-(1-Rain)*.014f)*DeltaSeconds,0.f,1.f);
	Water=FMath::Clamp(Water+(Rain*Wetness*.08f-(1-Rain)*.008f)*DeltaSeconds,0.f,1.f);
	Surface->SetVisibility(Wetness>0.001f || Water>0.001f);
	if (!Surface->IsVisible()) return;
	Material->SetVectorParameterValue(TEXT("State"),FLinearColor(Wetness,Water,Rain,GetWorld()->GetTimeSeconds()));
	TArray<FOverlapResult> Hits;
	const float Radius=RadiusMeters*100;
	GetWorld()->OverlapMultiByObjectType(Hits,P,FQuat::Identity,FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeSphere(Radius));
	TSet<TWeakObjectPtr<AActor>> Present;
	for (const auto& H : Hits)
	{
		AActor* Other=H.GetActor();
		if (!Other || Present.Contains(Other)) continue;
		FVector Center,Extent;
		Other->GetActorBounds(true,Center,Extent);
		if (FMath::Abs(Center.Z-Extent.Z-P.Z)>25.00 || FVector::DistSquaredXY(P,Center)>FMath::Square(Radius*.90f)) continue;
		Present.Add(Other);
		const FVector* Previous=Footprints.Find(Other);
		if (!Previous || FVector::DistSquaredXY(Center,*Previous)>FMath::Square(65.00))
		{
			Footstep(Center);
			Footprints.Add(Other,Center);
		}
	}
	for (auto It=Footprints.CreateIterator();It;++It) if (!Present.Contains(It.Key())) It.RemoveCurrent();
}
