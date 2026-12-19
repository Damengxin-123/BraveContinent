#include "LxManagedEffectModules.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxEntryEffectDataModule.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool ULxManagedEffectTransferModule::SendEffectPackageToTarget(const FLxEffectPackage& InEffectPackage, AActor* TargetActor)
{
	if (!IsValid(TargetActor) || !GetOwner() || GetWorld() != TargetActor->GetWorld()) return false;
	auto* Target = TargetActor->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Target || !Target->HasFeature(ELxCharacterFeature::DataManagement)) return false;

	FLxEffectPackage Package = InEffectPackage;
	if (!Package.SourceContext.SourceActor) Package.SourceContext.SourceActor = GetOwner();
	if (!Package.SourceContext.SourceObject) Package.SourceContext.SourceObject = this;
	Package.TargetActor = TargetActor;
	return Target->ReceiveEffectPackage(Package);
}

void ULxManagedEffectTransferModule::SendEffectPackageToTargets(const FLxEffectPackage& InEffectPackage,
	const TArray<AActor*>& TargetActors)
{
	// 回调可能改变施法者的命中列表，每个有效目标仅接收一次。
	const TArray<AActor*> Snapshot = TargetActors;
	TSet<AActor*> Sent;
	for (AActor* Target : Snapshot)
	{
		if (!IsValid(Target) || Sent.Contains(Target)) continue;
		Sent.Add(Target);
		SendEffectPackageToTarget(InEffectPackage, Target);
	}
}

bool ULxManagedEffectTransferModule::ReceiveEffectPackage(const FLxEffectPackage& InEffectPackage)
{
	auto* Transaction = GetTransaction();
	if (!Transaction || DispatchDepth >= 16 || (InEffectPackage.TargetActor && InEffectPackage.TargetActor != GetOwner())) return false;
	TGuardValue<int32> Guard(DispatchDepth, DispatchDepth + 1);
	FLxEffectPackage Incoming = InEffectPackage;
	Incoming.TargetActor = GetOwner();
	const bool bRemoval = Incoming.IsEmpty() && Incoming.ApplyPolicy == ELxEffectPackageApplyPolicy::ReplaceSameSource;
	bool bHandled = false;
	if (!Incoming.DamageEffects.IsEmpty())
	{
		FLxDamageReceiveResult Result;
		bHandled = Transaction->ReceiveIncomingEffectPackage(Incoming, Result, true);
		Incoming.DamageEffects.Reset();
	}
	if (bRemoval || !Incoming.IsEmpty())
	{
		Transaction->DispatchResolvedEntries(Incoming);
		bHandled = true;
	}
	return bHandled;
}
