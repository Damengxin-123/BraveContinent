#include "LxProfessionTreeAssetFactory.h"
#include "LxProfessionTreeEdGraph.h"

ULxProfessionTreeAssetFactory::ULxProfessionTreeAssetFactory()
{
	bCreateNew = true; bEditAfterNew = true; SupportedClass = ULxProfessionTreeAsset::StaticClass();
}

UObject* ULxProfessionTreeAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name,
	EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	auto* Asset = NewObject<ULxProfessionTreeAsset>(InParent, Class, Name, Flags | RF_Transactional);
	Asset->EditorGraph = NewObject<ULxProfessionTreeEdGraph>(Asset, TEXT("职业关系图"), RF_Transactional);
	Asset->EditorGraph->Schema = ULxProfessionTreeEdGraphSchema::StaticClass();
	return Asset;
}

ULxProfessionTreeDefinition* ULxProfessionTreeAssetFactory::AddDefinition(ULxProfessionTreeAsset* Asset,
	FGameplayTag Id, const FText& Name, const FText& Description, ELxProfessionTreeCategory Category,
	const TArray<FLxProfessionLevelEffectConfig>& Levels)
{
	if (!Asset || !Id.IsValid() || Name.IsEmpty() || Levels.IsEmpty()) return nullptr;
	for (ULxProfessionTreeDefinition* Definition : Asset->Professions)
		if (Definition && Definition->ProfessionID == Id) return Definition;
	Asset->Modify();
	auto* Definition = NewObject<ULxProfessionTreeDefinition>(Asset, NAME_None, RF_Transactional);
	Definition->ProfessionID = Id;
	Definition->DisplayName = Name;
	Definition->Description = Description;
	Definition->ProfessionCategory = Category;
	Definition->Levels = Levels;
	Definition->RefreshLevelExperience();
	Asset->Professions.Add(Definition);
	Asset->MarkPackageDirty();
	return Definition;
}
