#include "LxManagedEffectModules.h"
#include "LxCharacterDataManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxEntryEffectDataModule.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

int32 ULxManagedEffectCacheModule::GetCachedEffectPackageCount() const
{
	return CachedEffectPackages.Num();
}

bool ULxManagedEffectCacheModule::ApplyOrUpdateCachedEffectPackage(FName Handle, const FLxEffectPackage& Package)
{
	auto* Transaction = GetTransaction();
	if (!Transaction || Handle.IsNone() || Package.IsEmpty()) return false;
	// 显式缓存只接收可撤回部分，不重复执行瞬时资源、伤害或永久授予。
	FLxEffectPackage Persistent;
	Persistent.TargetActor = GetOwner();
	Persistent.SourceContext = Package.SourceContext;
	Persistent.SourceContext.SourceIDTag = FGameplayTag();
	Persistent.SourceContext.SourceName = Handle;
	Persistent.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	Persistent.AttributeModifierEffects = Package.AttributeModifierEffects;
	for (const auto& State : Package.StateChangeEffects)
		if (State.Operation == ELxStateEffectOperation::Add) Persistent.StateChangeEffects.Add(State);
	for (const auto& Buff : Package.BuffGrantEffects)
		if (Buff.bMaintainBySource) Persistent.BuffGrantEffects.Add(Buff);
	if (Persistent.IsEmpty()) return false;
	return Transaction->ReceiveEffectPackage(Persistent);
}

bool ULxManagedEffectCacheModule::ReplaceSource(FName Handle, const FLxEffectPackage& Package)
{
	auto* Transaction = GetTransaction();
	if (!Transaction || Handle.IsNone()) return false;
	FLxEffectPackage Snapshot;
	Snapshot.SourceContext = Package.SourceContext;
	Snapshot.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	Snapshot.AttributeModifierEffects = Package.AttributeModifierEffects;
	for (const auto& State : Package.StateChangeEffects)
		if (State.Operation == ELxStateEffectOperation::Add) Snapshot.StateChangeEffects.Add(State);
	for (const auto& Buff : Package.BuffGrantEffects)
		if (Buff.bMaintainBySource || Package.SourceContext.SourceType == ELxEffectPackageSource::Skill)
			Snapshot.BuffGrantEffects.Add(Buff);

	// 回调可能增删来源，通知前先提交快照，禁止遍历期间持有映射内的指针。
	const auto* Previous = CachedEffectPackages.Find(Handle);
	const bool bHasModifiers = !Snapshot.AttributeModifierEffects.IsEmpty() || (Previous && !Previous->AttributeModifierEffects.IsEmpty());
	const bool bReplaceBuffs = Previous && !Previous->BuffGrantEffects.IsEmpty()
		&& !FLxEffectPackage::StaticStruct()->CompareScriptStruct(Previous, &Snapshot, 0);
	const FLxEffectSourceContext OldSource = Previous ? Previous->SourceContext : Package.SourceContext;
	if (Snapshot.IsEmpty()) CachedEffectPackages.Remove(Handle);
	else CachedEffectPackages.Add(Handle, Snapshot);
	if (bReplaceBuffs) Transaction->RemoveBuffSourceReferencesBySourceContext(OldSource);
	if (bHasModifiers)
		Transaction->ReceiveAttributeModifierEffects(Snapshot.SourceContext, Snapshot.ApplyPolicy, Snapshot.AttributeModifierEffects);
	return true;
}

bool ULxManagedEffectCacheModule::RemoveCachedEffectPackage(FName Handle)
{
	const auto* Cached = CachedEffectPackages.Find(Handle);
	auto* Transaction = GetTransaction();
	if (!Cached || !Transaction) return false;
	FLxEffectPackage Empty;
	Empty.SourceContext = Cached->SourceContext;
	Empty.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	return Transaction->ReceiveEffectPackage(Empty);
}

void ULxManagedEffectCacheModule::ClearCachedEffectPackages()
{
	TArray<FName> Handles;
	CachedEffectPackages.GetKeys(Handles);
	for (const FName Handle : Handles) RemoveCachedEffectPackage(Handle);
}
