#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxRuneSkillTypes.h"
#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxRuneAssemblerWidget.generated.h"

class UImage;
class UTexture2D;
class UButton;
class UEditableTextBox;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;
class ULxCharacterDataTransactionComponent;
class ULxRuneAssemblerWidget;

/** 可点击和拖放的符文列表项或组装孔位。 */
UCLASS()
class ULxRuneSlotWidget : public ULxScreenWidget
{
	GENERATED_BODY()
public:
	/** 配置显示、来源或目标索引。来源条目的阶段索引为空。 */
	void Configure(ULxRuneAssemblerWidget* InAssembler, FName InRune, const FText& Label, const FText& Tip,
		int32 InStage, int32 InModifier, bool bInDragPreview = false);

protected:
	/** 根据孔位状态生成原生交互控件。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 从列表拾取技术，或在组装板里放入及移除技术。 */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;

	/** 从已学列表开始拖动技术。 */
	virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent, UDragDropOperation*& OutOperation) override;

	/** 对可接受该修饰或效果的孔位显示高亮。 */
	virtual bool NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

	/** 恢复孔位未悬停的颜色。 */
	virtual void NativeOnDragLeave(const FDragDropEvent& Event, UDragDropOperation* Operation) override;

	/** 将拖入的已学符文交给组装界面处理。 */
	virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

private:
	/** 刷新孔位选中与拖放反馈。 */
	void UpdateColor(bool bHighlight);

	/** 所属组装界面。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxRuneAssemblerWidget> Assembler;

	/** 由轮廓贴图提供的选择与拖放反馈。 */
	UPROPERTY(Transient)
	TObjectPtr<UImage> HighlightImage;

	/** 拖放预览仅显示符文图形。 */
	bool bDragPreview = false;

	/** 列表来源或当前已装入的技术标识。 */
	FName Rune;

	/** 当前孔位所在阶段，列表符文为 INDEX_NONE。 */
	int32 Stage = INDEX_NONE;

	/** 当前修饰索引，效果孔为 INDEX_NONE。 */
	int32 Modifier = INDEX_NONE;

	/** 控件显示的技术名称或空槽名称。 */
	FText SlotLabel;
};

/** 符文组装界面的草稿、兼容判定与提交逻辑，布局由蓝图绑定。 */
UCLASS(Blueprintable, meta=(DisplayName="符文技能组装界面"))
class LXARPG_API ULxRuneAssemblerWidget : public ULxUIBaseObject
{
	GENERATED_BODY()

private:
	/** 在可见时显示本次编辑状态和已经掌握的符文。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;

public:
	/** 打开新建草稿或拷贝已有配方到独立的编辑草稿。 */
	bool BeginAssembly(ULxCharacterDataTransactionComponent* InBackpack, FGuid EditId);

	/** 获取当前草稿，供蓝图扩展与界面预览使用。 */
	UFUNCTION(BlueprintPure, Category="技能|符文组装", DisplayName="获取技能草稿")
	FLxRuneSkillRecipe GetDraft() const { return Draft; }

	/** 当前草稿更新时通知布局蓝图。 */
	UFUNCTION(BlueprintImplementableEvent, Category="技能|符文组装", DisplayName="技能草稿已更新")
	void OnDraftChanged(const FLxRuneSkillRecipe& InDraft, const FText& Description, float ManaCost);

	/** 判断技术是否可以放入指定孔位。 */
	UFUNCTION(BlueprintPure, Category="技能|符文组装", DisplayName="检查符文能否装入孔位")
	bool CanPlaceRune(FName Rune, int32 Stage, int32 Modifier) const;

	/** 将已学技术放入草稿的指定孔位。 */
	UFUNCTION(BlueprintCallable, Category="技能|符文组装", DisplayName="装入符文")
	bool PlaceRune(FName Rune, int32 Stage, int32 Modifier);

	/** 移除当前孔位，余下孔位依次移到前方。 */
	UFUNCTION(BlueprintCallable, Category="技能|符文组装", DisplayName="移除符文")
	bool RemoveRune(int32 Stage, int32 Modifier);

	/** 放入当前从左侧列表选中的技术。 */
	void SelectRune(FName Rune);

	/** 关闭组装页并丢弃草稿。 */
	virtual void CloseUIDisplay() override;

protected:
	/** 绑定蓝图布局控件并生成当前草稿的孔位。 */
	virtual void NativeConstruct() override;

	/** 清理角色事件，避免界面卸载时仍处理提交回执。 */
	virtual void NativeDestruct() override;

private:
	/** 显示效果技术。 */
	UFUNCTION()
	void ShowEffects();

	/** 显示伤害修饰技术。 */
	UFUNCTION()
	void ShowDamageModifiers();

	/** 显示效果修饰技术。 */
	UFUNCTION()
	void ShowEffectModifiers();

	/** 记录并实时校验玩家编辑的技能名称。 */
	UFUNCTION()
	void ChangeName(const FText& Text);

	/** 将有效配方提交给角色技能背包。 */
	UFUNCTION(BlueprintCallable, Category="技能|符文组装", DisplayName="封装技能")
	void SealSkill();

	/** 更新待提交状态并处理当前草稿的返回结果。 */
	UFUNCTION()
	void OnSkillSubmitted(FGuid RequestId, const FText& Error);

	/** 从当前已学技术刷新列表和孔位。 */
	void RefreshLearnedRunes();

	/** 依据所选分类生成左侧符文列表。 */
	void RefreshRuneList();

	/** 根据阶段生成孔位并刷新实际预览。 */
	void RefreshStages();

	/** 使用封装相同的编译规则重建阶段预览。 */
	void CompilePreview();

	/** 使用已缓存的阶段预览同步名称和提交状态。 */
	void RefreshPreview();

	/** 查询所选或悬停用的符文展示资料。 */
	const FLxRuneDisplayData* FindLearned(FName Id) const;

	/** 生成单个符文卡，来源索引为空表示左侧列表项。 */
	ULxRuneSlotWidget* CreateSlot(FName Id, const FText& Fallback, int32 Stage, int32 Modifier);

	/** 可用符文列表的内容容器。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UVerticalBox> RuneList;

	/** 技能阶段横向排列的内容容器。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UHorizontalBox> RuneStages;

	/** 技能自定义名称输入。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UEditableTextBox> RuneName;

	/** 技能实际效果预览。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> RuneSummary;

	/** 配方总魔力费用。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> RuneMana;

	/** 显示兼容性错误与封装结果。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> RuneError;

	/** 效果符文分类按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> RuneEffects;

	/** 伤害修饰分类按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> RuneDamage;

	/** 效果修饰分类按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> RuneModifiers;

	/** 确认封装按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> RuneSeal;

	/** 返回技能背包按钮。 */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UButton> RuneClose;

	/** 正六边形效果符文的外壳贴图。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="效果符文外壳"))
	TObjectPtr<UTexture2D> EffectShell;

	/** 正六边形效果空孔的贴图。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="效果符文孔"))
	TObjectPtr<UTexture2D> EffectSocket;

	/** 正六边形的选中与拖放高亮。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="效果符文高亮"))
	TObjectPtr<UTexture2D> EffectHighlight;

	/** 圆形修饰符文的外壳贴图。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="修饰符文外壳"))
	TObjectPtr<UTexture2D> ModifierShell;

	/** 圆形修饰空孔的贴图。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="修饰符文孔"))
	TObjectPtr<UTexture2D> ModifierSocket;

	/** 圆形的选中与拖放高亮。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="修饰符文高亮"))
	TObjectPtr<UTexture2D> ModifierHighlight;

	/** 按符文目录的稳定标识指定外壳内的图标。 */
	UPROPERTY(EditDefaultsOnly, Category="技能|符文外观", meta=(DisplayName="符文图标"))
	TMap<FName, TObjectPtr<UTexture2D>> RuneIcons;

	/** 当前角色生产技能的业务模块。 */
	UPROPERTY(Transient)
	TObjectPtr<ULxCharacterDataTransactionComponent> Backpack;

	/** 当前未保存的配方。 */
	FLxRuneSkillRecipe Draft;

	/** 只展示本角色已学过的技术。 */
	TArray<FLxRuneDisplayData> Learned;

	/** 当前可用技术分类。 */
	ELxRuneCategory Category = ELxRuneCategory::Effect;

	/** 当前从列表点选的技术。 */
	FName SelectedRune;

	/** 当前查看修饰兼容性的效果阶段。 */
	int32 ActiveStage = INDEX_NONE;

	/** 阶段编译结果，用于名称输入时无需重新创建流程。 */
	FText PreviewDescription;

	/** 阶段编译失败的说明。 */
	FText PreviewError;

	/** 阶段预览的魔力总额。 */
	float PreviewMana = 0.00f;

	/** 当前阶段组合是否可以执行。 */
	bool bPreviewValid = false;

	/** 正在等待权威端处理的请求。 */
	FGuid PendingRequest;

	friend class ULxRuneSlotWidget;
};
