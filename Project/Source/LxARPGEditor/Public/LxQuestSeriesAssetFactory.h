#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestSeriesAsset.h"
#include "LxQuestSeriesAssetFactory.generated.h"

class ULxInteractionTreeAsset;

/** 在内容浏览器中创建任务系列资产的工厂。 */
UCLASS(meta=(DisplayName="任务系列资产工厂"))
class LXARPGEDITOR_API ULxQuestSeriesAssetFactory : public UFactory
{
	GENERATED_BODY()

public:
	/** 配置任务系列资产的创建方式和支持类型。 */
	ULxQuestSeriesAssetFactory();

	/** 依照前置顺序填入空系列，同步生成编辑图与注册表记录。 */
	UFUNCTION(BlueprintCallable, Category="任务|编辑器", DisplayName="建立任务系列与关系图")
	static bool ConfigureSeries(ULxQuestSeriesAsset* Series, UDataTable* Registry, FGameplayTag Id,
		const TArray<FLxQuestNodeDefinition>& Quests, const TArray<FLxQuestNodeLink>& Links);

	/** 追加顺序阶段。前置留空时从系列新增入口，已有任务或图形连线继续保留。 */
	UFUNCTION(BlueprintCallable, Category="任务系列|配置", DisplayName="追加顺序任务")
	static bool AppendSequentialQuests(ULxQuestSeriesAsset* Series, FGameplayTag PreviousId,
		const TArray<FLxQuestNodeDefinition>& Quests);

	/** 为已有角色追加任务和教学节点，保留原节点、连线、位置和标识。 */
	UFUNCTION(BlueprintCallable, Category="任务|编辑器", DisplayName="追加委托与教学")
	static bool AppendCommissions(ULxInteractionTreeAsset* Tree, ULxQuestSeriesAsset* Series,
		const TArray<FGameplayTag>& QuestIds, const TArray<FText>& Replies, const TArray<FGameplayTag>& Professions);

	/** 创建一个新的任务系列资产。 */
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags,
		UObject* Context, FFeedbackContext* Warn) override;
};
