#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Styling/SlateBrush.h"
#include "LxSkillDetailWidget.generated.h"

class ULxSkillItem;
class ULxSkillFlowAsset;
class ULxSkillFlowNode;
class UPrimitiveComponent;

/** 一次技能详情快照，仅使用技能自身配置，不读取角色和装备加成。 */
USTRUCT(BlueprintType, meta=(DisplayName="技能详情数据"))
struct LXARPG_API FLxSkillDetailData
{
	GENERATED_BODY()
	/** 是否已选中有效技能。 */
	UPROPERTY(BlueprintReadOnly, Category="技能详情", meta=(DisplayName="具有技能"))
	bool bHasSkill = false;
	/** 技能物品的显示名称。 */
	UPROPERTY(BlueprintReadOnly, Category="技能详情", meta=(DisplayName="技能名称"))
	FText Name;
	/** 魔力独立显示，持续技能包含启动费用及每秒费用。 */
	UPROPERTY(BlueprintReadOnly, Category="技能详情", meta=(DisplayName="魔力消耗文本"))
	FText ManaText;
	/** 按流程连线生成的段落，异常紧跟所属子单元。 */
	UPROPERTY(BlueprintReadOnly, Category="技能详情", meta=(DisplayName="效果段落"))
	TArray<FText> Paragraphs;
	/** 与效果段落对应的子单元标题，供详情分段排版。 */
	UPROPERTY(BlueprintReadOnly, Category="技能详情", meta=(DisplayName="效果标题"))
	TArray<FText> Headings;
};

/** 技能静态描述生成接口，供技能背包和其他提示界面复用。 */
UCLASS(meta=(DisplayName="技能描述工具", Category="技能|描述"))
class LXARPG_API ULxSkillDescriptionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** 遍历实际释放入口及后续连线；当前版本统一使用命中时表述后续阶段。 */
	UFUNCTION(BlueprintCallable, Category="技能|描述", meta=(DisplayName="生成技能流程详情"))
	static FLxSkillDetailData DescribeFlow(const ULxSkillFlowAsset* Flow);
	/** 从子单元碰撞模板及最大缩放计算包围命中区域的半径，单位米。 */
	UFUNCTION(BlueprintPure, Category="技能|描述", meta=(DisplayName="计算技能最大命中半径（米）"))
	static float GetMaximumHitRadius(const ULxSkillFlowNode* Node);
	/** 计算单个球、胶囊或盒体到技能原点的最大距离，内部使用引擎厘米。 */
	static double GetCollisionRadius(const UPrimitiveComponent* Component, const FTransform& Transform);
};

/** 技能详情原生逻辑；布局由“技能详情”子类蓝图编辑。 */
UCLASS(Blueprintable, meta=(DisplayName="技能详情组件", Category="界面|技能背包"))
class LXARPG_API ULxSkillDetailWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 根据选中的技能快照刷新详情和符文效果。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 蓝图控件构造完成后同步图标和富文本。 */
	virtual void NativeConstruct() override;
	/** 设置当前技能；空对象清空详情，且不会创建技能执行对象。 */
	UFUNCTION(BlueprintCallable, Category="技能详情", meta=(DisplayName="设置详情技能"))
	void SetSkill(ULxSkillItem* Skill);
	/** 参数修改后可由蓝图主动重新生成详情。 */
	UFUNCTION(BlueprintCallable, Category="技能详情", meta=(DisplayName="刷新技能详情"))
	void RefreshDetails();
	/** 蓝图可用此事件更新自定义图标、段落或其他展示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="技能详情", meta=(DisplayName="技能详情数据更新"))
	void OnDetailsUpdated(const FLxSkillDetailData& Data);
	/** 蓝图获取完整的结构化显示数据。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取技能详情数据"))
	FLxSkillDetailData GetDetails() const { return Details; }
	/** 子类蓝图的文本绑定使用名称。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取详情技能名称"))
	FText GetSkillNameText() const;
	/** 子类蓝图的独立消耗栏绑定。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取详情魔力消耗"))
	FText GetManaText() const { return Details.ManaText; }
	/** 子类蓝图正文绑定，也可改为使用段落数组自行排版。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取详情效果正文"))
	FText GetDescriptionText() const;
	/** 返回带标题及重点数值样式的正文，纯文本接口仍可供其他界面使用。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取技能效果富文本"))
	FText GetStyledDescriptionText() const;
	/** 为子类蓝图的图标画刷提供选中技能图像。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取详情技能图标"))
	FSlateBrush GetSkillIconBrush() const;
	/** 汇总技能形态及释放方式，作为名称下方的说明。 */
	UFUNCTION(BlueprintPure, Category="技能详情", meta=(DisplayName="获取技能形态说明"))
	FText GetSkillSummaryText() const;
private:
	/** 当前选择保持有效引用，不持有技能执行实体。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="技能详情", meta=(DisplayName="当前详情技能"))
	TObjectPtr<ULxSkillItem> SelectedSkill;
	/** 选择或配置变化时更新，文本绑定不重复解析流程。 */
	UPROPERTY(Transient, VisibleInstanceOnly, Category="技能详情", meta=(DisplayName="详情数据缓存"))
	FLxSkillDetailData Details;
};
