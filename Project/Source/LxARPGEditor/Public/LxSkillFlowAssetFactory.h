#pragma once
#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxSkillFlowAssetFactory.generated.h"

/** 内容浏览器中的技能流程资产创建入口。 */
UCLASS(meta=(DisplayName="技能流程资产工厂"))
class LXARPGEDITOR_API ULxSkillFlowAssetFactory : public UFactory
{
	GENERATED_BODY()
public:
	/** 设置支持类型及编辑创建标记。 */
	ULxSkillFlowAssetFactory();
	/** 在事件执行出口或前一单元的结束出口连接一段能量光束，同步生成可编辑画布。 */
	UFUNCTION(BlueprintCallable, Category="技能|编辑器|能量光束", meta=(DisplayName="追加能量光束阶段"))
	static ULxSkillFlowNode* AppendEnergyBeamStage(ULxSkillFlowAsset* Flow, ULxSkillFlowNode* Previous);
	/** 在执行、命中或结束出口追加节点，使用与手动连线相同的编辑图操作。 */
	UFUNCTION(BlueprintCallable, Category="技能|编辑器|流程", meta=(DisplayName="追加技能流程阶段"))
	static ULxSkillFlowNode* AppendSkillStage(UPARAM(DisplayName="流程") ULxSkillFlowAsset* Flow, UPARAM(DisplayName="前置节点") ULxSkillFlowNode* Previous,
		UPARAM(DisplayName="节点类型") ELxSkillFlowNodeKind Kind, UPARAM(DisplayName="从命中出口连接") bool bFromHit = false);
	/** 将已有范围判定改为武器窗口，保留图节点标识、位置和连线。 */
	UFUNCTION(BlueprintCallable, Category="技能|编辑器|近战", meta=(DisplayName="将范围判定转为武器窗口"))
	static bool ConvertAreaToWeaponWindow(ULxSkillFlowAsset* Flow, ULxSkillFlowNode* Stage);
	/** 创建带默认开始节点的技能流程资产。 */
	virtual UObject* FactoryCreateNew(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
	/** 默认使用简短中文资产名称。 */
	virtual FString GetDefaultNewAssetName() const override { return TEXT("技能流程"); }
};
