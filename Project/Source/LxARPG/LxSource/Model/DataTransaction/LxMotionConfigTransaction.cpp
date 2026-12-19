#include "LxCharacterDataTransactionComponent.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxManagedMovementModules.h"
#include "LxMotionConfigModule.h"
#include "LxARPG/LxSource/Model/Animation/DataType/LxMotionSet.h"

bool ULxCharacterDataTransactionComponent::IsMotionSetCompatible(const ULxMotionSet* Set) const
{
	const auto* M = ResolveMovement();
	return M && M->Config->Compatible(Set, true);
}

bool ULxCharacterDataTransactionComponent::SetMotionSet(ULxMotionSet* Set)
{
	auto* M = ResolveMovement();
	if (!M || !GetOwner()->HasAuthority() || (Set && !IsMotionSetCompatible(Set))) return false;
	if (M->Config->RuntimeSet == Set) return true;
	// 施法中不能更换整张动画图，单个覆盖可登记并在下个动作使用。
	if (M->ManagedMotionId.IsValid() || M->bInRestPose) return false;
	M->Config->RuntimeSet = Set;
	RefreshMotionConfig();
	GetOwner()->ForceNetUpdate();
	return true;
}

FGuid ULxCharacterDataTransactionComponent::AddMotionOverride(ELxMotionSource Source, FName Key, ULxMotionSet* Set, int32 Priority)
{
	auto* M = ResolveMovement();
	if (!M || !GetOwner()->HasAuthority() || Key.IsNone() || !IsMotionSetCompatible(Set)) return {};
	auto& Entries = M->Config->Layers;
	const int32 Index = Entries.IndexOfByPredicate([Source, Key](const FLxMotionOverride& Entry)
		{ return Entry.Source == Source && Entry.Key == Key; });
	if (Index == INDEX_NONE && Entries.Num() >= 32) return {};
	auto& Entry = Entries[Index == INDEX_NONE ? Entries.AddDefaulted() : Index];
	Entry.Id = FGuid::NewGuid();
	Entry.Key = Key;
	Entry.Source = Source;
	Entry.Set = Set;
	Entry.Priority = Priority;
	const auto Id = Entry.Id;
	RefreshMotionConfig();
	GetOwner()->ForceNetUpdate();
	return Id;
}

bool ULxCharacterDataTransactionComponent::RemoveMotionOverride(FGuid Id)
{
	auto* M = ResolveMovement();
	if (!M || !GetOwner()->HasAuthority() || !Id.IsValid()) return false;
	if (!M->Config->Layers.RemoveAll([Id](const FLxMotionOverride& Entry){ return Entry.Id == Id; })) return false;
	RefreshMotionConfig();
	GetOwner()->ForceNetUpdate();
	return true;
}

void ULxCharacterDataTransactionComponent::RefreshMotionConfig()
{
	if (auto* M = ResolveMovement())
	{
		M->BaseComponentInitialize();
		M->RebuildPresentation();
	}
}

bool ULxCharacterDataTransactionComponent::HasMotionAnimation(ELxCharacterMotionType Motion, FGameplayTag Skill) const
{
	return FindMotionAnimation(Motion, Skill) != nullptr;
}

UAnimationAsset* ULxCharacterDataTransactionComponent::FindMotionAnimation(ELxCharacterMotionType Motion, FGameplayTag Skill) const
{
	const auto* M = ResolveMovement();
	return M ? M->Config->Resolve(Motion, Skill).Asset : nullptr;
}

FLxMotionStyle ULxCharacterDataTransactionComponent::GetMotionStyle(ELxCharacterMotionType Motion, FGameplayTag Skill) const
{
	const auto* M = ResolveMovement();
	return M ? M->Config->Resolve(Motion, Skill).Style : ULxMotionConfigModule::Defaults(Motion);
}

void ULxCharacterMovementManagementComponent::RebuildPresentation()
{
	if (!bInitialized || bInRestPose) return;
	Animation->RefreshGraph();
	Animation->RefreshPlan(false);
	Animation->RefreshPosturePlan();
	if (!ManagedMotionId.IsValid()) Animation->RefreshPlan(true);
}
