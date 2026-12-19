#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "BCWardrobePlayer.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "BCWardrobeDisplay.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreviewActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxGameDataTablesManager.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"

/** 在独立世界用独立换装样例、装备和背包事务检查分区覆盖与恢复。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBCMageWardrobeTest, "BraveContinent.Wardrobe.FemaleMage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 不进入主地图，也不读写任何玩家存档。 */
bool FBCMageWardrobeTest::RunTest(const FString& Parameters)
{
    const ULxGameDataTablesManager* Manager = LxCharacterRace::GetConfiguredManager();
    if (!TestNotNull(TEXT("可玩角色配置"), Manager)) return false;
    const_cast<ULxGameDataTablesManager*>(Manager)->LoadDataTables();
    FLxCharacterSaveRecord Record;
    // 独立换装用例不向正式可玩角色表注册职业样例。
    const FGameplayTag Config = FGameplayTag::RequestGameplayTag(TEXT("角色配置.人类.女性.女魔法师"), false);
    UClass* Class = LoadClass<ABCWardrobePlayer>(nullptr, TEXT("/Game/项目内容/v2/角色/人类/女性/女魔法师/女魔法师.女魔法师_C"));
    // 与正式创建角色时一致，首次预览尚未产生游戏存档。
    Record.bHasGameplayData = false;
    Record.CharacterClass = Class;
    Record.CharacterConfigID = Config;
    Record.CharacterRace = ELxCharacterRaceType::Human;
    if (!TestTrue(TEXT("角色继承可换装玩家"), Class && Class->IsChildOf(ABCWardrobePlayer::StaticClass()))) return false;
    const auto Settings = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
        .CreateNavigation(false).CreateAISystem(false).EnableTraceCollision(true);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT
    {
        if (World->HasBegunPlay()) World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
    };
    World->InitializeActorsForPlay(FURL());
    ABCWardrobePlayer* Player = World->SpawnActor<ABCWardrobePlayer>(Class, FVector::ZeroVector, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("生成女魔法师"), Player)) return false;
    Player->SetCharacterConfigIDForSession(Config);
    Player->InitialCharacterInformation();
    TestTrue(TEXT("人类女性"), Player->GetCharacterRace() == ELxCharacterRaceType::Human &&
        Player->GetCharacterGender() == ELxCharacterGender::Female);
    auto* Set = Player->Wardrobe.Get();
    auto* Equip = Player->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!Set || !Equip || !Set->Body || !Set->Idle || !Set->Walk || Set->InitialOutfit.Num() != 6)
    {
        AddError(TEXT("身体、动作、装备或初始衣装缺失"));
        return false;
    }
    TArray<ULxItemSlotData*> Available;
    for (ULxItemSlotData* Slot : Equip->GetAllItems())
        if (Slot && !Slot->GetItem() && Slot->ItemIsEnter()) Available.Add(Slot);
    if (!TestTrue(TEXT("有足够的空格卸装"), Available.Num() >= Set->InitialOutfit.Num())) return false;
    TArray<ULxItemSlotData*> Worn;
    for (const FGameplayTag& Id : Set->InitialOutfit)
    {
        ULxItemSlotData* Found = nullptr;
        for (ULxItemSlotData* Slot : Equip->GetEquipmentSlots())
            if (Slot && Slot->GetItem() && Slot->GetItem()->ItemIDTag() == Id) Found = Slot;
        if (!TestNotNull(*FString::Printf(TEXT("初始装备：%s"), *Id.ToString()), Found)) return false;
        Worn.Add(Found);
    }
    /** 按实际玩家材质槽查询分区。 */
    const auto IsShown = [Player](FName Slot) { return Player->IsBodyRegionVisible(Slot); };
    TestTrue(TEXT("初始服装未遮住手和露肩"), IsShown(TEXT("Body_Hand")) && IsShown(TEXT("Body_Shoulder")));
    for (int32 I = 0; I < Worn.Num(); ++I)
    {
        ULxItemBase* Original = Worn[I]->GetItem();
        Available[I]->ItemEnterToThis(Worn[I]);
        if (!TestTrue(TEXT("同一件装备入包"), !Worn[I]->GetItem() && Available[I]->GetItem() == Original)) return false;
        if (I == 0)
        {
            TestTrue(TEXT("上衣卸下后上身和前臂恢复"), IsShown(TEXT("Body_Chest")) && IsShown(TEXT("Body_Forearm")));
            TestNull(TEXT("上衣从属网格已卸下"), Player->GetGarmentMesh(EBCGarmentSlot::Top));
        }
        if (I == 1)
            TestTrue(TEXT("裤袜重叠部分仍由长袜遮挡"), IsShown(TEXT("Body_Hip")) && !IsShown(TEXT("Body_Thigh")));
        if (I == 2)
            TestTrue(TEXT("脱下袜子恢复双腿和脚"), IsShown(TEXT("Body_Thigh")) && IsShown(TEXT("Body_Foot")));
    }
    for (const FSkeletalMaterial& Slot : Set->Body->GetMaterials())
        TestTrue(*FString::Printf(TEXT("全卸后恢复：%s"), *Slot.MaterialSlotName.ToString()), IsShown(Slot.MaterialSlotName));
    for (int32 I = Worn.Num() - 1; I >= 0; --I)
    {
        Worn[I]->ItemEnterToThis(Available[I]);
        if (!TestTrue(TEXT("从背包穿回原槽"), Worn[I]->GetItem() && !Available[I]->GetItem())) return false;
    }
    for (const FBCGarment& Garment : Set->Garments)
    {
        if (!Set->InitialOutfit.Contains(Garment.Item)) continue;
        TestTrue(TEXT("装备网格与配置一致"), Player->GetGarmentMesh(Garment.Slot) == Garment.Mesh);
        for (const FName Covered : Garment.Covers) TestFalse(*Covered.ToString(), IsShown(Covered));
    }
    // 菜单只有一个轻量展示角色，不允许真实玩家或档案被预览逻辑改写。
    ALxMenuPreviewActor* Preview = World->SpawnActor<ALxMenuPreviewActor>();
    if (!Preview || !Preview->Configure(Record, FTransform::Identity)) return false;
    BCWardrobeDisplay::UpdateMenu(Preview, &Record);
    /** 统计当前预览模型已装载的衣装，排除主身体。 */
    const auto CountPreviewParts = [Preview]()
    {
        TInlineComponentArray<USkeletalMeshComponent*> Components(Preview);
        int32 Count = 0;
        for (const auto* Comp : Components)
            if (Comp->ComponentHasTag(TEXT("衣装预览")) && Comp->GetSkeletalMeshAsset()) ++Count;
        return Count;
    };
    TestEqual(TEXT("新角色展示初始六件"), CountPreviewParts(), 6);
    Record.bHasGameplayData = true;
    BCWardrobeDisplay::UpdateMenu(Preview, &Record);
    TestEqual(TEXT("存档为空装时不自动穿回"), CountPreviewParts(), 0);
    FLxItemSlotSaveRecord& SavedCoat = Record.EquipmentSlots.AddDefaulted_GetRef();
    SavedCoat.Item.ItemIDTag = Set->InitialOutfit[0];
    SavedCoat.Item.ItemCount = 1;
    BCWardrobeDisplay::UpdateMenu(Preview, &Record);
    TestEqual(TEXT("保存一件只恢复一件"), CountPreviewParts(), 1);
    BCWardrobeDisplay::UpdateMenu(Preview, nullptr);
    TestEqual(TEXT("切换角色时清理预览"), CountPreviewParts(), 0);
    AddInfo(TEXT("已验证女法师实际建角、六件装备卸入背包、重叠遮挡、全部恢复、反向穿回及选角快照。"));
    return !HasAnyErrors();
}

#endif
