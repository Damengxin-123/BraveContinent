#include "LxCharacterDataManagementComponent.h"
#include "LxRoleSaveParticipant.h"

#include "LxCharacterDataModules.h"
#include "LxEntryEffectDataModule.h"
#include "LxManagedEffectModules.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxDataResourceRecoveryModule.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "GameFramework/Actor.h"

ULxCharacterDataManagementComponent::ULxCharacterDataManagementComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	bReplicateUsingRegisteredSubObjectList = true;
	ProfileSave = CreateDefaultSubobject<ULxRoleProfileSaveModule>(TEXT("角色档案存档模块"));
	EffectProcess = CreateDefaultSubobject<ULxManagedEffectProcessModule>(TEXT("角色效果处理模块"));
	EffectCache = CreateDefaultSubobject<ULxManagedEffectCacheModule>(TEXT("角色效果缓存模块"));
	EffectTransfer = CreateDefaultSubobject<ULxManagedEffectTransferModule>(TEXT("角色效果传递模块"));
	EntryEffects = CreateDefaultSubobject<ULxEntryEffectDataModule>(TEXT("角色词条生效模块"));
	BaseAttributes = CreateDefaultSubobject<ULxBaseAttributeDataModule>(TEXT("角色基础属性"));
	StateAttributes = CreateDefaultSubobject<ULxStateAttributeDataModule>(TEXT("角色状态属性"));
	FactionAttributes = CreateDefaultSubobject<ULxFactionAttributeDataModule>(TEXT("角色阵营属性"));
	LifecycleAttributes = CreateDefaultSubobject<ULxLifecycleAttributeDataModule>(TEXT("角色生命周期属性"));
}

void ULxCharacterDataManagementComponent::ReadyForReplication()
{
	Super::ReadyForReplication();
	AddReplicatedSubObject(BaseAttributes);
	AddReplicatedSubObject(StateAttributes);
	AddReplicatedSubObject(FactionAttributes);
	AddReplicatedSubObject(LifecycleAttributes);
}

void ULxCharacterDataManagementComponent::BeginPlay()
{
	Super::BeginPlay();
	BaseComponentInitialize();
	if (GetOwner() && GetOwner()->HasAuthority()) BaseAttributes->StartRecovery();
}

void ULxCharacterDataManagementComponent::BaseComponentInitialize()
{
	if (bDataInitialized || !GetOwner()) return;
	bDataInitialized = true;
	EffectProcess->EnsureDamageCalculationFlow();
	FactionAttributes->InitializeFaction();
	BaseAttributes->OnTypedAttributeSnapshotChanged.AddUObject(LifecycleAttributes.Get(),
		&ULxLifecycleAttributeDataModule::HandleCharacterAttributesChanged);
	BaseAttributes->OnTypedAttributeSnapshotChanged.AddUObject(this, &ULxCharacterDataManagementComponent::HandleSnapshot);
	BaseAttributes->InitializeAttributes();
	if (GetOwner()->HasAuthority())
	{
		BaseAttributes->ApplyCharacterBaseEntryStates();
		if (IsAlive()) HandleLifecycleAttributeChanged(true);
	}
}

void ULxCharacterDataManagementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EntryEffects->Shutdown();
	BaseAttributes->ResourceRecoveryModule->ShutdownModule();
	BaseAttributes->OnTypedAttributeSnapshotChanged.RemoveAll(LifecycleAttributes.Get());
	BaseAttributes->OnTypedAttributeSnapshotChanged.RemoveAll(this);
	bDataInitialized = false;
	Super::EndPlay(EndPlayReason);
}

void ULxCharacterDataManagementComponent::BindAttributes(ULxCharacterDataTransactionComponent& Transaction)
{
	EventTarget = &Transaction;
}

void ULxCharacterDataManagementComponent::UnbindAttributes(ULxCharacterDataTransactionComponent& Transaction)
{
	if (EventTarget.Get() == &Transaction)
	{
		EntryEffects->Shutdown();
		EventTarget.Reset();
	}
}

void ULxCharacterDataManagementComponent::HandleSnapshot(const FLxTypedAttributeSnapshot& Snapshot)
{
	if (auto* Target = EventTarget.Get()) Target->ForwardTypedAttributeSnapshotChanged(Snapshot);
	OnDataChange.Broadcast();
}

void ULxCharacterDataManagementComponent::HandleStateAttributeChanged(FGameplayTag Category, const FGameplayTagContainer& Tags)
{
	if (auto* Target = EventTarget.Get()) Target->ForwardStateTagsChanged(Category, Tags);
	OnDataChange.Broadcast();
}

bool ULxCharacterDataManagementComponent::IsAlive() const
{
	return LifecycleAttributes->IsCharacterAlive();
}

void ULxCharacterDataManagementComponent::EnterDeath()
{
	LifecycleAttributes->SetCharacterDead();
}

void ULxCharacterDataManagementComponent::HandleLifecycleAttributeChanged(bool bAlive)
{
	const auto Current = LifecycleAttributes->GetCurrentLifecycleStateTag();
	const auto Previous = bAlive ? LifecycleAttributes->GetDeadStateTag() : LifecycleAttributes->GetAliveStateTag();
	StateAttributes->RemoveStateTag(LxTag_CharacterState_Lifecycle, Previous);
	if (Current.IsValid()) StateAttributes->AddStateTag(LxTag_CharacterState_Lifecycle, Current);
	BaseAttributes->OnLifecycleStateChanged.Broadcast(bAlive, Current);
	if (auto* Target = EventTarget.Get()) Target->ForwardLifecycleStateChanged(bAlive, Current);
	OnDataChange.Broadcast();
}

void ULxCharacterDataManagementComponent::ApplyBaseStates(const TArray<FLxStateChangeEffect>& Effects)
{
	static const FName Source(TEXT("角色基础词条"));
	StateAttributes->RemoveStateTagsFromSource(Source);
	for (const auto& Effect : Effects)
	{
		const auto Category = Effect.StateCategoryTag;
		const auto Tag = Effect.StateTag;
		switch (Effect.Operation)
		{
		case ELxStateEffectOperation::Add:
			StateAttributes->AddStateTagFromSource(Category, Tag, Source);
			break;
		case ELxStateEffectOperation::Remove:
			StateAttributes->RemoveStateTag(Category, Tag);
			break;
		case ELxStateEffectOperation::Toggle:
			if (StateAttributes->HasStateTagInCategory(Category, Tag)) StateAttributes->RemoveStateTag(Category, Tag);
			else StateAttributes->AddStateTag(Category, Tag);
			break;
		}
	}
}

float ULxCharacterDataManagementComponent::GetManaGemBonus() const
{
	const auto* Transaction = EventTarget.Get();
	if (!Transaction) return 0.0f;
	return 0.08f * Transaction->CountEquippedGems(TEXT("物品.材料.蓝纹玛瑙"))
		+ 0.05f * Transaction->CountEquippedGems(TEXT("物品.材料.矿石.星辉水晶"));
}
