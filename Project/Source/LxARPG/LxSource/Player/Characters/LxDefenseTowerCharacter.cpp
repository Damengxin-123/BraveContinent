#include "LxDefenseTowerCharacter.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxDefenseTowerBeamSkill.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 角色参数使用米，传入引擎坐标或碰撞接口时统一转换为厘米。 */
	constexpr double CentimetersPerMeter = 100.00;
	/** 同一座塔可以同时维持的最大目标数。 */
	constexpr int32 MaxBeamTargets = 4;
}

ALxDefenseTowerCharacter::ALxDefenseTowerCharacter()
{
	bUseControllerRotationYaw = false;

	constexpr double BaseHalfHeightMeters = 1.50;
	GetCapsuleComponent()->InitCapsuleSize(1.45 * CentimetersPerMeter, BaseHalfHeightMeters * CentimetersPerMeter);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetVisibility(false);
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_None;
	GetCharacterMovement()->DefaultWaterMovementMode = MOVE_None;

	TowerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("塔身"));
	TowerMesh->SetupAttachment(GetRootComponent());
	TowerMesh->SetRelativeLocation(FVector(0.00, 0.00, -BaseHalfHeightMeters * CentimetersPerMeter));
	TowerMesh->SetCollisionProfileName(TEXT("BlockAll"));
	static const ConstructorHelpers::FObjectFinder<UStaticMesh> TowerMeshAsset(TEXT(
		"/Game/外部资产/地编资产/美术资产/单体静态网格体/整件构件/陈设/晶石防御塔.晶石防御塔"));
	TowerMesh->SetStaticMesh(TowerMeshAsset.Object);

	// 原网格的顶晶高度为 13.30 至 15.80 米，锚点位于水晶中央。
	m_pSkillReleaseAnchorPoint->SetupAttachment(TowerMesh);
	m_pSkillReleaseAnchorPoint->SetRelativeLocation(FVector(0.00, 0.00, 14.55 * CentimetersPerMeter));
	BeamSkillClass = ALxDefenseTowerBeamSkill::StaticClass();
}

void ALxDefenseTowerCharacter::InitialCharacterInformation()
{
	Super::InitialCharacterInformation();
	if (!HasAuthority()) return;

	FLxCharacterFactionData PlayerFaction;
	PlayerFaction.FriendlyTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.市民")));
	PlayerFaction.HostileTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.怪物")));
	FindComponentByClass<ULxCharacterDataTransactionComponent>()->SetCharacterFactionData(PlayerFaction);
}

void ALxDefenseTowerCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->DisableMovement();
	if (!HasAuthority()) return;

	OnCharacterStateChange.AddUObject(this, &ALxDefenseTowerCharacter::HandleTowerStateChanged);
}

bool ALxDefenseTowerCharacter::CanTrack(const ALxBaseCharacter* Target, double RangeSquared, const FVector& Origin) const
{
	if (!IsValid(Target) || !Target->FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()
		|| FindComponentByClass<ULxCharacterDataTransactionComponent>()->GetCharacterFactionRelation(Target) != ELxCharacterFactionRelation::Hostile
		|| FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) > RangeSquared)
	{
		return false;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(DefenseTowerSight), false, this);
	Query.AddIgnoredActor(Target);
	FCollisionResponseParams Response;
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	return !GetWorld()->LineTraceTestByChannel(Origin, Target->GetActorLocation(), ECC_Visibility, Query, Response);
}

void ALxDefenseTowerCharacter::UpdateTargets()
{
	if (!HasActorBegunPlay() || !HasAuthority() || !BeamSkillClass || !FindComponentByClass<ULxCharacterDataTransactionComponent>()->IsCharacterAlive()) return;

	const double Range = AttackRangeMeters * CentimetersPerMeter;
	const double RangeSquared = FMath::Square(Range);
	const FVector Origin = GetSkillReleaseAnchorTransform().GetLocation();
	for (auto It = ActiveBeams.CreateIterator(); It; ++It)
	{
		ALxDefenseTowerBeamSkill* Beam = It.Value().Get();
		if (IsValid(Beam) && Beam->IsSkillUnitActive() && CanTrack(It.Key().Get(), RangeSquared, Origin)) continue;
		It.RemoveCurrent();
		if (IsValid(Beam)) Beam->Destroy();
	}
	if (ActiveBeams.Num() >= MaxBeamTargets) return;

	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Range));
	TArray<ALxBaseCharacter*> Candidates;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		auto* Target = Cast<ALxBaseCharacter>(Overlap.GetActor());
		if (IsValid(Target) && !ActiveBeams.Contains(Target)) Candidates.AddUnique(Target);
	}
	Candidates.Sort([this](const ALxBaseCharacter& A, const ALxBaseCharacter& B)
	{
		return FVector::DistSquared(GetActorLocation(), A.GetActorLocation()) <
			FVector::DistSquared(GetActorLocation(), B.GetActorLocation());
	});

	FActorSpawnParameters Spawn;
	Spawn.Owner = this;
	Spawn.Instigator = this;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (ALxBaseCharacter* Target : Candidates)
	{
		if (!CanTrack(Target, RangeSquared, Origin)) continue;
		auto* Beam = GetWorld()->SpawnActor<ALxDefenseTowerBeamSkill>(BeamSkillClass, Origin, FRotator::ZeroRotator, Spawn);
		if (!Beam) continue;
		if (Beam->StartTracking(*Target)) ActiveBeams.Add(Target, Beam);
		else Beam->Destroy();
		if (ActiveBeams.Num() >= MaxBeamTargets) break;
	}
}

void ALxDefenseTowerCharacter::HandleTowerStateChanged(ELxCharacterState State)
{
	if (State == ELxCharacterState::Dead) ClearBeams();
}

void ALxDefenseTowerCharacter::ClearBeams()
{
	auto Beams = MoveTemp(ActiveBeams);
	ActiveBeams.Reset();
	for (const auto& Entry : Beams)
		if (ALxDefenseTowerBeamSkill* Beam = Entry.Value.Get()) Beam->Destroy();
}

void ALxDefenseTowerCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
	OnCharacterStateChange.RemoveAll(this);
	ClearBeams();
	Super::EndPlay(Reason);
}
