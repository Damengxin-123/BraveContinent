// Fill out your copyright notice in the Description page of Project Settings.

#include "LxCharacterComponentBase.h"

#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"

void ULxCharacterComponentBase::OnRegister()
{
	Super::OnRegister();
	if (GetCharacterFeature() != ELxCharacterFeature::None && GetOwner())
	{
		if (auto* Transaction = GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			Transaction->RegisterFeature(*this);
		}
	}
}

void ULxCharacterComponentBase::OnUnregister()
{
	if (GetCharacterFeature() != ELxCharacterFeature::None && GetOwner())
	{
		if (auto* Transaction = GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>())
		{
			Transaction->UnregisterFeature(*this);
		}
	}
	Super::OnUnregister();
}

ALxBaseCharacter* ULxCharacterComponentBase::GetCharacterOwner() const
{
	AActor* OwnerActor = GetOwner();
	while (OwnerActor)
	{
		if (ALxBaseCharacter* OwnerCharacter = Cast<ALxBaseCharacter>(OwnerActor))
		{
			return OwnerCharacter;
		}

		OwnerActor = OwnerActor->GetAttachParentActor();
	}

	return nullptr;
};
