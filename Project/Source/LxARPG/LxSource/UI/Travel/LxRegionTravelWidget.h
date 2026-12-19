#pragma once

#include "LxARPG/LxSource/Core/Database/LxScreenWidget.h"
#include "LxRegionTravelWidget.generated.h"

class UProgressBar;
class UTextBlock;

/** 覆盖本地视口的跨区加载界面，蓝图可替换布局。 */
UCLASS(Blueprintable, DisplayName="跨区加载界面")
class LXARPG_API ULxRegionTravelWidget : public ULxScreenWidget
{
	GENERATED_BODY()

private:
	/** 显示遮罩可见期间的最新加载阶段和进度。 */
	virtual void RefreshUIFromSnapshot_Implementation() override;
	/** 当前加载进度快照。 */
	float ProgressSnapshot = 0.0f;
	/** 当前阶段的最新文字。 */
	FText StatusSnapshot;


public:
	/** 将流送阶段和进度同步到原生界面及蓝图。 */
	void UpdateLoading(float Progress, const FText& Status);

protected:
	/** 同步根控件，未指定蓝图布局时生成简洁的遮罩与进度条。 */
	virtual TSharedRef<SWidget> RebuildWidget() override;

	/** 供自定义布局更新进度条和当前阶段提示。 */
	UFUNCTION(BlueprintImplementableEvent, Category="界面|跨区加载", meta=(DisplayName="跨区加载内容更新"))
	void OnLoadingUpdated(float Progress, const FText& Status);

private:
	/** 默认布局的进度条。 */
	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> LoadingBar;

	/** 默认布局的状态文字。 */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LoadingStatus;
};
