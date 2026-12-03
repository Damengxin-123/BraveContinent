#include "LxGameplayAudioComponent.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** 将 UE 的厘米距离换算为项目使用的米。 */
	constexpr float CentimetersPerMeter = 100.00f;
}

ULxGameplayAudioComponent::ULxGameplayAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	PrimaryComponentTick.TickInterval = 0.05f;
	SetIsReplicatedByDefault(true);

	const TCHAR* Root = TEXT("/Game/项目内容/功能资产/音效");
	const auto LoadEvent = [this, Root](ELxGameplaySound Event, const TCHAR* Folder, const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("%s/%s/%s.%s"), Root, Folder, Name, Name);
		const ConstructorHelpers::FObjectFinder<USoundBase> Asset(*Path);
		if (Asset.Succeeded()) Sounds.Add(Event, Asset.Object);
	};
	LoadEvent(ELxGameplaySound::FootstepA, TEXT("角色"), TEXT("石路脚步一"));
	LoadEvent(ELxGameplaySound::FootstepB, TEXT("角色"), TEXT("石路脚步二"));
	LoadEvent(ELxGameplaySound::Landing, TEXT("角色"), TEXT("落地"));
	LoadEvent(ELxGameplaySound::MonsterAlert, TEXT("怪物"), TEXT("怪物警戒"));
	LoadEvent(ELxGameplaySound::MonsterHurt, TEXT("怪物"), TEXT("怪物受击"));
	LoadEvent(ELxGameplaySound::MonsterDeath, TEXT("怪物"), TEXT("怪物倒下"));
	LoadEvent(ELxGameplaySound::Punch, TEXT("战斗"), TEXT("挥拳"));
	LoadEvent(ELxGameplaySound::Swing, TEXT("战斗"), TEXT("武器挥击"));
	LoadEvent(ELxGameplaySound::Impact, TEXT("战斗"), TEXT("攻击命中"));
	LoadEvent(ELxGameplaySound::Block, TEXT("战斗"), TEXT("盾牌格挡"));
	LoadEvent(ELxGameplaySound::Projectile, TEXT("战斗"), TEXT("远程发射"));
	LoadEvent(ELxGameplaySound::Beam, TEXT("战斗"), TEXT("光束启动"));
	LoadEvent(ELxGameplaySound::Burst, TEXT("战斗"), TEXT("范围爆发"));
	LoadEvent(ELxGameplaySound::Cast, TEXT("战斗"), TEXT("魔法释放"));
	static const ConstructorHelpers::FObjectFinder<USoundAttenuation> Spatial(
		TEXT("/Game/项目内容/功能资产/音效/角色/角色空间衰减.角色空间衰减"));
	Attenuation = Spatial.Object;
}

void ULxGameplayAudioComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void ULxGameplayAudioComponent::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || Character->IsHidden()) return;

	const FVector Velocity = Movement->Velocity / CentimetersPerMeter;
	if (!Movement->IsMovingOnGround())
	{
		StepMeters = 0.00f;
		FallSpeedMetersPerSecond = Movement->IsFalling()
			? FMath::Max(FallSpeedMetersPerSecond, static_cast<float>(-Velocity.Z)) : 0.00f;
		return;
	}
	const FVector Feet = Movement->GetActorFeetLocation();
	if (FallSpeedMetersPerSecond >= 1.60f)
	{
		PlayAt(ELxGameplaySound::Landing, Feet, FMath::GetMappedRangeValueClamped(
			FVector2f(1.60f, 8.00f), FVector2f(0.54f, 0.83f), FallSpeedMetersPerSecond));
	}
	FallSpeedMetersPerSecond = 0.00f;

	const float Speed = static_cast<float>(Velocity.Size2D());
	if (Speed < 0.18f)
	{
		StepMeters = 0.00f;
		return;
	}
	const float Stride = FMath::GetMappedRangeValueClamped(FVector2f(1.25f, 7.50f), FVector2f(0.62f, 1.85f), Speed);
	StepMeters += Speed * DeltaSeconds;
	if (StepMeters >= Stride)
	{
		StepMeters = FMath::Fmod(StepMeters, Stride);
		bAlternateFootstep = !bAlternateFootstep;
		PlayAt(bAlternateFootstep ? ELxGameplaySound::FootstepA : ELxGameplaySound::FootstepB, Feet,
			FMath::GetMappedRangeValueClamped(FVector2f(1.25f, 7.50f), FVector2f(0.48f, 0.80f), Speed));
	}
}

void ULxGameplayAudioComponent::Emit(const AActor* Actor, ELxGameplaySound Event)
{
	if (Actor) EmitAt(Actor, Event, Actor->GetActorLocation());
}

void ULxGameplayAudioComponent::EmitAt(const AActor* Actor, ELxGameplaySound Event, const FVector& Location)
{
	if (!IsValid(Actor) || !Actor->HasAuthority() || !Actor->HasActorBegunPlay()) return;
	ULxGameplayAudioComponent* Audio = Actor->FindComponentByClass<ULxGameplayAudioComponent>();
	if (!Audio) return;

	// 压低同一地点的持续伤害声及多段技能同帧叠加的峰值。
	const double Now = Actor->GetWorld()->GetTimeSeconds();
	const float Interval = Event == ELxGameplaySound::MonsterAlert ? 3.00f :
		Event == ELxGameplaySound::MonsterHurt ? 0.85f : 0.12f;
	const double* Last = Audio->LastEventSeconds.Find(Event);
	if (Last && Now - *Last < Interval) return;
	Audio->LastEventSeconds.Add(Event, Now);
	Audio->MulticastSound(Event, Location);
}

void ULxGameplayAudioComponent::MulticastSound_Implementation(ELxGameplaySound Event, FVector_NetQuantize Location)
{
	if (GetNetMode() != NM_DedicatedServer) PlayAt(Event, Location);
}

void ULxGameplayAudioComponent::PlayAt(ELxGameplaySound Event, const FVector& Location, float Volume)
{
	USoundBase* Sound = Sounds.FindRef(Event);
	if (!Sound) return;
	const float Pitch = FMath::FRandRange(0.94f, 1.06f);
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume, Pitch, 0.00f, Attenuation);
}
