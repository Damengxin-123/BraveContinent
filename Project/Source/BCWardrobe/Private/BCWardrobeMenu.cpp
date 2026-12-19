#include "BCWardrobeMenu.h"

#include "BCWardrobeDisplay.h"
#include "BCWardrobePlayer.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMenuPreviewActor.h"
#include "LxARPG/LxSource/Systems/MainMenu/LxMainMenuSubsystem.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"

void UBCWardrobeMenu::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (IsRunningDedicatedServer()) return;
    Menu = Collection.InitializeDependency<ULxMainMenuSubsystem>();
    if (Menu.IsValid())
    {
        Menu->OnMenuStateChanged.AddUObject(this, &UBCWardrobeMenu::OnSelectionChanged);
        OnSelectionChanged();
    }
}

void UBCWardrobeMenu::Deinitialize()
{
    if (Menu.IsValid()) Menu->OnMenuStateChanged.RemoveAll(this);
    Menu.Reset();
    Super::Deinitialize();
}

void UBCWardrobeMenu::OnSelectionChanged()
{
    if (const auto* Source = Menu.Get())
        BCWardrobeDisplay::UpdateMenu(Source->GetAppearancePreview().Get(), Source->GetAppearanceRecord());
}

void BCWardrobeDisplay::UpdateMenu(ALxMenuPreviewActor* Preview, const FLxCharacterSaveRecord* Record)
{
    if (!Preview) return;
    USkeletalMeshComponent* Body = nullptr;
    TArray<TObjectPtr<USkeletalMeshComponent>> Parts;
    Parts.SetNum(static_cast<int32>(EBCGarmentSlot::Count));
    TInlineComponentArray<USkeletalMeshComponent*> Components(Preview);
    // 组件直接挂在菜单模型上，复用菜单角色时只替换变动的部件。
    static const FName Group(TEXT("衣装预览"));
    for (auto* Comp : Components)
    {
        if (!Comp->ComponentHasTag(Group))
        {
            if (Comp->GetAttachParent() == Preview->GetRootComponent()) Body = Comp;
            continue;
        }
        if (Comp->ComponentTags.Num() >= 2)
        {
            const int32 Index = FCString::Atoi(*Comp->ComponentTags[1].ToString());
            if (Parts.IsValidIndex(Index)) Parts[Index] = Comp;
        }
    }
    if (!Body) return;
    const UClass* Class = Record ? Record->CharacterClass.Get() : nullptr;
    const auto* Player = Class ? Cast<ABCWardrobePlayer>(Class->GetDefaultObject()) : nullptr;
    const UBCWardrobeSet* Set = Player ? Player->Wardrobe.Get() : nullptr;
    if (!Set || !Set->Body || Body->GetSkeletalMeshAsset() != Set->Body)
    {
        // 从分区角色切到普通角色时清理本模块创建的外观和显隐状态。
        bool bHadParts = false;
        for (USkeletalMeshComponent* Part : Parts)
            if (Part) { Part->DestroyComponent(); bHadParts = true; }
        if (bHadParts && Body->GetSkeletalMeshAsset())
            for (int32 LOD = 0; LOD < Body->GetNumLODs(); ++LOD) Body->ShowAllMaterialSections(LOD);
        return;
    }
    TArray<FGameplayTag> Items;
    if (!Record->bHasGameplayData)
        Items = Set->InitialOutfit;
    else
    {
        // 读取正式保存的装备实例。空槽必须保持空，不能用初始装备回填。
        TArray<FLxItemSlotSaveRecord> Ignored, Equipped;
        if (Record->ResolveEquipmentInstances(Ignored, Equipped))
            for (const auto& Slot : Equipped) if (Slot.Item.ItemIDTag.IsValid()) Items.Add(Slot.Item.ItemIDTag);
    }
    for (int32 I = 0; I < Parts.Num(); ++I)
    {
        if (Parts[I]) continue;
        auto* Part = NewObject<USkeletalMeshComponent>(Preview, NAME_None, RF_Transient);
        Part->ComponentTags = { Group, FName(*FString::FromInt(I)) };
        Part->SetupAttachment(Body);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Parts[I] = Part;
    }
    BCWardrobeDisplay::Apply(Body, Set, Items, Parts);
    if (Set->Idle)
    {
        auto* Instance = Body->GetSingleNodeInstance();
        if (!Instance || Instance->GetCurrentAsset() != Set->Idle)
            Body->PlayAnimation(Set->Idle, true);
    }
}
