#include "LxRuneResource.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NativeGameplayTags.h"
#include "UObject/ConstructorHelpers.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"

/** 采集获得的普通木材。 */
UE_DEFINE_GAMEPLAY_TAG_STATIC(LxWoodMaterial, TEXT("物品.材料.木材"));

ALxRuneResource::ALxRuneResource()
{
    bReplicates = true;
    GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
}

ALxRuneTimber::ALxRuneTimber()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/项目内容/环境/可砍伐树木/模型/白桦树_原形"));
    GetStaticMeshComponent()->SetStaticMesh(Mesh.Object);
    Reward = LxWoodMaterial;
}

ALxRuneVein::ALxRuneVein()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/项目内容/美术资产/单体静态网格体/掉落物/矿石"));
    GetStaticMeshComponent()->SetStaticMesh(Mesh.Object);
    Stock = 6;
}

bool ALxRuneResource::Gather(ALxBaseCharacter* Character, bool bMining, int32 Amount)
{
    if (!HasAuthority() || !Character || bGathering || Stock <= 0 || Amount <= 0 || bMining != IsA<ALxRuneVein>()) return false;
    auto* Bag = Character->GetCharacterBackpackComponent();
    const FGameplayTag Item = Reward.IsValid() ? Reward : FGameplayTag::RequestGameplayTag(TEXT("物品.材料.矿石.赤铁矿"));
    const int32 Count = FMath::Min(Stock, Amount);
    TGuardValue<bool> Lock(bGathering, true);
    if (!Bag || !Bag->AddItemList({FLxItemQuote(Item, Count)})) return false;
    Stock -= Count;
    if (Stock == 0) Destroy();
    return true;
}
