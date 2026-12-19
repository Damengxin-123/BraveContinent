#pragma once
#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTreeAsset.h"
#include "LxProfessionTreeAssetFactory.generated.h"

/** 内容浏览器中的职业关系树资产创建入口。 */
UCLASS(meta=(DisplayName="职业关系树工厂"))
class LXARPGEDITOR_API ULxProfessionTreeAssetFactory : public UFactory
{
	GENERATED_BODY()
public:
	/** 设置创建类型并启用创建后编辑。 */
	ULxProfessionTreeAssetFactory();
	/** 创建具有空画布的职业关系资产。 */
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags,
		UObject* Context, FFeedbackContext* Warn) override;
	/** 将新职业登记到现有列表，保持其他职业节点及连线。 */
	UFUNCTION(BlueprintCallable, Category="职业|编辑器", DisplayName="登记职业定义")
	static ULxProfessionTreeDefinition* AddDefinition(ULxProfessionTreeAsset* Asset, FGameplayTag Id,
		const FText& Name, const FText& Description, ELxProfessionTreeCategory Category,
		const TArray<FLxProfessionLevelEffectConfig>& Levels);

	/** 新建资产默认使用简短中文名称。 */
	virtual FString GetDefaultNewAssetName() const override { return TEXT("职业关系"); }
};
