#include "LxBreakableComponent.h"

#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

ULxBreakableComponent::ULxBreakableComponent()
{
	SetIsReplicatedByDefault(true);
}

void ULxBreakableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Durability = bBroken ? 0.00f : FMath::Max(1.00f, MaxDurability);
		GetOwner()->OnTakeAnyDamage.AddUniqueDynamic(this, &ThisClass::HandleDamage);
	}
}

void ULxBreakableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULxBreakableComponent, bBroken);
}

void ULxBreakableComponent::RestoreBrokenState(bool bWasBroken)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	bBroken = bWasBroken;
	Durability = bBroken ? 0.00f : FMath::Max(1.00f, MaxDurability);
	GetOwner()->ForceNetUpdate();
}

void ULxBreakableComponent::HandleDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
	AController* Instigator, AActor* DamageCauser)
{
	if (!CanBreak() || !FMath::IsFinite(Damage) || Damage <= 0.00f) return;
	Durability = FMath::Max(0.00f, Durability - Damage);
	if (Durability > 0.00f) return;

	bBroken = true;
	GetOwner()->ForceNetUpdate();
	OnRep_Broken();
}

void ULxBreakableComponent::OnRep_Broken()
{
	if (bBroken) OnBroken.Broadcast();
	else OnRestored.Broadcast();
}
