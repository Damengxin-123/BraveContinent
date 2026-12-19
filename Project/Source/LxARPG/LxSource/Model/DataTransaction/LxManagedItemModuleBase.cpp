#include "LxManagedItemModuleBase.h"

#include "LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

void ULxManagedItemModuleBase::InitializeModule(ULxCharacterItemManagementComponent* InItemManager)
{
	ItemManager = InItemManager;
	CharacterOwner = InItemManager != nullptr
		? Cast<ALxBaseCharacter>(InItemManager->GetOwner())
		: nullptr;
	if (bModuleInitialized)
	{
		return;
	}

	bModuleInitialized = true;
	OnModuleInitialize();
}

void ULxManagedItemModuleBase::ShutdownModule()
{
	if (!bModuleInitialized)
	{
		return;
	}

	OnModuleShutdown();
	bModuleInitialized = false;
}

AActor* ULxManagedItemModuleBase::GetOwner() const
{
	return ItemManager != nullptr ? ItemManager->GetOwner() : nullptr;
}

UWorld* ULxManagedItemModuleBase::GetWorld() const
{
	return ItemManager != nullptr ? ItemManager->GetWorld() : nullptr;
}
