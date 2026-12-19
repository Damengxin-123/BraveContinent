#include "LxCharacterStatusWidget.h"
#include "LxARPG/LxSource/Core/Tools/LxString.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"

void ULxCharacterStatusWidget::UpdateUIComponents(ULxCharacterDataTransactionComponent* InTransaction)
{
	BindTransaction(InTransaction);
	Super::UpdateUIComponents(InTransaction);
	RefreshAttributeTextFromTransaction();
}

void ULxCharacterStatusWidget::NativeDestruct()
{
	UnbindTransaction();
	Super::NativeDestruct();
}

void ULxCharacterStatusWidget::HandleCharacterAttributesChanged(const FLxTypedAttributeSnapshot& AttributeSnapshot)
{
	TOptional<FVector2D> Health;
	TOptional<FVector2D> Mana;
	for (const FLxResourceAttributeData& Resource : AttributeSnapshot.ResourceAttributes)
	{
		if (Resource.AttributeIDTag == LxTag_Attribute_Resource_Health)
			Health = FVector2D(Resource.Value, Resource.ValueLimit);
		else if (Resource.AttributeIDTag == LxTag_Attribute_Resource_Mana)
			Mana = FVector2D(Resource.Value, Resource.ValueLimit);
	}
	if (Health == HealthSnapshot && Mana == ManaSnapshot) return;
	HealthSnapshot = Health;
	ManaSnapshot = Mana;
	RequestUIRefresh();
}

void ULxCharacterStatusWidget::BindTransaction(ULxCharacterDataTransactionComponent* InTransaction)
{
	if (CharacterTransaction == InTransaction)
	{
		return;
	}

	UnbindTransaction();
	CharacterTransaction = InTransaction;

	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnTypedAttributeSnapshotChanged.RemoveDynamic(this, &ULxCharacterStatusWidget::HandleCharacterAttributesChanged);
	CharacterTransaction->OnTypedAttributeSnapshotChanged.AddDynamic(this, &ULxCharacterStatusWidget::HandleCharacterAttributesChanged);
}

void ULxCharacterStatusWidget::UnbindTransaction()
{
	if (CharacterTransaction == nullptr)
	{
		return;
	}

	CharacterTransaction->OnTypedAttributeSnapshotChanged.RemoveDynamic(this, &ULxCharacterStatusWidget::HandleCharacterAttributesChanged);
	CharacterTransaction = nullptr;
}

void ULxCharacterStatusWidget::RefreshAttributeTextFromTransaction()
{
	if (CharacterTransaction == nullptr)
	{
		HealthSnapshot.Reset();
		ManaSnapshot.Reset();
		RequestUIRefresh();
		return;
	}

	FLxTypedAttributeSnapshot AttributeSnapshot;
	CharacterTransaction->GetTypedAttributeSnapshot(AttributeSnapshot);
	HandleCharacterAttributesChanged(AttributeSnapshot);
}

void ULxCharacterStatusWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	OnHUDAttributeValueUpdated(BuildProgressPercent(HealthSnapshot), BuildProgressPercent(ManaSnapshot));
	OnHUDAttributeTextUpdated(BuildResourceAttributeText(HealthSnapshot), BuildResourceAttributeText(ManaSnapshot));
}

FText ULxCharacterStatusWidget::BuildResourceAttributeText(const TOptional<FVector2D>& Resource)
{
	if (!Resource.IsSet())
	{
		return FText::GetEmpty();
	}

	FLxString AttributeText;
	AttributeText << FLxString::DoubleToIntStr(Resource->X)
		<< "/" << FLxString::DoubleToIntStr(Resource->Y);
	return AttributeText.ToFText();
}

float ULxCharacterStatusWidget::BuildProgressPercent(const TOptional<FVector2D>& Resource)
{
	if (!Resource.IsSet() || FMath::IsNearlyZero(Resource->Y))
	{
		return 0.0f;
	}

	return FMath::Clamp(Resource->X / Resource->Y, 0.0, 1.0);
}
