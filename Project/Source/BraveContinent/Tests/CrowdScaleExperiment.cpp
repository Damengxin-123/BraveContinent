#include "Tests/CrowdScaleExperiment.h"

#include "Algo/BinarySearch.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimRuntimeTransformProviderData.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedSkinnedMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "MassEntitySubsystem.h"
#include "MassExecutionContext.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogCrowdScaleExperiment, Log, All);

namespace
{
	// 米转为 UE 的厘米坐标，仅用于与世界变换或距离查询交互。
	constexpr double CrowdCentimetersPerMeter = 100.00;
	// 两组均为预热三秒、采样十二秒。
	constexpr double WarmupS = 3.00;
	constexpr double CaptureS = 12.00;
	// 路线布局为四排四列，每个场地放四条路线。
	constexpr int32 RouteGridSide = 4;
	constexpr int32 RingsPerYard = 4;
	constexpr int32 RouteCount = RouteGridSide * RouteGridSide * RingsPerYard;
	// 试玩场地使用更紧凑的环道及目标阵列，方便从地面观察。
	constexpr int32 PreviewYardGridSide = 2;
	constexpr int32 PreviewTargetColumns = 4;
	constexpr int32 PreviewTargetRows = 3;
	constexpr float PreviewYardSpacingM = 20.00f;
	constexpr float PreviewTargetSpacingM = 9.50f;
	// 场景样条行人的步行速度，单位为米每秒。
	constexpr double PedestrianSpeedM = 1.45;
	// 怪物场地使多个敌对目标与多个方向的追击同屏可见。
	constexpr int32 TargetColumns = 9;
	constexpr int32 TargetRows = 8;
	// 动画提供器中移动、待机与攻击序列的声明顺序。
	constexpr int32 MoveClip = 0;
	constexpr int32 IdleClip = 1;
	constexpr int32 AttackClip = 2;
	// 每秒采样三十次，实例切换姿势时复用已提交的骨骼矩阵。
	constexpr float PoseSampleRate = 30.00f;
	// 切换滞回区间，防止距离边界附近频繁更换实例。
	constexpr double FarHysteresisM = 2.00;
	// 怪物使用平面感知和近战范围，单位为米。
	constexpr float SenseM = 18.00f;
	constexpr float AttackM = 1.65f;
	constexpr float StopM = 1.45f;
	// 停步附近的数值误差不应反复启动行走动画。
	constexpr double StopToleranceM = 0.01;
	constexpr float ChaseMPerS = 3.25f;
	// 索敌错开执行，冷却从攻击结束时开始计。
	constexpr float SearchS = 0.35f;
	constexpr float CooldownS = 1.00f;
	// 实验每次有效命中扣除固定生命值。
	constexpr float DamagePerHit = 7.00f;

	/** 将以原点为中心的格点放置于世界平面，间距单位为米。 */
	FVector GridPoint(int32 Index, int32 Columns, int32 Rows, float SpacingM)
	{
		return FVector(Index % Columns - (Columns - 1) * 0.50,
			Index / Columns - (Rows - 1) * 0.50, 0.0) * (SpacingM * CrowdCentimetersPerMeter);
	}

	/** 把固定圆形路线上的相位转成位置和切线朝向。 */
	void EvaluateRoute(const FCrowdExperimentRoute& Route, FCrowdExperimentPose& Pose)
	{
		const FVector Direction(FMath::Cos(Route.Angle), FMath::Sin(Route.Angle), 0.0);
		Pose.Position = Route.Center + Direction * (Route.RadiusM * CrowdCentimetersPerMeter);
		const double Tangent = Route.Angle + (Route.AngularSpeed > 0.0 ? UE_HALF_PI : -UE_HALF_PI);
		Pose.Yaw = FMath::RadiansToDegrees(Tangent);
	}

	/** 读取已排序的样本分位数。 */
	double Percentile(const TArray<double>& Sorted, double Fraction)
	{
		const int32 Index = FMath::Clamp(FMath::CeilToInt(Fraction * Sorted.Num()) - 1, 0, Sorted.Num() - 1);
		return Sorted[Index];
	}
}

ACrowdExperimentTarget::ACrowdExperimentTarget()
{
	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TargetMarker"));
	SetRootComponent(Marker);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetRelativeScale3D(FVector(0.58, 0.58, 1.10));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Marker->SetStaticMesh(Cylinder.Object);
	SetCanBeDamaged(true);
}

float ACrowdExperimentTarget::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	const float AcceptedDamage = FMath::Clamp(DamageAmount, 0.00f, Health);
	Health -= AcceptedDamage;
	return Super::TakeDamage(AcceptedDamage, DamageEvent, EventInstigator, DamageCauser);
}

ACrowdScaleExperiment::ACrowdScaleExperiment()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Scene")));
	Instances = CreateDefaultSubobject<UInstancedSkinnedMeshComponent>(TEXT("CrowdInstances"));
	Instances->SetupAttachment(RootComponent);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetMobility(EComponentMobility::Movable);
	FarPedestrianInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FarPedestrianInstances"));
	FarPedestrianInstances->SetupAttachment(RootComponent);
	FarPedestrianInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarPedestrianInstances->SetMobility(EComponentMobility::Movable);
	FarPedestrianInstances->SetNumCustomDataFloats(1);
	Overview = CreateDefaultSubobject<UCameraComponent>(TEXT("Overview"));
	Overview->SetupAttachment(RootComponent);
	Overview->SetFieldOfView(58.00f);
	Overview->SetRelativeLocation(FVector(0.00, -90.00, 125.00) * CrowdCentimetersPerMeter);
	Overview->SetRelativeRotation((-Overview->GetRelativeLocation()).Rotation());
}

void ACrowdScaleExperiment::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(false);

	UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	const bool bMonsters = Mode == ECrowdExperimentMode::Monsters;
	// 实验可通过同一游戏进程内的关卡重载切换对照组。
	const TCHAR* MonsterRenderer = GetWorld()->URL.GetOption(TEXT("CrowdMonsterRender="), TEXT("Simplified"));
	const bool bFullMonsterSkin = bMonsters && FCString::Stricmp(MonsterRenderer, TEXT("Skin")) == 0;
	UStaticMesh* FarMesh = bMonsters ? FarMonsterMesh.Get() : FarPedestrianMesh.Get();
	if (bMonsters && SimplifiedFarMonsterMesh && FCString::Stricmp(MonsterRenderer, TEXT("VAT")) != 0)
	{
		FarMesh = SimplifiedFarMonsterMesh.Get();
	}
	bUseFarRepresentation = FarMesh && !bFullMonsterSkin && !FParse::Param(FCommandLine::Get(), TEXT("CrowdExperimentFullSkin"));
	bOriginalHybrid = FParse::Param(FCommandLine::Get(), TEXT("CrowdExperimentOriginalHybrid"));
	if (bUseFarRepresentation)
	{
		const double FarDistanceM = bMonsters ? FarMonsterDistanceM : FarPedestrianDistanceM;
		FarInitialDistanceSq = FMath::Square(FarDistanceM * CrowdCentimetersPerMeter);
		FarExitDistanceSq = FMath::Square(FMath::Max(0.0, FarDistanceM - FarHysteresisM) * CrowdCentimetersPerMeter);
		FarEnterDistanceSq = FMath::Square((FarDistanceM + FarHysteresisM) * CrowdCentimetersPerMeter);
		FarPedestrianInstances->SetNumCustomDataFloats(bMonsters ? 2 : 1);
		FarPedestrianInstances->SetStaticMesh(FarMesh);
	}
	if (!Mass || !PrepareAnimation() || (bMonsters ? !SpawnTargets() : !PreparePedestrianPaths())
		|| !SpawnPopulation(Mass->GetMutableEntityManager()))
	{
		UE_LOG(LogCrowdScaleExperiment, Error, TEXT("CrowdExperiment: setup failed."));
		if (FParse::Param(FCommandLine::Get(), TEXT("CrowdExperimentQuit")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 1);
		}
		return;
	}

	StartTime = FPlatformTime::Seconds();
	LastFrameTime = StartTime;
	FrameMs.Reserve(2400);
	BatchMs.Reserve(2400);
	SetActorTickEnabled(true);
	UE_LOG(LogCrowdScaleExperiment, Display,
		TEXT("CrowdExperiment started: mode=%s entities=%d targets=%d near=%d far=%d far_enabled=%d far_mesh=%s"),
		bMonsters ? TEXT("Monsters") : TEXT("Pedestrians"), Entities.Num(), Targets.Num(),
		Instances->GetInstanceCount(), FarPedestrianInstances->GetInstanceCount(), bUseFarRepresentation,
		*GetNameSafe(FarPedestrianInstances->GetStaticMesh()));
}

bool ACrowdScaleExperiment::PrepareAnimation()
{
	const bool bMonsters = Mode == ECrowdExperimentMode::Monsters;
	USkeletalMesh* Mesh = !bMonsters && bUseFarRepresentation && !bOriginalHybrid && LodPedestrianMesh
		? LodPedestrianMesh.Get() : CharacterMesh.Get();
	if (!Mesh || !MoveAnimation || (bMonsters && (!IdleAnimation || !AttackAnimation)))
	{
		UE_LOG(LogCrowdScaleExperiment, Error, TEXT("Missing character mesh or animation."));
		return false;
	}

	const FSkeletalMeshRenderData* RenderData = Mesh->GetResourceForRendering();
	if (!RenderData || !RenderData->HasUnifiedBoneMap())
	{
		UE_LOG(LogCrowdScaleExperiment, Error, TEXT("Enable Optimize for Instancing on %s."), *GetNameSafe(Mesh));
		return false;
	}
	for (const FSkeletalMaterial& Slot : Mesh->GetMaterials())
	{
		if (!Slot.MaterialInterface || !Slot.MaterialInterface->CheckMaterialUsage_Concurrent(MATUSAGE_InstancedSkinnedMesh))
		{
			UE_LOG(LogCrowdScaleExperiment, Error, TEXT("The material %s must support Instanced Skinned Mesh."),
				*GetNameSafe(Slot.MaterialInterface));
			return false;
		}
	}

	Instances->SetSkinnedAssetAndUpdate(Mesh);
	AnimationProvider = UAnimRuntimeTransformProviderData::CreateAnimRuntimeTransformProviderData(Instances);
	if (!AnimationProvider || !BakeClip(*MoveAnimation)
		|| (bMonsters && (!BakeClip(*IdleAnimation) || !BakeClip(*AttackAnimation))))
	{
		return false;
	}
	AnimationProvider->SubmitChanges();
	Instances->SetTransformProvider(AnimationProvider);
	return true;
}

bool ACrowdScaleExperiment::BakeClip(const UAnimSequence& Clip)
{
	const USkeletalMesh* Mesh = CastChecked<USkeletalMesh>(Instances->GetSkinnedAsset());
	if (Clip.GetSkeleton() != Mesh->GetSkeleton() || Clip.GetPlayLength() <= 0.00f || Clip.IsValidAdditive())
	{
		UE_LOG(LogCrowdScaleExperiment, Error, TEXT("Unsupported animation %s."), *GetNameSafe(&Clip));
		return false;
	}

	const TArray<FMatrix44f>& InverseBindPose = Mesh->GetRefBasesInvMatrix();
	TArray<FBoneIndexType> BoneIndices;
	BoneIndices.SetNumUninitialized(InverseBindPose.Num());
	for (int32 Index = 0; Index < BoneIndices.Num(); ++Index)
	{
		BoneIndices[Index] = Index;
	}
	FBoneContainer Bones;
	Bones.InitializeTo(BoneIndices, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Mesh);

	FCachedClip& Cached = CachedClips.AddDefaulted_GetRef();
	Cached.LengthS = Clip.GetPlayLength();
	const int32 LastFrame = FMath::CeilToInt(Cached.LengthS * PoseSampleRate);
	Cached.Tracks.Reserve(LastFrame + 1);
	for (int32 Frame = 0; Frame <= LastFrame; ++Frame)
	{
		FMemMark StackMark(FMemStack::Get());
		FCompactPose Pose;
		Pose.SetBoneContainer(&Bones);
		FBlendedCurve Curves;
		Curves.InitFrom(Bones);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData Animation(Pose, Curves, Attributes);
		const double Time = FMath::Min(Frame / PoseSampleRate, Cached.LengthS);
		Clip.GetAnimationPose(Animation, FAnimExtractContext(Time, Clip.HasRootMotion()));

		FCSPose<FCompactPose> ComponentPose;
		ComponentPose.InitPose(MoveTemp(Pose));
		const FAnimRuntimeTrackAllocation Track =
			AnimationProvider->AllocateTrack(EPreviousBoneTransformUpdateMode::DuplicateCurrentToPrevious);
		if (!Track.IsValid())
		{
			return false;
		}
		const TArrayView<FCompressedBoneTransform> OutTransforms = Track.Current->GetTransforms();
		for (const FCompactPoseBoneIndex BoneIndex : ComponentPose.GetPose().ForEachBoneIndex())
		{
			const int32 Index = Bones.MakeMeshPoseIndex(BoneIndex).GetInt();
			const FMatrix44f Current(ComponentPose.GetComponentSpaceTransform(BoneIndex).ToMatrixWithScale());
			StoreCompressedBoneTransform(OutTransforms[Index], InverseBindPose[Index] * Current);
		}
		Cached.Tracks.Add(Track.Index);
	}
	return true;
}

bool ACrowdScaleExperiment::SpawnTargets()
{
	const int32 Columns = bInteractivePreview ? PreviewTargetColumns : TargetColumns;
	const int32 Rows = bInteractivePreview ? PreviewTargetRows : TargetRows;
	const int32 TargetCount = Columns * Rows;
	const float SpacingM = bInteractivePreview ? PreviewTargetSpacingM : 15.00f;
	Targets.Reserve(TargetCount);
	for (int32 Index = 0; Index < TargetCount; ++Index)
	{
		const FVector Position = GetActorLocation() + GridPoint(Index, Columns, Rows, SpacingM)
			+ FVector(0.0, 0.0, 0.55 * CrowdCentimetersPerMeter);
		ACrowdExperimentTarget* Target = GetWorld()->SpawnActor<ACrowdExperimentTarget>(Position, FRotator::ZeroRotator);
		if (!Target)
		{
			return false;
		}
		InitialHealth += Target->GetHealth();
		Targets.Add(Target);
	}
	return true;
}

bool ACrowdScaleExperiment::PreparePedestrianPaths()
{
	double LengthCm = 0.0;
	for (const AActor* PathActor : PedestrianPathActors)
	{
		USplineComponent* Path = IsValid(PathActor) ? PathActor->FindComponentByClass<USplineComponent>() : nullptr;
		if (Path && Path->GetSplineLength() > CrowdCentimetersPerMeter)
		{
			LengthCm += Path->GetSplineLength();
			PedestrianPaths.Add(Path);
			PedestrianPathEndsCm.Add(LengthCm);
		}
	}
	return PedestrianPathActors.IsEmpty() || !PedestrianPaths.IsEmpty();
}

void ACrowdScaleExperiment::EvaluatePedestrianPath(const FCrowdExperimentRoute& Route, FCrowdExperimentPose& Pose) const
{
	const USplineComponent* Path = PedestrianPaths[Route.SplineIndex];
	const double LengthCm = Path->GetSplineLength();
	const bool bReverse = Route.SplinePhaseCm > LengthCm;
	const float DistanceCm = static_cast<float>(bReverse ? 2.0 * LengthCm - Route.SplinePhaseCm : Route.SplinePhaseCm);
	Pose.Position = Path->GetLocationAtDistanceAlongSpline(DistanceCm, ESplineCoordinateSpace::World);
	const FVector Direction = Path->GetDirectionAtDistanceAlongSpline(DistanceCm, ESplineCoordinateSpace::World);
	Pose.Yaw = (bReverse ? -Direction : Direction).Rotation().Yaw;
}

bool ACrowdScaleExperiment::SpawnPopulation(FMassEntityManager& Manager)
{
	const bool bMonsters = Mode == ECrowdExperimentMode::Monsters;
	const UScriptStruct* Types[] = { FCrowdExperimentPose::StaticStruct(),
		bMonsters ? FCrowdExperimentCombat::StaticStruct() : FCrowdExperimentRoute::StaticStruct() };
	const FMassArchetypeHandle Archetype = Manager.CreateArchetype(Types);
	const int32 Count = FMath::Clamp(Population, 1, 8192);
	const auto CreationContext = Manager.BatchCreateEntities(Archetype, Count, Entities);
	if (Entities.Num() != Count)
	{
		return false;
	}
	Query = FMassEntityQuery(Manager.AsShared());
	Query.AddRequirement<FCrowdExperimentPose>(EMassFragmentAccess::ReadWrite);
	if (bMonsters)
	{
		Query.AddRequirement<FCrowdExperimentCombat>(EMassFragmentAccess::ReadWrite);
	}
	else
	{
		Query.AddRequirement<FCrowdExperimentRoute>(EMassFragmentAccess::ReadWrite);
	}
	EntityCollection = FMassArchetypeEntityCollection(Archetype, Entities, FMassArchetypeEntityCollection::NoDuplicates);

	FRandomStream Random(526);
	TArray<FTransform> Transforms;
	TArray<int32> Tracks;
	TArray<FMassEntityHandle> NearEntities;
	Transforms.Reserve(Count);
	Tracks.Reserve(Count);
	NearEntities.Reserve(Count);
	RepresentationViewLocation = GetRepresentationViewLocation();
	const int32 TargetCount = Targets.Num();
	const int32 Columns = bInteractivePreview ? PreviewTargetColumns : TargetColumns;
	const int32 Rows = bInteractivePreview ? PreviewTargetRows : TargetRows;
	const float TargetSpacingM = bInteractivePreview ? PreviewTargetSpacingM : 15.00f;
	const int32 YardGridSide = bInteractivePreview ? PreviewYardGridSide : RouteGridSide;
	const int32 LaneCount = YardGridSide * YardGridSide * RingsPerYard;
	const float YardSpacingM = bInteractivePreview ? PreviewYardSpacingM : 30.00f;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FMassEntityHandle Entity = Entities[Index];
		FCrowdExperimentPose& Pose = Manager.GetFragmentDataChecked<FCrowdExperimentPose>(Entity);
		if (bMonsters)
		{
			FCrowdExperimentCombat& Combat = Manager.GetFragmentDataChecked<FCrowdExperimentCombat>(Entity);
			const int32 Group = Index % TargetCount;
			const int32 Member = Index / TargetCount;
			const int32 MembersInGroup = 1 + (Count - 1 - Group) / TargetCount;
			const double Angle = UE_TWO_PI * Member / MembersInGroup + (Group % 7) * 0.11;
			const FVector Offset(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
			const float SpawnRadiusM = bInteractivePreview ? Random.FRandRange(3.05f, 4.10f) : Random.FRandRange(5.10f, 6.60f);
			Pose.Position = GetActorLocation() + GridPoint(Group, Columns, Rows, TargetSpacingM)
				+ Offset * (SpawnRadiusM * CrowdCentimetersPerMeter);
			Pose.Yaw = (-Offset).Rotation().Yaw;
			Combat.SearchLeftS = Random.FRandRange(0.00f, SearchS);
			PlayClip(Pose, IdleClip, Random.FRandRange(0.00f, IdleAnimation->GetPlayLength()));
		}
		else
		{
			FCrowdExperimentRoute& Route = Manager.GetFragmentDataChecked<FCrowdExperimentRoute>(Entity);
			if (!PedestrianPaths.IsEmpty())
			{
				const double PathOffsetCm = (Index + 0.50) * PedestrianPathEndsCm.Last() / Count;
				Route.SplineIndex = Algo::UpperBound(PedestrianPathEndsCm, PathOffsetCm);
				Route.SplinePhaseCm = PathOffsetCm - (Route.SplineIndex > 0 ? PedestrianPathEndsCm[Route.SplineIndex - 1] : 0.0);
				const USplineComponent* Path = PedestrianPaths[Route.SplineIndex];
				if (!Path->IsClosedLoop() && Index % 2 != 0)
				{
					Route.SplinePhaseCm = 2.0 * Path->GetSplineLength() - Route.SplinePhaseCm;
				}
				EvaluatePedestrianPath(Route, Pose);
			}
			else
			{
				const int32 Lane = Index % LaneCount;
				const int32 Member = Index / LaneCount;
				const int32 MembersInLane = 1 + (Count - 1 - Lane) / LaneCount;
				const int32 Ring = Lane % RingsPerYard;
				Route.Center = GetActorLocation() + GridPoint(Lane / RingsPerYard, YardGridSide, YardGridSide, YardSpacingM);
				Route.RadiusM = bInteractivePreview ? 3.25f + Ring * 1.65f : 5.75f + Ring * 2.50f;
				Route.Angle = UE_TWO_PI * (Member + Random.FRandRange(0.00f, 0.32f)) / MembersInLane;
				Route.AngularSpeed = (Ring % 2 == 0 ? PedestrianSpeedM : -PedestrianSpeedM) / Route.RadiusM;
				EvaluateRoute(Route, Pose);
			}
			PlayClip(Pose, MoveClip, Random.FRandRange(0.00f, MoveAnimation->GetPlayLength()));
		}
		if (bUseFarRepresentation && FVector::DistSquared(Pose.Position, RepresentationViewLocation) >= FarInitialDistanceSq)
		{
			if (!AddFarInstance(Pose))
			{
				return false;
			}
			continue;
		}

		Pose.Track = ResolveTrack(Pose);
		NearEntities.Add(Entity);
		Tracks.Add(Pose.Track);
		Transforms.Emplace(FRotator(0.0, Pose.Yaw, 0.0), Pose.Position);
	}

	const TArray<FPrimitiveInstanceId> InstanceIds = Instances->AddInstances(Transforms, Tracks, true, true);
	if (InstanceIds.Num() != NearEntities.Num() || InstanceErrors != 0)
	{
		return false;
	}
	for (int32 Index = 0; Index < NearEntities.Num(); ++Index)
	{
		Manager.GetFragmentDataChecked<FCrowdExperimentPose>(NearEntities[Index]).Instance = InstanceIds[Index];
	}
	return true;
}

void ACrowdScaleExperiment::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = FPlatformTime::Seconds();
	if (!bInteractivePreview && !bViewReady)
	{
		if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
		{
			Player->SetViewTarget(this);
			bViewReady = true;
		}
	}

	FMassEntityManager& Manager = GetWorld()->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	const double BatchStart = FPlatformTime::Seconds();
	const FVector CurrentViewLocation = GetRepresentationViewLocation();
	bRepresentationViewMoved = !CurrentViewLocation.Equals(RepresentationViewLocation);
	RepresentationViewLocation = CurrentViewLocation;
	FMassExecutionContext Execution(Manager, DeltaSeconds, false);
	Query.ForEachEntityChunk(EntityCollection, Execution, [this, DeltaSeconds](FMassExecutionContext& Context)
	{
		if (Mode == ECrowdExperimentMode::Pedestrians)
		{
			UpdatePedestrians(Context, DeltaSeconds);
		}
		else
		{
			UpdateMonsters(Context, DeltaSeconds);
		}
	});

	if (bInteractivePreview)
	{
		return;
	}
	const double Elapsed = Now - StartTime;
	if (Elapsed >= WarmupS && Elapsed < WarmupS + CaptureS)
	{
		FrameMs.Add((Now - LastFrameTime) * 1000.0);
		BatchMs.Add((FPlatformTime::Seconds() - BatchStart) * 1000.0);
	}
	LastFrameTime = Now;
	if (Now >= NextStatusTime)
	{
		ShowStatus();
		NextStatusTime = Now + 0.25;
	}
	if (!bReported && Elapsed >= WarmupS + CaptureS)
	{
		WriteResult();
	}
}

FVector ACrowdScaleExperiment::GetRepresentationViewLocation() const
{
	if (bInteractivePreview)
	{
		if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
		{
			FVector Location;
			FRotator Rotation;
			Player->GetPlayerViewPoint(Location, Rotation);
			return Location;
		}
	}
	return Overview->GetComponentLocation();
}

void ACrowdScaleExperiment::UpdatePedestrians(FMassExecutionContext& Context, float DeltaSeconds)
{
	const TArrayView<FCrowdExperimentPose> Poses = Context.GetMutableFragmentView<FCrowdExperimentPose>();
	const TArrayView<FCrowdExperimentRoute> Routes = Context.GetMutableFragmentView<FCrowdExperimentRoute>();
	for (int32 Index = 0; Index < Poses.Num(); ++Index)
	{
		FCrowdExperimentPose& Pose = Poses[Index];
		FCrowdExperimentRoute& Route = Routes[Index];
		Pose.AnimationTimeS += DeltaSeconds;
		const FVector Previous = Pose.Position;
		if (Route.SplineIndex != INDEX_NONE)
		{
			const USplineComponent* Path = PedestrianPaths[Route.SplineIndex];
			if (!IsValid(Path))
			{
				continue;
			}
			const double PeriodCm = Path->GetSplineLength() * (Path->IsClosedLoop() ? 1.0 : 2.0);
			if (PeriodCm <= UE_SMALL_NUMBER)
			{
				continue;
			}
			Route.SplinePhaseCm = FMath::Fmod(Route.SplinePhaseCm + PedestrianSpeedM * CrowdCentimetersPerMeter * DeltaSeconds, PeriodCm);
			EvaluatePedestrianPath(Route, Pose);
		}
		else
		{
			Route.Angle = FMath::Fmod(Route.Angle + Route.AngularSpeed * DeltaSeconds, UE_TWO_PI);
			EvaluateRoute(Route, Pose);
			MaxRouteErrorM = FMath::Max(MaxRouteErrorM,
				FMath::Abs(FVector::Dist2D(Pose.Position, Route.Center) / CrowdCentimetersPerMeter - Route.RadiusM));
		}
		if (!Pose.bMoved && FVector::DistSquared2D(Previous, Pose.Position) > KINDA_SMALL_NUMBER)
		{
			Pose.bMoved = true;
			++MovedCount;
		}
		UpdateRepresentation(Pose, true);
	}
}

void ACrowdScaleExperiment::UpdateMonsters(FMassExecutionContext& Context, float DeltaSeconds)
{
	const TArrayView<FCrowdExperimentPose> Poses = Context.GetMutableFragmentView<FCrowdExperimentPose>();
	const TArrayView<FCrowdExperimentCombat> States = Context.GetMutableFragmentView<FCrowdExperimentCombat>();
	const double RangeSq = FMath::Square(AttackM * CrowdCentimetersPerMeter);
	const double StopCm = StopM * CrowdCentimetersPerMeter;
	const double WalkThresholdCm = StopCm + StopToleranceM * CrowdCentimetersPerMeter;
	const float AttackLength = AttackAnimation->GetPlayLength();
	const float HitTimeS = FMath::Min(0.45f, AttackLength * 0.50f);
	for (int32 Index = 0; Index < Poses.Num(); ++Index)
	{
		FCrowdExperimentPose& Pose = Poses[Index];
		FCrowdExperimentCombat& Combat = States[Index];
		Combat.CooldownLeftS -= DeltaSeconds;
		Pose.AnimationTimeS += DeltaSeconds;

		if (Combat.AttackElapsedS >= 0.00f)
		{
			const float PreviousTime = Combat.AttackElapsedS;
			Combat.AttackElapsedS += DeltaSeconds;
			if (PreviousTime < HitTimeS && Combat.AttackElapsedS >= HitTimeS && IsTargetAlive(Combat.TargetIndex))
			{
				ACrowdExperimentTarget* Target = Targets[Combat.TargetIndex];
				if (FVector::DistSquared2D(Pose.Position, Target->GetActorLocation()) <= RangeSq
					&& UGameplayStatics::ApplyDamage(Target, DamagePerHit, nullptr, this, nullptr) > 0.00f)
				{
					++HitCount;
					if (Pose.FarInstance.IsValid())
					{
						++FarHitCount;
						if (!Combat.bHitAsFar)
						{
							Combat.bHitAsFar = true;
							++FarAttackersWithHit;
						}
					}
					if (!Combat.bHasHit)
					{
						Combat.bHasHit = true;
						++AttackersWithHit;
					}
				}
			}
			if (Combat.AttackElapsedS >= AttackLength)
			{
				Combat.AttackElapsedS = -1.00f;
				Combat.CooldownLeftS = CooldownS;
				PlayClip(Pose, IdleClip);
			}
			UpdateRepresentation(Pose, false);
			continue;
		}

		Combat.SearchLeftS -= DeltaSeconds;
		if (Combat.SearchLeftS <= 0.00f)
		{
			Combat.TargetIndex = FindNearestTarget(Pose.Position);
			Combat.SearchLeftS += SearchS;
			if (Combat.TargetIndex != INDEX_NONE)
			{
				if (!Combat.bAcquired)
				{
					Combat.bAcquired = true;
					++AcquiredCount;
				}
				if (Pose.FarInstance.IsValid() && !Combat.bAcquiredAsFar)
				{
					Combat.bAcquiredAsFar = true;
					++FarAcquiredCount;
				}
			}
		}
		if (!IsTargetAlive(Combat.TargetIndex))
		{
			PlayClip(Pose, IdleClip);
			UpdateRepresentation(Pose, false);
			continue;
		}

		const FVector PreviousPosition = Pose.Position;
		const double PreviousYaw = Pose.Yaw;
		FVector ToTarget = Targets[Combat.TargetIndex]->GetActorLocation() - Pose.Position;
		ToTarget.Z = 0.0;
		const double Distance = ToTarget.Size();
		if (Distance > UE_SMALL_NUMBER)
		{
			Pose.Yaw = ToTarget.Rotation().Yaw;
		}
		if (Distance <= AttackM * CrowdCentimetersPerMeter && Combat.CooldownLeftS <= 0.00f)
		{
			Combat.AttackElapsedS = 0.00f;
			++AttackCount;
			PlayClip(Pose, AttackClip);
		}
		else if (Distance > WalkThresholdCm)
		{
			const double Step = FMath::Min(Distance - StopCm, ChaseMPerS * CrowdCentimetersPerMeter * DeltaSeconds);
			Pose.Position += ToTarget * (Step / Distance);
			if (!Pose.bMoved && Step > 0.00)
			{
				Pose.bMoved = true;
				++MovedCount;
			}
			PlayClip(Pose, MoveClip);
		}
		else
		{
			PlayClip(Pose, IdleClip);
		}
		const bool bTransformChanged = Pose.Position != PreviousPosition || !FMath::IsNearlyEqual(Pose.Yaw, PreviousYaw);
		UpdateRepresentation(Pose, bTransformChanged);
	}
}

int32 ACrowdScaleExperiment::FindNearestTarget(const FVector& Position) const
{
	int32 BestTarget = INDEX_NONE;
	double BestDistanceSq = FMath::Square(SenseM * CrowdCentimetersPerMeter);
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		if (!IsTargetAlive(Index))
		{
			continue;
		}
		const double DistanceSq = FVector::DistSquared2D(Position, Targets[Index]->GetActorLocation());
		if (DistanceSq < BestDistanceSq)
		{
			BestTarget = Index;
			BestDistanceSq = DistanceSq;
		}
	}
	return BestTarget;
}

bool ACrowdScaleExperiment::IsTargetAlive(int32 Index) const
{
	return Targets.IsValidIndex(Index) && IsValid(Targets[Index]) && Targets[Index]->GetHealth() > 0.00f;
}

void ACrowdScaleExperiment::PlayClip(FCrowdExperimentPose& Pose, int32 Clip, float PositionS)
{
	if (Pose.Clip != Clip)
	{
		Pose.Clip = Clip;
		Pose.AnimationTimeS = PositionS;
	}
}

int32 ACrowdScaleExperiment::ResolveTrack(const FCrowdExperimentPose& Pose) const
{
	const FCachedClip& Cached = CachedClips[Pose.Clip];
	const float Position = Pose.Clip == AttackClip
		? FMath::Min(Pose.AnimationTimeS, Cached.LengthS)
		: FMath::Fmod(Pose.AnimationTimeS, Cached.LengthS);
	const int32 Frame = FMath::Min(FMath::RoundToInt(Position * PoseSampleRate), Cached.Tracks.Num() - 1);
	return Cached.Tracks[Frame];
}

void ACrowdScaleExperiment::UpdateAnimation(FCrowdExperimentPose& Pose)
{
	const int32 Track = ResolveTrack(Pose);
	if (Pose.Track == Track)
	{
		return;
	}
	if (Instances->SetInstanceAnimationIndex(Pose.Instance, Track))
	{
		Pose.Track = Track;
		++AnimationFrameChanges;
	}
	else
	{
		++InstanceErrors;
	}
}

void ACrowdScaleExperiment::UpdateInstance(const FCrowdExperimentPose& Pose)
{
	if (!Instances->SetInstanceTransform(Pose.Instance, FTransform(FRotator(0.0, Pose.Yaw, 0.0), Pose.Position), true))
	{
		++InstanceErrors;
	}
}

bool ACrowdScaleExperiment::AddFarInstance(FCrowdExperimentPose& Pose)
{
	const FTransform Transform(FRotator(0.0, Pose.Yaw, 0.0), Pose.Position);
	Pose.FarInstance = FarPedestrianInstances->AddInstanceById(Transform, true);
	if (!Pose.FarInstance.IsValid())
	{
		return false;
	}
	SetFarAnimation(Pose);
	return true;
}

void ACrowdScaleExperiment::SetFarAnimation(FCrowdExperimentPose& Pose)
{
	const double PhaseS = Pose.AnimationTimeS - GetWorld()->GetTimeSeconds();
	if (Mode == ECrowdExperimentMode::Monsters)
	{
		// 攻击按动作时间播放一次，起始相位不能按循环时长折返。
		const float Playback[] = { static_cast<float>(PhaseS), static_cast<float>(Pose.Clip) };
		FarPedestrianInstances->SetCustomDataById(Pose.FarInstance, MakeArrayView(Playback));
		++FarMonsterClipStarts[Pose.Clip];
	}
	else
	{
		const float LoopPhaseS = static_cast<float>(FMath::Fmod(PhaseS, static_cast<double>(MoveAnimation->GetPlayLength())));
		FarPedestrianInstances->SetCustomDataById(Pose.FarInstance, MakeArrayView(&LoopPhaseS, 1));
	}
	Pose.FarClip = Pose.Clip;
}

void ACrowdScaleExperiment::UpdateRepresentation(FCrowdExperimentPose& Pose, bool bTransformChanged)
{
	if (bUseFarRepresentation && (bTransformChanged || bRepresentationViewMoved))
	{
		const double DistanceSq = FVector::DistSquared(Pose.Position, RepresentationViewLocation);
		if (Pose.FarInstance.IsValid() && DistanceSq < FarExitDistanceSq)
		{
			const FTransform Transform(FRotator(0.0, Pose.Yaw, 0.0), Pose.Position);
			Pose.Track = ResolveTrack(Pose);
			Pose.Instance = Instances->AddInstance(Transform, Pose.Track, true);
			if (Pose.Instance.IsValid())
			{
				FarPedestrianInstances->RemoveInstanceById(Pose.FarInstance);
				Pose.FarInstance = FPrimitiveInstanceId();
			}
			else
			{
				++InstanceErrors;
			}
		}
		else if (!Pose.FarInstance.IsValid() && DistanceSq >= FarEnterDistanceSq)
		{
			if (AddFarInstance(Pose))
			{
				Instances->RemoveInstance(Pose.Instance);
				Pose.Instance = FPrimitiveInstanceId();
			}
			else
			{
				++InstanceErrors;
			}
		}
	}
	if (Pose.FarInstance.IsValid())
	{
		if (bTransformChanged)
		{
			const FTransform Transform(FRotator(0.0, Pose.Yaw, 0.0), Pose.Position);
			FarPedestrianInstances->UpdateInstanceTransformById(Pose.FarInstance, Transform, true);
		}
		if (Pose.FarClip != Pose.Clip)
		{
			SetFarAnimation(Pose);
		}
		return;
	}
	UpdateAnimation(Pose);
	if (bTransformChanged)
	{
		UpdateInstance(Pose);
	}
}

void ACrowdScaleExperiment::ShowStatus()
{
	if (!GEngine)
	{
		return;
	}
	const bool bMonsters = Mode == ECrowdExperimentMode::Monsters;
	FString Message = FString::Printf(TEXT("%s  |  Mass: %d  |  Skinned: %d  |  VAT: %d"),
		bMonsters ? TEXT("MONSTER COMBAT") : TEXT("PEDESTRIAN ROUTES"), Entities.Num(), Instances->GetInstanceCount(),
		FarPedestrianInstances->GetInstanceCount());
	Message += bMonsters
		? FString::Printf(TEXT("\nAcquired: %d   Hit at least once: %d   Hits: %d   VAT hits: %d"),
			AcquiredCount, AttackersWithHit, HitCount, FarHitCount)
		: FString::Printf(TEXT("\nClosed paths: %d   Moved: %d"), RouteCount, MovedCount);
	GEngine->AddOnScreenDebugMessage(592875, 0.50f, FColor::White, Message);
}

void ACrowdScaleExperiment::WriteResult()
{
	bReported = true;
	double RemainingHealth = 0.0;
	for (const ACrowdExperimentTarget* Target : Targets)
	{
		RemainingHealth += Target->GetHealth();
	}
	const double Damage = InitialHealth - RemainingHealth;
	const bool bMonsters = Mode == ECrowdExperimentMode::Monsters;
	const int32 NearCount = Instances->GetInstanceCount();
	const int32 FarCount = FarPedestrianInstances->GetInstanceCount();
	const FSkeletalMeshRenderData* NearRenderData =
		CastChecked<USkeletalMesh>(Instances->GetSkinnedAsset())->GetResourceForRendering();
	// 蒙皮实例由 GPU 逐实例选择 LOD，组件的 CPU 预测值不代表实际绘制层级。
	const int32 NearLod0Triangles = NearRenderData->LODRenderData[0].GetTotalFaces();
	const int32 NearLod1Triangles = NearRenderData->LODRenderData.Num() > 1
		? NearRenderData->LODRenderData[1].GetTotalFaces() : 0;
	const UStaticMesh* FarMesh = FarPedestrianInstances->GetStaticMesh();
	const FStaticMeshRenderData* FarRenderData = FarMesh ? FarMesh->GetRenderData() : nullptr;
	const int32 FarTriangles = FarRenderData && FarRenderData->LODResources.Num() > 0
		? FarRenderData->LODResources[0].GetNumTriangles() : 0;
	const bool bNearRendered = NearCount == 0 || (Instances->GetSceneProxy() != nullptr && AnimationProvider->IsEnabled());
	const bool bFarRendered = FarCount == 0 || FarPedestrianInstances->GetSceneProxy() != nullptr;
	const bool bRendered = bNearRendered && bFarRendered;
	const bool bBehaviorPassed = bMonsters
		? AcquiredCount == Entities.Num() && AttackersWithHit == Entities.Num() && Damage == HitCount * DamagePerHit
		: MaxRouteErrorM <= 0.01;
	const bool bFarCollisionDisabled = FarPedestrianInstances->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
	const bool bFarCombatPassed = !bMonsters || FarCount == 0
		|| (bFarCollisionDisabled && FarAcquiredCount > 0 && FarHitCount > 0
			&& FarMonsterClipStarts[MoveClip] > 0 && FarMonsterClipStarts[IdleClip] > 0 && FarMonsterClipStarts[AttackClip] > 0);
	const bool bPassed = MovedCount == Entities.Num() && bBehaviorPassed && bFarCombatPassed && bRendered
		&& NearCount + FarCount == Entities.Num() && (AnimationFrameChanges > 0 || FarCount > 0)
		&& InstanceErrors == 0 && !FrameMs.IsEmpty();

	FrameMs.Sort();
	BatchMs.Sort();
	const double FrameP50 = FrameMs.IsEmpty() ? 0.0 : Percentile(FrameMs, 0.50);
	const double FrameP95 = FrameMs.IsEmpty() ? 0.0 : Percentile(FrameMs, 0.95);
	const double BatchP50 = BatchMs.IsEmpty() ? 0.0 : Percentile(BatchMs, 0.50);
	const double BatchP95 = BatchMs.IsEmpty() ? 0.0 : Percentile(BatchMs, 0.95);
	UE_LOG(LogCrowdScaleExperiment, Display,
		TEXT("CrowdExperiment result: mode=%s pass=%d entities=%d instances=%d rendered=%d moved=%d route_error_m=%.2f targets=%d acquired=%d hitters=%d attacks=%d hits=%d damage=%.2f instance_errors=%d animation_frame_changes=%d frames=%d frame_p50_ms=%.2f frame_p95_ms=%.2f batch_p50_ms=%.2f batch_p95_ms=%.2f near=%d far=%d near_lod0_triangles=%d near_lod1_triangles=%d far_triangles=%d far_shadows=%d far_no_collision=%d far_acquired=%d far_hitters=%d far_hits=%d vat_move=%d vat_idle=%d vat_attack=%d"),
		bMonsters ? TEXT("Monsters") : TEXT("Pedestrians"), bPassed, Entities.Num(), NearCount + FarCount,
		bRendered, MovedCount, MaxRouteErrorM, Targets.Num(), AcquiredCount, AttackersWithHit, AttackCount, HitCount,
		Damage, InstanceErrors, AnimationFrameChanges, FrameMs.Num(), FrameP50, FrameP95, BatchP50, BatchP95,
		NearCount, FarCount, NearLod0Triangles, NearLod1Triangles, FarTriangles, FarPedestrianInstances->CastShadow,
		bFarCollisionDisabled, FarAcquiredCount, FarAttackersWithHit, FarHitCount,
		FarMonsterClipStarts[MoveClip], FarMonsterClipStarts[IdleClip], FarMonsterClipStarts[AttackClip]);

	if (FParse::Param(FCommandLine::Get(), TEXT("CrowdExperimentQuit")))
	{
		FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
	}
}

void ACrowdScaleExperiment::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>(); Mass && !Entities.IsEmpty())
	{
		Mass->GetMutableEntityManager().BatchDestroyEntities(Entities);
		Entities.Reset();
	}
	Super::EndPlay(EndPlayReason);
}
