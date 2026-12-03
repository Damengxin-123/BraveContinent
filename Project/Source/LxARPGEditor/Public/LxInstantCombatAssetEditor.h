#pragma once

#include "AssetTypeActions_Base.h"
#include "EditorUndoClient.h"
#include "Toolkits/AssetEditorToolkit.h"

class IDetailsView;
class IStructureDetailsView;
class UStruct;
class FStructOnScope;
class SGraphEditor;
class ULxEventBehaviorTree;
class ULxInstantCombatEdGraph;
class ULxInstantCombatEdNode;

/** 内容浏览器中即时战斗配置的专用编辑器入口。 */
class FLxInstantCombatAssetTypeActions : public FAssetTypeActions_Base
{
public:
	/** 以中文区分即时战斗和普通行为配置。 */
	virtual FText GetName() const override { return FText::FromString(TEXT("即时战斗行为树")); }
	/** 资产在内容浏览器使用的标识颜色。 */
	virtual FColor GetTypeColor() const override { return FColor(54, 170, 125); }
	/** 返回此入口支持的运行资产类型。 */
	virtual UClass* GetSupportedClass() const override;
	/** 即时战斗属于玩法配置。 */
	virtual uint32 GetCategories() override { return EAssetTypeCategories::Gameplay; }
	/** 从内容浏览器打开原生节点画布。 */
	virtual void OpenAssetEditor(const TArray<UObject*>& Objects, TSharedPtr<IToolkitHost> Host) override;
};

/** 在内容浏览器中用同一个节点编辑器打开 NPC 行为树。 */
class FLxNpcBehaviorAssetTypeActions : public FLxInstantCombatAssetTypeActions
{
public:
	/** 显示 NPC 资产的中文类型名。 */
	virtual FText GetName() const override { return FText::FromString(TEXT("NPC行为树")); }
	/** 返回 NPC 行为树类型。 */
	virtual UClass* GetSupportedClass() const override;
};

/** 为演出资产打开共享的行为图编辑器。 */
class FLxPerformanceAssetTypeActions : public FLxInstantCombatAssetTypeActions
{
public:
	/** 返回中文类型名。 */
	virtual FText GetName() const override { return FText::FromString(TEXT("演出行为树")); }
	/** 获取演出资产类型。 */
	virtual UClass* GetSupportedClass() const override;
};

/** 用共享事件图编辑队友的跟随与协战流程。 */
class FLxTeammateAssetTypeActions : public FLxInstantCombatAssetTypeActions
{
public:
	/** 返回队友资产的中文类型名。 */
	virtual FText GetName() const override { return FText::FromString(TEXT("队友行为树")); }
	/** 返回队友行为树资产类型。 */
	virtual UClass* GetSupportedClass() const override;
};

/** 用共享事件图编辑召唤物指令。 */
class FLxSummonAssetTypeActions : public FLxInstantCombatAssetTypeActions
{
public:
	/** 返回召唤物资产的中文类型名。 */
	virtual FText GetName() const override { return FText::FromString(TEXT("召唤物行为树")); }
	/** 返回召唤物行为树资产类型。 */
	virtual UClass* GetSupportedClass() const override;
};

/** 沿用普通行为树的原生图与详情工具，编辑即时战斗资产。 */
class FLxInstantCombatAssetEditor : public FAssetEditorToolkit, public FEditorUndoClient
{
public:
	/** 从运行配置生成画布并打开编辑器。 */
	void Init(EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, ULxEventBehaviorTree* Asset);
	/** 注销撤销监听。 */
	virtual ~FLxInstantCombatAssetEditor() override;
	/** 编辑器内的稳定标识。 */
	virtual FName GetToolkitFName() const override { return TEXT("LxInstantCombatEditor"); }
	/** 编辑器中文名称。 */
	virtual FText GetBaseToolkitName() const override;
	/** 嵌入式编辑页标题。 */
	virtual FString GetWorldCentricTabPrefix() const override { return GetBaseToolkitName().ToString(); }
	/** 嵌入式编辑页配色。 */
	virtual FLinearColor GetWorldCentricTabColorScale() const override { return FLinearColor(0.16, 0.51, 0.35); }
	/** 注册图画布页。 */
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& Manager) override;
	/** 注销图画布页。 */
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& Manager) override;
	/** 让撤销和重做后的资产与画布显示一致。 */
	virtual void PostUndo(bool bSuccess) override;
	/** 重做使用相同的刷新逻辑。 */
	virtual void PostRedo(bool bSuccess) override { PostUndo(bSuccess); }

private:
	/** 构造与普通行为树一致的原生画布和详情。 */
	TSharedRef<SDockTab> SpawnGraphTab(const FSpawnTabArgs& Args);
	/** 显示所选节点的参数，其连线由画布编辑。 */
	void OnSelectionChanged(const TSet<UObject*>& Selection);
	/** 以事务写入节点属性和改名引用。 */
	void CommitDetails(const FPropertyChangedEvent& Event);
	/** 删除所选配置节点并清理连线。 */
	void DeleteSelectedNodes();
	/** 聚焦发现敌人和发现技能威胁的流程。 */
	FReply FocusCombat();
	/** 显示整个配置画布。 */
	FReply ShowAll();
	/** 将节点重新排入对应分区。 */
	FReply ArrangeGraph();
	/** 动态显示运行配置校验结果。 */
	FText GetValidationText() const;
	/** 当前负责编辑的资产。 */
	TWeakObjectPtr<ULxEventBehaviorTree> EditingAsset;
	/** 资产拥有的持久布局图。 */
	TWeakObjectPtr<ULxInstantCombatEdGraph> EditingGraph;
	/** 节点参数当前选中的稳定对象。 */
	TWeakObjectPtr<ULxInstantCombatEdNode> SelectedNode;
	/** 画布的 Slate 控件。 */
	TSharedPtr<SGraphEditor> GraphEditor;
	/** 感知等共享资产参数的详情面板。 */
	TSharedPtr<IDetailsView> AssetDetails;
	/** 所选单个节点的配置详情面板。 */
	TSharedPtr<IStructureDetailsView> NodeDetails;
	/** 独立的属性副本，写入资产前先建立事务。 */
	TSharedPtr<FStructOnScope> Draft;
	/** 原生图编辑命令映射。 */
	TSharedPtr<FUICommandList> Commands;
};
