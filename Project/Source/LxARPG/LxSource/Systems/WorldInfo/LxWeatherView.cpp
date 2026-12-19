#include "LxWeatherView.h"
#include "LxWeatherBuildSubsystem.h"
#include "LxRainInteraction.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "LxWorldInfoManager.h"
#include "LxARPG/LxSource/Systems/LxGameInstanceSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 开发构建可在同一视点来回测量原版球体与面片。 */
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<int32> CVarRainReference(TEXT("lx.Weather.ReferenceRain"),0,
		TEXT("1 使用旧球体雨幕作性能对照，0 使用当前雨水交互。"));
#endif
	/** 以同一批次更新已有实例，仅在数量变化时增减。 */
	void SetInstances(UInstancedStaticMeshComponent& Mesh,const TArray<FTransform>& Values)
	{
		const int32 Count = Mesh.GetInstanceCount();
		if (Count == 0 && Values.IsEmpty()) return;
		for (int32 I=Count-1; I>=Values.Num(); --I) Mesh.RemoveInstance(I);
		const int32 Shared = FMath::Min(Count,Values.Num());
		if (Shared > 0)
			Mesh.BatchUpdateInstancesTransforms(0,MakeArrayView(Values).Left(Shared),true,true,true);
		for (int32 I=Shared; I<Values.Num(); ++I) Mesh.AddInstance(Values[I],true);
	}

	/** 将运动粒子循环放置在玩家四周的世界坐标盒内。 */
	double Wrap(double Offset,double Center,double Width)
	{
		const double Position = (Offset-Center)/Width+0.50;
		return Center+Width*(Position-FMath::FloorToDouble(Position)-0.50);
	}
}

ULxWeatherView::ULxWeatherView()
{
	PrimaryComponentTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Sphere = Shape.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> Parameters(TEXT("/Game/项目内容/环境/天气/天空天气参数.天空天气参数"));
	WeatherParameters = Parameters.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rain(TEXT("/Game/项目内容/环境/天气/雨滴面片.雨滴面片"));
	RainMaterial = Rain.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Snow(TEXT("/Game/项目内容/环境/天气/雪花面片.雪花面片"));
	SnowMaterial = Snow.Object;
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> System(TEXT("/Game/项目内容/环境/天气/近景雨幕.近景雨幕"));
	RainSystem = System.Object;
}

void ULxWeatherView::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode()==NM_DedicatedServer || !Sphere)
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (WeatherParameters)
	{
		SkyParameters = GetWorld()->GetParameterCollectionInstance(WeatherParameters);
		for (TActorIterator<AVolumetricCloud> It(GetWorld()); SkyParameters && It; ++It)
		{
			const auto* Layer = It->FindComponentByClass<UVolumetricCloudComponent>();
			if (Layer) { SkyParameters->SetScalarParameterValue(TEXT("StormBaseKm"),Layer->LayerBottomAltitude); break; }
		}
	}
	if (RainSystem)
	{
		// 进入世界后即安排共享资源与发射器，晴天也可以完成预初始化。
		for (const auto Job : {ELxWeatherBuildJob::RoofTexture, ELxWeatherBuildJob::RainMaterial,
			ELxWeatherBuildJob::SnowMaterial, ELxWeatherBuildJob::RainEmitter, ELxWeatherBuildJob::SnowEmitter})
			QueueBuildJob(Job);
	}
	QueueBuildJob(ELxWeatherBuildJob::Lightning);
	if (RainSystem)
	{
		RainState.bQueued = QueueBuildJob(ELxWeatherBuildJob::PrepareRain);
		SnowState.bQueued = QueueBuildJob(ELxWeatherBuildJob::PrepareSnow);
	}
}

bool ULxWeatherView::QueueBuildJob(ELxWeatherBuildJob Job)
{
	auto* Builder = GetWorld()->GetSubsystem<ULxWeatherBuildSubsystem>();
	return Builder && Builder->Enqueue(*this, Job);
}

UMaterialInstanceDynamic* ULxWeatherView::BuildPrecipitationMaterial(UMaterialInterface* Material)
{
	auto* Instance = Material ? UMaterialInstanceDynamic::Create(Material, this) : nullptr;
	if (Instance) Instance->SetTextureParameterValue(TEXT("HeightMap"), RoofTexture);
	return Instance;
}

UNiagaraComponent* ULxWeatherView::BuildEmitter(UMaterialInstanceDynamic* Material, float Lifetime,
	FVector2D MinSize, FVector2D MaxSize)
{
	auto* Emitter = NewObject<UNiagaraComponent>(GetOwner(), NAME_None, RF_Transient);
	Emitter->SetAutoActivate(false);
	Emitter->SetAsset(RainSystem);
	Emitter->SetCastShadow(false);
	Emitter->SetSystemFixedBounds(FBox(FVector(-1800, -1800, -1600), FVector(1800, 1800, 500)));
	Emitter->SetVariableMaterial(TEXT("User.RainMaterial"), Material);
	Emitter->SetVariableFloat(TEXT("User.Snow Lifetime"), Lifetime);
	Emitter->SetVariableVec2(TEXT("User.Snow Scale Min"), MinSize);
	Emitter->SetVariableVec2(TEXT("User.Snow Scale Max"), MaxSize);
	Emitter->SetVariableFloat(TEXT("User.Snow Spawn Rate"), 0.00f);
	Emitter->RegisterComponent();
	return Emitter;
}

void ULxWeatherView::RunBuildJob(ELxWeatherBuildJob Job)
{
	switch (Job)
	{
	case ELxWeatherBuildJob::RoofTexture:
		RoofTexture = UTexture2D::CreateTransient(16, 16, PF_R32_FLOAT);
		RoofTexture->SRGB = false;
		RoofTexture->Filter = TF_Nearest;
		RoofTexture->UpdateResource();
		break;
	case ELxWeatherBuildJob::RainMaterial:
		DropMaterial = BuildPrecipitationMaterial(RainMaterial);
		break;
	case ELxWeatherBuildJob::SnowMaterial:
		FlakeMaterial = BuildPrecipitationMaterial(SnowMaterial);
		break;
	case ELxWeatherBuildJob::RainEmitter:
		Drops = BuildEmitter(DropMaterial, 0.60f, FVector2D(1.30, 18.00), FVector2D(1.60, 21.00));
		break;
	case ELxWeatherBuildJob::SnowEmitter:
		Snowflakes = BuildEmitter(FlakeMaterial, 4.00f, FVector2D(1.60, 1.60), FVector2D(4.00, 4.00));
		break;
	case ELxWeatherBuildJob::Lightning:
		Flash = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		Flash->SetMobility(EComponentMobility::Movable);
		Flash->SetCastShadows(false);
		Flash->SetLightColor(FLinearColor(0.77f, 0.85f, 1.00f));
		Flash->SetIntensity(0.00f);
		Flash->RegisterComponent();
		break;
	case ELxWeatherBuildJob::PrepareRain:
		AdvanceEmitter(Drops, RainState);
		break;
	case ELxWeatherBuildJob::PrepareSnow:
		AdvanceEmitter(Snowflakes, SnowState);
		break;
	case ELxWeatherBuildJob::MistVolume:
	{
		bMistQueued = false;
		const int32 Index = MistVolumes.Num();
		if (!MistTargets.IsValidIndex(Index)) break;
		auto* Mist = NewObject<ULocalFogVolumeComponent>(GetOwner(), NAME_None, RF_Transient);
		Mist->SetMobility(EComponentMobility::Movable);
		Mist->SetFogStartDistance(1000.00f);
		Mist->SetHeightFogFalloff(70.00f);
		Mist->SetVisibility(false);
		ApplyMistTarget(*Mist, MistTargets[Index]);
		Mist->RegisterComponent();
		MistVolumes.Add(Mist);
		QueueNextMist();
		break;
	}
	case ELxWeatherBuildJob::ReferenceRain:
		BuildReferenceRain();
		break;
	}
}

void ULxWeatherView::RequestEmitter(UNiagaraComponent& Emitter, FEmitterState& State,
	float Amount, float MaximumSpawnRate, ELxWeatherBuildJob Job)
{
	State.bWanted = Amount > 0.001f;
	if (!FMath::IsNearlyEqual(Amount, State.Amount, 0.0001f))
	{
		Emitter.SetVariableFloat(TEXT("User.Snow Spawn Rate"), Amount * MaximumSpawnRate);
		State.Amount = Amount;
	}
	if (!State.bWanted && Emitter.IsActive()) Emitter.DeactivateImmediate();
	if (State.bQueued || (State.bPrepared && (!State.bWanted || Emitter.IsActive()))) return;
	State.bQueued = QueueBuildJob(Job);
}

void ULxWeatherView::AdvanceEmitter(UNiagaraComponent* Emitter, FEmitterState& State)
{
	State.bQueued = false;
	if (!Emitter || Emitter->IsActive() || (State.bPrepared && !State.bWanted)) return;
	State.bPrepared = true;
	// 让 Niagara 自己完成编译收尾和渲染就绪检查。晴天时使用零粒子预热，再立即停止。
	Emitter->Activate();
	if (!State.bWanted && Emitter->IsActive()) Emitter->DeactivateImmediate();
}

void ULxWeatherView::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(SkyParameters))
	{
		for (int32 Index=0; Index<4; ++Index)
		{
			SkyParameters->SetVectorParameterValue(*FString::Printf(TEXT("StormRegion%d"),Index),FLinearColor::Transparent);
			SkyParameters->SetVectorParameterValue(*FString::Printf(TEXT("ShadowRegion%d"),Index),FLinearColor::Transparent);
		}
	}
	Super::EndPlay(Reason);
}

void ULxWeatherView::UpdatePrecipitation(FVector Camera,const FLxLocalWeather& Weather)
{
	if (!RoofTexture || !Drops || !Snowflakes) return;
	const bool Raining=Weather.Rain>0.001f && DropMaterial;
	const bool Snowing=Weather.Snow>0.001f && FlakeMaterial;
	RequestEmitter(*Drops, RainState, Raining ? Weather.Rain : 0.00f, 9750.00f, ELxWeatherBuildJob::PrepareRain);
	RequestEmitter(*Snowflakes, SnowState, Snowing ? Weather.Snow : 0.00f, 850.00f, ELxWeatherBuildJob::PrepareSnow);
	if (!Raining && !Snowing)
	{
		NextRow=INDEX_NONE;
		RefreshAt=0.00;
		return;
	}
	const FVector2D Slope=-Weather.Wind/12.00;
	const double Now=GetWorld()->GetTimeSeconds();
	constexpr int32 Size=16;
	constexpr double Width=2000.00;
	const bool Moved=FVector::DistSquared(Camera,SamplingOrigin)>FMath::Square(150.00);
	if (NextRow==INDEX_NONE && (Now>=RefreshAt || Moved || (Slope-SamplingSlope).SizeSquared()>0.01))
	{
		SamplingOrigin=Camera.GridSnap(50.00);
		SamplingSlope=Slope;
		PendingHeights.SetNumUninitialized(Size*Size);
		Covers.Reset();
		for (TActorIterator<ALxRainShelter> It(GetWorld());It;++It) Covers.Add(*It);
		NextRow=0;
	}
	if (NextRow!=INDEX_NONE)
	{
		const int32 End=FMath::Min(NextRow+2,Size);
		for (;NextRow<End;++NextRow)
			for (int32 X=0;X<Size;++X)
			{
				const FVector Point=SamplingOrigin+FVector((X+.5-Size*.5)*Width/Size,(NextRow+.5-Size*.5)*Width/Size,0);
				PendingHeights[NextRow*Size+X]=LxRain::SurfaceHeight(*GetWorld(),Point,SamplingSlope,Covers);
			}
		if (NextRow==Size)
		{
			static const FUpdateTextureRegion2D Region(0,0,0,0,Size,Size);
			uint8* Pixels=new uint8[Size*Size*sizeof(float)];
			FMemory::Memcpy(Pixels,PendingHeights.GetData(),Size*Size*sizeof(float));
			RoofTexture->UpdateTextureRegions(0,1,&Region,Size*sizeof(float),sizeof(float),Pixels,
				[](uint8* Data,const FUpdateTextureRegion2D*) { delete[] Data; });
			for (auto* Material : {DropMaterial.Get(),FlakeMaterial.Get()})
			{
				if (!Material) continue;
				Material->SetVectorParameterValue(TEXT("Grid"),FLinearColor(SamplingOrigin.X,SamplingOrigin.Y,SamplingOrigin.Z,Width));
				Material->SetVectorParameterValue(TEXT("Slope"),FLinearColor(SamplingSlope.X,SamplingSlope.Y,0,0));
			}
			NextRow=INDEX_NONE;
			RefreshAt=Now+0.75;
		}
	}
	const FVector Velocity(Weather.Wind.X*100,Weather.Wind.Y*100,-1200);
	const FVector Origin=Camera-Velocity*.30;
	if (Raining) Drops->SetWorldLocation(Origin);
	if (Snowing) Snowflakes->SetWorldLocation(Origin);
	if (Weather.Wind != LastRainWind)
	{
		Drops->SetVariableVec3(TEXT("User.RainVelocity"),Velocity);
		// 雪的水平与竖直速度同比例降低，缓慢飘落并沿同一斜线受屋顶遮挡。
		Snowflakes->SetVariableVec3(TEXT("User.RainVelocity"),Velocity*.15);
		LastRainWind=Weather.Wind;
	}
}

void ULxWeatherView::BuildReferenceRain()
{
	bReferenceQueued = false;
#if !UE_BUILD_SHIPPING
	if (CVarRainReference.GetValueOnGameThread() == 0 || ReferenceDrops) return;
	ReferenceDrops=NewObject<UInstancedStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
	ReferenceDrops->SetStaticMesh(Sphere);
	ReferenceDrops->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/项目内容/环境/天气/雨丝.雨丝")));
	ReferenceDrops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ReferenceDrops->SetCanEverAffectNavigation(false);
	ReferenceDrops->SetCastShadow(false);
	ReferenceDrops->SetMobility(EComponentMobility::Movable);
	ReferenceDrops->RegisterComponent();
#endif
}

void ULxWeatherView::UpdateReferenceRain(FVector Camera,const FLxLocalWeather& Weather,double Seconds)
{
#if !UE_BUILD_SHIPPING
	if (!ReferenceDrops)
	{
		if (!bReferenceQueued && Weather.Rain > 0.001f)
			bReferenceQueued = QueueBuildJob(ELxWeatherBuildJob::ReferenceRain);
		return;
	}
	TArray<FTransform> Instances;
	const int32 Count=FMath::RoundToInt(Weather.Rain*1560.00f);
	Instances.Reserve(Count);
	FRandomStream Pattern(7819);
	const FVector Velocity(Weather.Wind.X,Weather.Wind.Y,-12.00);
	const FQuat Tilt=FQuat::FindBetweenNormals(FVector::UpVector,-Velocity.GetSafeNormal());
	for (int32 I=0; I<Count; ++I)
	{
		const double X=Pattern.FRand()*1200.00;
		const double Y=Pattern.FRand()*1200.00;
		const double Z=Pattern.FRand()*700.00;
		const FVector P(Wrap(X+WindOffset.X,Camera.X,1200.00),Wrap(Y+WindOffset.Y,Camera.Y,1200.00),
			Wrap(Z-1200.00*Seconds,Camera.Z,700.00));
		Instances.Emplace(Tilt,P,FVector(0.013,0.013,0.20));
	}
	SetInstances(*ReferenceDrops,Instances);
#endif
}

void ULxWeatherView::UpdatePrecipitationMist(const TArray<FLxWeatherFront>& Fronts,FVector Camera)
{
	const double Now=GetWorld()->GetTimeSeconds();
	const FVector2D CameraMeters(Camera.X/100.00,Camera.Y/100.00);
	const auto IsRelevant = [CameraMeters](const FLxWeatherFront& Front)
	{
		return FMath::Max(Front.Strength.Rain, Front.Strength.Snow) >= 0.005f
			&& FVector2D::Distance(CameraMeters, Front.Center) <= Front.Radius + 3500.00;
	};
	// 扩容期间，天气变晴或离开天气区域时提前撤销未完成的雾体请求。
	if (Now < NextMistUpdate && (!bMistQueued || Fronts.ContainsByPredicate(IsRelevant))) return;
	NextMistUpdate=Now+0.25;
	MistTargets.Reset();
	for (const FLxWeatherFront& Front : Fronts)
	{
		if (!IsRelevant(Front)) continue;
		const double Step=FMath::Max(12.00,Front.Radius*0.24);
		const FVector2D Anchor(FMath::GridSnap(Front.Center.X,Step),FMath::GridSnap(Front.Center.Y,Step));
		for (int32 Y=-3; Y<=3; ++Y)
		for (int32 X=-3; X<=3; ++X)
		{
			const FVector2D XY=Anchor+FVector2D(X,Y)*Step;
			if (FVector2D::Distance(XY,Front.Center)>Front.Radius*0.78) continue;
			const auto Sample=LxWeather::Sample(MakeArrayView(&Front,1),XY);
			const float Amount=FMath::Max(Sample.Rain,Sample.Snow);
			if (Amount<0.015f) continue;
			MistTargets.Add({XY, Step, Front.TerrainHeightMeters, Amount, Sample.Snow > Sample.Rain});
		}
	}
	const int32 InUse = FMath::Min(MistVolumes.Num(), MistTargets.Num());
	for (int32 Index = 0; Index < InUse; ++Index)
		ApplyMistTarget(*MistVolumes[Index], MistTargets[Index]);
	for (int32 Index = InUse; Index < MistVolumes.Num(); ++Index)
		MistVolumes[Index]->SetVisibility(false);
	QueueNextMist();
}

void ULxWeatherView::QueueNextMist()
{
	if (!bMistQueued && MistVolumes.Num() < MistTargets.Num())
		bMistQueued = QueueBuildJob(ELxWeatherBuildJob::MistVolume);
}

void ULxWeatherView::ApplyMistTarget(ULocalFogVolumeComponent& Mist, const FMistTarget& Target)
{
	const FVector Previous = Mist.GetComponentLocation();
	const FVector Top(Target.CenterMeters.X * 100.00, Target.CenterMeters.Y * 100.00, 300000.00);
	if (!Mist.IsVisible() || !FVector2D(Previous).Equals(FVector2D(Top), 0.10))
	{
		FHitResult Ground;
		double GroundZ = Target.GroundMeters * 100.00;
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Top, FVector(Top.X, Top.Y, -20000.00),
			FCollisionObjectQueryParams(ECC_WorldStatic)))
			GroundZ = Ground.ImpactPoint.Z;
		Mist.SetWorldLocation(FVector(Top.X, Top.Y, GroundZ + 300.00));
	}
	Mist.SetWorldScale3D(FVector(Target.StepMeters * 113.00 / ULocalFogVolumeComponent::GetBaseVolumeSize()));
	Mist.SetFogAlbedo(Target.bSnow ? FLinearColor(.94f,.97f,1.f) : FLinearColor(.79f,.85f,.90f));
	Mist.SetFogEmissive(Target.bSnow ? FLinearColor(.18f,.20f,.22f) : FLinearColor(.10f,.13f,.16f));
	Mist.SetRadialFogExtinction(Target.Amount * (Target.bSnow ? .055f : .042f));
	Mist.SetHeightFogExtinction(Target.Amount * (Target.bSnow ? .090f : .075f));
	Mist.SetVisibility(true);
}

void ULxWeatherView::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime,TickType,TickFunction);
	const auto* Global = ULxGameInstanceSubsystem::GetInstance(GetWorld());
	const auto* Info = Global ? Global->GetWorldInfoManager() : nullptr;
	auto* Player = Cast<APlayerController>(GetOwner()->GetOwner());
	if (!Info || !Player)
	{
		// 主菜单还没有世界天气快照时，仍可重试引擎尚未就绪的预初始化。
		UpdatePrecipitation(FVector::ZeroVector, {});
		return;
	}
	FVector Camera;
	FRotator Rotation;
	Player->GetPlayerViewPoint(Camera,Rotation);
	const auto Fronts = Info->GetWeatherFronts();
	UpdatePrecipitationMist(Fronts,Camera);
	const double Seconds = Info->GetWorldTime().TotalGameSeconds/60.00;
	static const FName Regions[] = {TEXT("StormRegion0"),TEXT("StormRegion1"),TEXT("StormRegion2"),TEXT("StormRegion3")};
	static const FName Shadows[] = {TEXT("ShadowRegion0"),TEXT("ShadowRegion1"),TEXT("ShadowRegion2"),TEXT("ShadowRegion3")};
	float StrongestFlash = 0.00f;
	for (int32 Index=0; Index<UE_ARRAY_COUNT(Regions); ++Index)
	{
		if (!Fronts.IsValidIndex(Index))
		{
			if (SkyParameters) SkyParameters->SetVectorParameterValue(Regions[Index],FLinearColor::Transparent);
			if (SkyParameters) SkyParameters->SetVectorParameterValue(Shadows[Index],FLinearColor::Transparent);
			continue;
		}
		const auto& Front = Fronts[Index];
		const double RadiusKm = 2.50*(Front.bHarbor ? 8.00 : FMath::Clamp(Front.Radius*0.008,1.20,4.50));
		if (SkyParameters)
			SkyParameters->SetVectorParameterValue(Regions[Index],FLinearColor(Front.Center.X*0.001,Front.Center.Y*0.001,Front.Strength.Cloud,RadiusKm));
		if (SkyParameters)
			SkyParameters->SetVectorParameterValue(Shadows[Index],FLinearColor(Front.Center.X*0.001,Front.Center.Y*0.001,Front.Strength.Cloud,Front.Radius*0.001));
		const FVector Base(Front.Center.X*100.00,Front.Center.Y*100.00,Front.CloudHeight*100.00);
		if (Flash && Front.Strength.Lightning>StrongestFlash)
		{
			StrongestFlash = Front.Strength.Lightning;
			Flash->SetWorldLocation(Base);
			Flash->SetAttenuationRadius((Front.Radius+Front.CloudHeight)*100.00);
		}
	}
	if (SkyParameters) SkyParameters->SetScalarParameterValue(TEXT("StormDrift"),Seconds);
	if (Flash) Flash->SetIntensity(StrongestFlash*24000000.00f);
	const auto Weather = LxWeather::Sample(Fronts,FVector2D(Camera.X,Camera.Y)/100.00);
	#if !UE_BUILD_SHIPPING
	if (CVarRainReference.GetValueOnGameThread()!=0)
	{
		FLxLocalWeather SnowOnly=Weather;
		SnowOnly.Rain=0.00f;
		UpdatePrecipitation(Camera,SnowOnly);
		UpdateReferenceRain(Camera,Weather,Seconds);
	}
	else
#endif
	{
		if (ReferenceDrops && ReferenceDrops->GetInstanceCount()>0) ReferenceDrops->ClearInstances();
		UpdatePrecipitation(Camera,Weather);
	}
	WindOffset += Weather.Wind*(DeltaTime*100.00);
	WindOffset.X = FMath::Fmod(WindOffset.X,1200.00);
	WindOffset.Y = FMath::Fmod(WindOffset.Y,1200.00);

}
