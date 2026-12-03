#include "LxMigrationAssetLibrary.h"
#include "LxInteractionTreeEdGraph.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"
#include "LxARPG/Migration/LxMigrationSampleCharacter.h"
#include "LxARPG/Migration/LxMigrationPulse.h"
#include "LxARPG/Migration/LxMigrationServiceActor.h"
#include "Components/StaticMeshComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Interaction/DataType/LxInteractionTreeAsset.h"
#include "LxARPG/LxSource/Model/Quest/DataType/LxQuestSeriesAsset.h"
#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"
#include "LxARPG/LxSource/Player/Controllers/LxPlayerController.h"
#include "LxARPG/LxSource/Model/Profession/DataType/LxProfessionTreeAsset.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"

namespace
{
/** 按测试资产用途选择内容目录，后续重建保持整理后的结构。 */
FString SamplePackagePath(const FString& Name, UClass* AssetClass)
{
    FString Folder = TEXT("其他");
    if (AssetClass->IsChildOf(UDataTable::StaticClass())) Folder = TEXT("数据表");
    else if (AssetClass->IsChildOf(ULxGameDataTablesManager::StaticClass()) || AssetClass->IsChildOf(AGameModeBase::StaticClass())) Folder = TEXT("系统");
    else if (AssetClass->IsChildOf(ALxPlayerCharacter::StaticClass())) Folder = TEXT("角色");
    else if (AssetClass->IsChildOf(ALxMigrationServiceActor::StaticClass()) || AssetClass->IsChildOf(ULxInteractionTreeAsset::StaticClass())) Folder = TEXT("交互");
    else if (AssetClass->IsChildOf(ULxSkillFlowAsset::StaticClass())) Folder = TEXT("技能");
    else if (AssetClass->IsChildOf(ULxProfessionTreeAsset::StaticClass())) Folder = TEXT("职业");
    else if (AssetClass->IsChildOf(ULxQuestSeriesAsset::StaticClass())) Folder = TEXT("任务");
    return TEXT("/Game/项目内容/测试资产/架构测试/") + Folder + TEXT("/") + Name;
}
/** 保存独立测试包，拒绝写入其他目录。 */
bool SaveSample(UObject* Asset)
{
    UPackage* Package = Asset->GetOutermost();
    if (!Package->GetName().StartsWith(TEXT("/Game/项目内容/测试资产/架构测试/"))) return false;
    FAssetRegistryModule::AssetCreated(Asset);
    Package->MarkPackageDirty();
    FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}
/** 创建或取得测试资产，保留同名包的对象身份。 */
template<typename T> T* SampleAsset(const FString& Name)
{
    const FString Path = SamplePackagePath(Name, T::StaticClass());
    if (T* Existing = LoadObject<T>(nullptr, *(Path + TEXT(".") + Name))) return Existing;
    return NewObject<T>(CreatePackage(*Path), *Name, RF_Public | RF_Standalone);
}
/** 创建派生蓝图，以便使用者继续配置外观和布局。 */
UBlueprint* SampleBlueprint(const FString& Name, UClass* Parent)
{
    const FString Path = SamplePackagePath(Name, Parent);
    if (UBlueprint* Existing = LoadObject<UBlueprint>(nullptr, *(Path + TEXT(".") + Name))) return Existing;
    return FKismetEditorUtilities::CreateBlueprint(Parent, CreatePackage(*Path), *Name, BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
}
/** 用原有稳定标签创建词条引用。 */
FLxEntryQuote Entry(const TCHAR* Name, float Scale = 1.00f)
{
    FLxEntryQuote Quote; Quote.EntryID = FGameplayTag::RequestGameplayTag(Name); Quote.EntryProportion = Scale; return Quote;
}
}

FString ULxMigrationAssetLibrary::BuildSampleAssets()
{
    FString IndexText;
    const FString Folder = FPaths::ProjectDir() / TEXT("迁移/测试数据");
    if (!FFileHelper::LoadFileToString(IndexText, *(Folder / TEXT("配置索引.json")))) return TEXT("失败：缺少样例索引");
    TSharedPtr<FJsonObject> Index;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(IndexText), Index)) return TEXT("失败：索引不是有效JSON");

    UBlueprint* PlayerBP = SampleBlueprint(TEXT("测试旅人"), ALxMigrationSampleCharacter::StaticClass());
    FKismetEditorUtilities::CompileBlueprint(PlayerBP);
    ALxMigrationSampleCharacter* Player = CastChecked<ALxMigrationSampleCharacter>(PlayerBP->GeneratedClass->GetDefaultObject());
    Player->GetMesh()->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/外部资产/模型/骨骼网格体/SKM_Manny_Simple.SKM_Manny_Simple")));
    Player->GetMesh()->SetRelativeLocation(FVector(0.00,0.00,-90.00));
    Player->GetMesh()->SetRelativeRotation(FRotator(0.00,-90.00,0.00));
    Player->GetMesh()->SetAnimInstanceClass(LoadClass<UAnimInstance>(nullptr, TEXT("/Game/外部资产/动画/动画蓝图/ABP_Unarmed.ABP_Unarmed_C")));
    Player->InitialItems.Reset(); Player->InitialSkills.Reset(); Player->InitialProfessions.Reset();

    // 先构建被技能表引用的流程，不依赖原项目的美术资产。
    ULxSkillFlowAsset* Flow = SampleAsset<ULxSkillFlowAsset>(TEXT("测试冲击"));
    Flow->Nodes.Reset(); Flow->EntryPackages.Reset(); Flow->ManaCost = 5.00f;
    ULxSkillFlowNode* Start = NewObject<ULxSkillFlowNode>(Flow); Start->Id = FGuid::NewGuid();
    ULxSkillFlowNode* Hit = NewObject<ULxSkillFlowNode>(Flow); Hit->Id = FGuid::NewGuid(); Hit->Kind = ELxSkillFlowNodeKind::Area;
    Hit->AreaClass = ALxMigrationPulse::StaticClass(); Hit->EntryPackageIndex = 0;
    Start->Next.Add(Hit->Id); Flow->Nodes = {Start, Hit};
    FLxSkillEntryPackage Damage; Damage.EntryQuotes.Add(Entry(TEXT("词条.造成伤害.伤害转换.基础伤害转换为火焰伤害")));
    Flow->EntryPackages.Add(Damage);
    FText FlowError; if (!Flow->Validate(FlowError)) return TEXT("失败：") + FlowError.ToString();
    if (!SaveSample(Flow)) return TEXT("失败：技能保存失败");

    UBlueprint* ManagerBP = SampleBlueprint(TEXT("测试数据配置"), ULxGameDataTablesManager::StaticClass());
    FKismetEditorUtilities::CompileBlueprint(ManagerBP);
    ULxGameDataTablesManager* Manager = CastChecked<ULxGameDataTablesManager>(ManagerBP->GeneratedClass->GetDefaultObject());
    for (const auto& Pair : Index->Values)
    {
        const FString Key(*Pair.Key);
        const auto Definition = Pair.Value->AsObject();
        const FString SchemaPath = Definition->GetStringField(TEXT("schema"));
        UScriptStruct* Schema = LoadObject<UScriptStruct>(nullptr, *SchemaPath);
        if (!Schema) return TEXT("失败：行结构不存在 ") + SchemaPath;
        const FString AssetPath = Definition->GetStringField(TEXT("asset"));
        UDataTable* Table = SampleAsset<UDataTable>(FPackageName::GetShortName(AssetPath)); Table->RowStruct = Schema;
        FString Rows; if (!FFileHelper::LoadFileToString(Rows, *(Folder / (Key + TEXT(".json"))))) return TEXT("失败：缺少表格JSON");
        const TArray<FString> Problems = Table->CreateTableFromJSONString(Rows);
        if (!Problems.IsEmpty()) return Key + TEXT(": ") + FString::Join(Problems,TEXT("\n"));
        if (!SaveSample(Table)) return TEXT("失败：数据表保存失败");
        if (FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Manager->GetClass(), *Pair.Key)) Property->SetObjectPropertyValue_InContainer(Manager,Table);
        if (Key.Contains(TEXT("ItemTable")) && !Key.Contains(TEXT("Buff")))
        {
            for (const auto& Row : Table->GetRowMap())
            {
                const FLxItemInformationBase* Item = reinterpret_cast<const FLxItemInformationBase*>(Row.Value);
                if (Key.Contains(TEXT("Skill"))) Player->InitialSkills.Add(Item->ItemIDTag);
                else Player->InitialItems.Add(FLxItemQuote(Item->ItemIDTag, Item->ItemType == ELxItemType::Equipment ? 1 : (Item->ItemSellPrice == 1 && Item->ItemType == ELxItemType::Material ? 100 : 5)));
            }
        }
    }
    ULxProfessionTreeAsset* Tree = SampleAsset<ULxProfessionTreeAsset>(TEXT("测试职业")); Tree->Professions.Reset(); Tree->Influences.Reset();
    const TCHAR* Tags[] = {TEXT("职业.战斗.测试战士"),TEXT("职业.战斗.测试法师"),TEXT("职业.采集.测试矿工")};
    const TCHAR* Names[] = {TEXT("战士"),TEXT("法师"),TEXT("矿工")};
    for (int32 I=0; I<3; ++I)
    {
        ULxProfessionTreeDefinition* Profession = NewObject<ULxProfessionTreeDefinition>(Tree);
        Profession->ProfessionID = FGameplayTag::RequestGameplayTag(Tags[I]); Profession->DisplayName = FText::FromString(Names[I]);
        Profession->Description = FText::FromString(TEXT("架构测试职业，共三个等级。"));
        Profession->ProfessionCategory = I==2 ? ELxProfessionTreeCategory::Gathering : ELxProfessionTreeCategory::Combat;
        for (int32 Level=0; Level<3; ++Level) { FLxProfessionLevelEffectConfig Config; Config.LevelEntryQuotes.Add(Entry(I==1 ? TEXT("词条.属性修改.标量.智慧增加1") : TEXT("词条.属性修改.标量.力量增加1"),2.00f)); Profession->Levels.Add(Config); }
        Tree->Professions.Add(Profession);
        if (I==0) Player->InitialProfessions.Add(Profession->ProfessionID);
    }
    Tree->RefreshAllLevelExperience();
    const TArray<FText> ProfessionErrors = Tree->ValidateConfiguration();
    if (!ProfessionErrors.IsEmpty()) return TEXT("失败：") + ProfessionErrors[0].ToString();
    Manager->ProfessionTreeAsset = Tree;

    ULxQuestSeriesAsset* Quests = SampleAsset<ULxQuestSeriesAsset>(TEXT("新手委托"));
    const FGameplayTag Series = FGameplayTag::RequestGameplayTag(TEXT("任务.架构试炼"));
    Quests->SetQuestSeriesId(Series); Quests->EditQuestNodes().Reset(); Quests->EditQuestLinks().Reset();
    for (const TCHAR* Name : {TEXT("任务.架构试炼.认识服务台"), TEXT("任务.架构试炼.准备出发")})
    {
        FLxQuestNodeDefinition Quest; Quest.QuestId=FGameplayTag::RequestGameplayTag(Name);
        Quest.DeveloperName = *Quest.QuestId.ToString(); Quest.DisplayName=FText::FromString(Quest.QuestId.GetTagName().ToString().RightChop(8));
        Quest.DisplayDescription=FText::FromString(TEXT("在服务台接受并提交委托，领取测试金币。"));
        Quest.QuestContent=Quest.DisplayDescription;
        Quest.RewardItemList.Add(FLxItemQuote(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.货币.金币")),20));
        Quests->EditQuestNodes().Add(Quest);
    }
    FLxQuestNodeLink Link; Link.FromQuestId=Quests->EditQuestNodes()[0].QuestId; Link.ToQuestId=Quests->EditQuestNodes()[1].QuestId; Quests->EditQuestLinks().Add(Link);
    UDataTable* QuestIndex=SampleAsset<UDataTable>(TEXT("任务索引")); QuestIndex->RowStruct=FLxQuestSeriesRegistryRow::StaticStruct(); QuestIndex->EmptyTable();
    FLxQuestSeriesRegistryRow QuestRow; QuestRow.QuestSeriesId=Series; QuestRow.QuestSeriesAsset=Quests; QuestIndex->AddRow(TEXT("新手委托"),QuestRow); Manager->m_pQuestSeriesIndexTable=QuestIndex;
    if (!SaveSample(Quests) || !SaveSample(QuestIndex)) return TEXT("失败：任务保存失败");

    ULxInteractionTreeAsset* Services=SampleAsset<ULxInteractionTreeAsset>(TEXT("服务台交互"));
    // 重建测试数据时保留稳定节点身份，已有地图档仍能定位仓库、商店和宝箱。
    TArray<FGuid> PreviousNodeIDs;
    for (const ULxInteractionTreeNodeData* Node : Services->Nodes) PreviousNodeIDs.Add(Node ? Node->NodeId : FGuid());
    Services->Nodes.Reset(); Services->Roots.Reset();
    Services->Features.bEnableTreasureChest=true; Services->Features.bEnableWarehouse=true; Services->Features.bEnableTradeContainer=true;
    Services->Features.bEnableTriggerMechanism=true; Services->Features.bEnableItemTransfer=true; Services->Features.bEnableFunctionPage=true; Services->Features.bEnableQuest=true;
    Services->Features.bEnableProfessionLearning = true;
    Services->Features.MultipleNodeTypes.Add(ELxInteractionActionType::Quest);
    ULxInteractionTreeNodeData* Entrance=NewObject<ULxInteractionTreeNodeData>(Services);
    Entrance->NodeId=PreviousNodeIDs.IsValidIndex(0) && PreviousNodeIDs[0].IsValid() ? PreviousNodeIDs[0] : FGuid::NewGuid();
    Entrance->Type=ELxInteractionActionType::Entrance;
    Entrance->PromptText=FText::FromString(TEXT("测试服务台")); Entrance->NpcDialogueText=FText::FromString(TEXT("这里可以测试交易、仓库、宝箱、委托和装备打造。"));
    Services->Nodes.Add(Entrance); Services->Roots.Add(Entrance->NodeId);
    for (ELxInteractionActionType Type : {ELxInteractionActionType::TreasureChest,ELxInteractionActionType::Warehouse,ELxInteractionActionType::TradeContainer,ELxInteractionActionType::TriggerMechanism,ELxInteractionActionType::ItemTransfer,ELxInteractionActionType::FunctionPage,ELxInteractionActionType::Quest,ELxInteractionActionType::Quest,ELxInteractionActionType::LearnProfession})
    {
        ULxInteractionTreeNodeData* Node=NewObject<ULxInteractionTreeNodeData>(Services);
        const int32 NodeIndex=Services->Nodes.Num();
        Node->NodeId=PreviousNodeIDs.IsValidIndex(NodeIndex) && PreviousNodeIDs[NodeIndex].IsValid() ? PreviousNodeIDs[NodeIndex] : FGuid::NewGuid(); Node->Type=Type;
        Node->PromptText=ULxInteractionTreeAsset::GetTypeLabel(Type); Node->OptionOrder=Services->Nodes.Num();
        // 独立业务窗口打开时隐藏对话，避免对话层截断仓库与背包之间的快捷交接。
        Node->bCloseInteractionDialogue=Type==ELxInteractionActionType::Warehouse || Type==ELxInteractionActionType::TreasureChest
            || Type==ELxInteractionActionType::TradeContainer || Type==ELxInteractionActionType::FunctionPage;
        if (Type==ELxInteractionActionType::Quest) { Node->QuestConfig.QuestSeriesId=Series; Node->QuestConfig.QuestId=Quests->EditQuestNodes()[Services->Nodes.Num()==7 ? 0 : 1].QuestId; }
        if (Type == ELxInteractionActionType::LearnProfession)
        {
            Node->TaughtProfession = FGameplayTag::RequestGameplayTag(TEXT("职业.战斗.测试法师"));
            Node->PromptText = FText::GetEmpty();
            Node->bCloseInteractionDialogue = true;
        }
        Entrance->Children.Add(Node->NodeId); Services->Nodes.Add(Node);
    }
    FText InteractionError; if (!Services->ValidateTree(InteractionError)) return TEXT("失败：")+InteractionError.ToString();
    UBlueprint* ServiceBP=SampleBlueprint(TEXT("测试服务台"),ALxMigrationServiceActor::StaticClass()); FKismetEditorUtilities::CompileBlueprint(ServiceBP);
    ALxMigrationServiceActor* Service=CastChecked<ALxMigrationServiceActor>(ServiceBP->GeneratedClass->GetDefaultObject());
    Service->DisplayMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Service->Interaction->InteractionTreeAsset=Services;
    auto& Config=Service->Interaction->FeatureConfig;
    Config.bEnableTreasureChest=true; Config.bEnableWarehouse=true; Config.bEnableTradeContainer=true; Config.bEnableTriggerMechanism=true; Config.bEnableItemTransfer=true; Config.bEnableFunctionPage=true; Config.bEnableQuest=true;
    Config.bEnableProfessionLearning = true;
    Config.TreasureChestConfig.ItemList=Player->InitialItems; Config.TreasureChestConfig.AcquireCompletionLimit=1;
    Config.WarehouseConfig.SlotCount=20;
    Config.TradeContainerConfig.TradeItems.Reset();
    for (const FLxItemQuote& Item : Player->InitialItems)
    {
        FLxTradeItemConfig Offer; Offer.ItemIDTag=Item.ItemIDTag;
        // 装备不可堆叠，超过模板上限会生成空商品槽。
        Offer.ItemCount=Item.ItemIDTag.MatchesTag(FGameplayTag::RequestGameplayTag(TEXT("物品.装备"))) ? 1 : 5;
        Config.TradeContainerConfig.TradeItems.Add(Offer);
    }
    FLxTradeItemConfig& ProfessionBook = Config.TradeContainerConfig.TradeItems.AddDefaulted_GetRef();
    ProfessionBook.ItemIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.消耗品.职业书.实习魔法师"));
    ProfessionBook.ItemCount = 5;
    Config.ItemTransferConfig.ItemList={FLxItemQuote(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.货币.金币")),50)};
    Config.FunctionPageConfig.PageWidgetClass=LoadClass<ULxUIBaseObject>(nullptr,TEXT("/Game/项目内容/UI/角色UI界面/制造界面/装备打造.装备打造_C"));
    if (!SaveSample(Services) || !SaveSample(ServiceBP)) return TEXT("失败：服务台保存失败");
    if (!SaveSample(Tree) || !SaveSample(PlayerBP) || !SaveSample(ManagerBP)) return TEXT("失败：蓝图或职业保存失败");

    UBlueprint* ModeBP = SampleBlueprint(TEXT("测试游戏模式"), ALxARPGGameMode::StaticClass());
    FKismetEditorUtilities::CompileBlueprint(ModeBP);
    AGameModeBase* Mode = CastChecked<AGameModeBase>(ModeBP->GeneratedClass->GetDefaultObject());
    Mode->PlayerControllerClass = ALxPlayerController::StaticClass(); Mode->DefaultPawnClass = PlayerBP->GeneratedClass;
    if (!SaveSample(ModeBP)) return TEXT("失败：游戏模式保存失败");
    return FString::Printf(TEXT("成功：%d张真实数据表、3个职业、1个技能、角色与游戏模式已保存。"),Index->Values.Num());
}

void ULxMigrationAssetLibrary::CheckEquipmentSlotTransfer(ALxPlayerController* Controller, bool bFromEquipment, int32 SourceIndex, int32 TargetIndex)
{
    if (Controller) Controller->ServerMoveEquipmentSlot(bFromEquipment, SourceIndex, TargetIndex);
}
bool ULxMigrationAssetLibrary::AppendProfessionTeaching(ULxInteractionTreeAsset* Tree, FGameplayTag Profession)
{
    if (!Tree || !Profession.IsValid()) return false;
    if (Tree->Nodes.ContainsByPredicate([Profession](const ULxInteractionTreeNodeData* Node)
    {
        return Node && Node->Type == ELxInteractionActionType::LearnProfession && Node->TaughtProfession == Profession;
    })) return true;

    FText Error;
    if (!Tree->ValidateTree(Error)) return false;

    ULxInteractionTreeNodeData* Parent = nullptr;
    for (const FGuid& RootID : Tree->Roots)
    {
        ULxInteractionTreeNodeData* Root = Tree->FindNode(RootID);
        if (Root && Root->Type == ELxInteractionActionType::Entrance) { Parent = Root; break; }
    }
    auto* Graph = Cast<ULxInteractionTreeEdGraph>(Tree->EditorGraph);
    ULxInteractionTreeEdGraphNode* GraphParent = nullptr;
    if (Graph)
    {
        for (UEdGraphNode* Existing : Graph->Nodes)
        {
            auto* Entry = Cast<ULxInteractionTreeEdGraphNode>(Existing);
            if (Entry && (Parent ? Entry->Data == Parent : Entry->bStart)) { GraphParent = Entry; break; }
        }
        if (!GraphParent || !GraphParent->FindPin(TEXT("子项"))) return false;
    }

    Tree->Modify();
    Tree->Features.bEnableProfessionLearning = true;
    Tree->Features.MultipleNodeTypes.Add(ELxInteractionActionType::LearnProfession);
    auto* Data = NewObject<ULxInteractionTreeNodeData>(Tree, NAME_None, RF_Transactional);
    Data->NodeId = FGuid::NewGuid();
    Data->Type = ELxInteractionActionType::LearnProfession;
    Data->TaughtProfession = Profession;
    Data->bCloseInteractionDialogue = true;
    Data->OptionOrder = Tree->Nodes.Num();
    Tree->Nodes.Add(Data);
    if (Parent)
    {
        Parent->Modify();
        Parent->Children.Add(Data->NodeId);
    }
    else Tree->Roots.Add(Data->NodeId);

    if (Graph)
    {
        Graph->Modify();
        GraphParent->Modify();
        int32 NodeY = GraphParent->NodePosY;
        for (const UEdGraphNode* Existing : Graph->Nodes) NodeY = FMath::Max(NodeY, Existing->NodePosY + 160);
        FGraphNodeCreator<ULxInteractionTreeEdGraphNode> Creator(*Graph);
        ULxInteractionTreeEdGraphNode* Added = Creator.CreateNode();
        Added->Data = Data;
        Added->NodePosX = GraphParent->NodePosX + 320;
        Added->NodePosY = NodeY;
        Creator.Finalize();
        GraphParent->FindPin(TEXT("子项"))->MakeLinkTo(Added->FindPin(TEXT("父项")));
        Graph->NotifyGraphChanged();
    }
    Tree->MarkPackageDirty();
    return Tree->ValidateTree(Error);
}
