#include "LxWeaponActor.h"
#include "Components/ArrowComponent.h"
#include "Components/StaticMeshComponent.h"
#include "LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"

ALxWeaponActor::ALxWeaponActor()
{
    PrimaryActorTick.bCanEverTick = false;
    WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("武器模型"));
    SetRootComponent(WeaponMesh);
    WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WeaponMesh->SetGenerateOverlapEvents(false);
    WeaponMesh->SetCanEverAffectNavigation(false);
    ReleasePoint = CreateDefaultSubobject<ULxCharacterAnchorPointComponent>(TEXT("技能释放点"));
    ReleasePoint->SetupAttachment(WeaponMesh);
#if WITH_EDITORONLY_DATA
    if (auto* Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("释放方向")))
    {
        Arrow->SetupAttachment(ReleasePoint);
        Arrow->ArrowColor = FColor::Red;
        Arrow->ArrowSize = 0.45f;
        Arrow->SetHiddenInGame(true);
    }
#endif
}
