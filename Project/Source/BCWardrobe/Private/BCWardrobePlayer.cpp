#include "BCWardrobePlayer.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxManagedAppearanceModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "BCWardrobeDisplay.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "LxARPG/LxSource/Model/Item/DataType/ItemBase/LxItemBase.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, BCWardrobe)

ABCWardrobePlayer::ABCWardrobePlayer()
{
    // 人物尺寸以米设置，换算到胶囊与骨骼网格使用的厘米。
    constexpr float HalfHeightM = 0.88f;
    GetCapsuleComponent()->InitCapsuleSize(0.33f * 100.00f, HalfHeightM * 100.00f);
    GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -HalfHeightM * 100.00f), FRotator(0, -90, 0));
    const TCHAR* Names[] = { TEXT("头饰"), TEXT("上衣"), TEXT("下装"), TEXT("鞋袜"), TEXT("腰饰"), TEXT("背饰"), TEXT("手套") };
    static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EBCGarmentSlot::Count));
    for (const TCHAR* Name : Names)
    {
        USkeletalMeshComponent* Part = CreateDefaultSubobject<USkeletalMeshComponent>(FName(Name));
        Part->SetupAttachment(GetMesh());
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetVisibility(false);
        Parts.Add(Part);
    }
}

void ABCWardrobePlayer::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (Wardrobe && Wardrobe->Body)
    {
        if (GetMesh()->GetSkeletalMeshAsset() != Wardrobe->Body)
            GetMesh()->SetSkeletalMesh(Wardrobe->Body);
        if (!bEquipmentReady && Wardrobe->Idle && !GetMesh()->GetAnimClass())
            GetMesh()->OverrideAnimationData(Wardrobe->Idle, true, true);
    }
    RefreshWardrobe();
}

void ABCWardrobePlayer::InitializeDefaultGameplayContent()
{
    Super::InitializeDefaultGameplayContent();
    ULxCharacterDataTransactionComponent* Equipment = FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!HasAuthority() || !Wardrobe || !Equipment || bStartedOutfit) return;
    bStartedOutfit = true;
    // 复用原有装备事务。新档穿上初始衣装，有存档时由该档整批替换，包括空槽。
    for (const FGameplayTag& Id : Wardrobe->InitialOutfit)
    {
        if (!Id.IsValid()) continue;
        ULxItemBase* Item = ULxItemBase::CreateItemObject(Equipment, FLxItemQuote(Id, 1));
        if (!Item) continue;
        TArray<ULxItemSlotData*> EquipmentSlots;
        Equipment->GetAllEquipment(EquipmentSlots);
        for (ULxItemSlotData* Slot : EquipmentSlots)
        {
            if (Slot && !Slot->GetItem() && Slot->AcceptsItemType(Item) && Equipment->SetEquipmentItem(Slot, Item))
                break;
        }
    }
}

namespace
{
    /** 将资源模块中的衣装定义转换为战斗外观使用的数据。 */
    TArray<FLxOutfitPiece> MakeOutfitPieces(const UBCWardrobeSet* Wardrobe)
    {
        TArray<FLxOutfitPiece> Pieces;
        if (Wardrobe)
            for (const auto& It : Wardrobe->Garments)
                Pieces.Add(FLxOutfitPiece{It.Item, static_cast<int32>(It.Slot), It.Mesh.Get(), It.Covers});
        return Pieces;
    }
}

void ABCWardrobePlayer::InitialCharacterInformation()
{
    Super::InitialCharacterInformation();
    bEquipmentReady = true;
    RefreshWardrobe();
}

void ABCWardrobePlayer::RefreshWardrobe()
{
    if (bEquipmentReady)
    {
        if (auto* Data = FindComponentByClass<ULxCharacterDataTransactionComponent>())
            Data->ConfigureOutfit(MakeOutfitPieces(Wardrobe), Parts, Wardrobe ? Wardrobe->Idle.Get() : nullptr, Wardrobe ? Wardrobe->Walk.Get() : nullptr);
        return;
    }
    PreviewOutfit(Wardrobe ? Wardrobe->InitialOutfit : TArray<FGameplayTag>());
}

void ABCWardrobePlayer::PreviewOutfit(const TArray<FGameplayTag>& Items)
{
    BCWardrobeDisplay::Apply(GetMesh(), Wardrobe, Items, Parts);
}

void BCWardrobeDisplay::Apply(USkeletalMeshComponent* Body, const UBCWardrobeSet* Wardrobe,
    const TArray<FGameplayTag>& Items, TArray<TObjectPtr<USkeletalMeshComponent>>& Parts)
{
    ULxManagedAppearanceModule::ApplyOutfit(Body, MakeOutfitPieces(Wardrobe), Items, Parts);
}

bool ABCWardrobePlayer::IsBodyRegionVisible(FName Region) const
{
    USkeletalMeshComponent* Body = GetMesh();
    const int32 Id = Body ? Body->GetMaterialIndex(Region) : INDEX_NONE;
    return Id != INDEX_NONE && Body->IsMaterialSectionShown(Id, 0);
}

USkeletalMesh* ABCWardrobePlayer::GetGarmentMesh(EBCGarmentSlot Slot) const
{
    const int32 Id = static_cast<int32>(Slot);
    return Parts.IsValidIndex(Id) && Parts[Id] ? Parts[Id]->GetSkeletalMeshAsset() : nullptr;
}

void ABCWardrobePlayer::EndPlay(const EEndPlayReason::Type Reason)
{
    bEquipmentReady = false;
    Super::EndPlay(Reason);
}
