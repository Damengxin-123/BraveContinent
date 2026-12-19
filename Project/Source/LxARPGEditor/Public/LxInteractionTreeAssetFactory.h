#pragma once
#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxInteractionTreeAssetFactory.generated.h"

/** 内容浏览器中的交互树资产创建入口。 */
UCLASS(meta=(DisplayName="交互树资产工厂"))
class LXARPGEDITOR_API ULxInteractionTreeAssetFactory : public UFactory
{
	GENERATED_BODY()
public:
	/** 设置支持类型及编辑创建标记。 */
	ULxInteractionTreeAssetFactory();
	/** 创建带默认开始节点的交互树资产。 */
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	/** 在空资产中建立交互入口，配方留空时可继续追加委托。 */
	UFUNCTION(BlueprintCallable, Category="交互树|制作", DisplayName="配置物品兑换交互树")
	static bool ConfigureExchangeTree(ULxInteractionTreeAsset* Asset, const FText& Entrance, const FText& Greeting,
		const TArray<FLxItemExchangeRecipe>& Recipes, const TArray<FText>& RecipeLabels, const TArray<FName>& Sections);

	/** 为已有单入口制作树追加配方，保留原节点、连接、编号和图上位置。 */
	UFUNCTION(BlueprintCallable, Category="交互树|制作", DisplayName="追加物品制作配方")
	static bool AppendExchangeRecipes(ULxInteractionTreeAsset* Asset, const TArray<FLxItemExchangeRecipe>& Recipes,
		const TArray<FText>& RecipeLabels);

	/** 追加功能页、交易或职业教学，保留现有入口、节点标识和布局。 */
	UFUNCTION(BlueprintCallable, Category="交互树|功能", DisplayName="追加交互服务")
	static bool AppendService(ULxInteractionTreeAsset* Asset, const FText& Label,
		ELxInteractionActionType Type, FGameplayTag TaughtProfession);

	/** 默认使用简短中文资产名称。 */
	virtual FString GetDefaultNewAssetName() const override { return TEXT("交互树"); }
};

