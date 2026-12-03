#include "LxMigrationServiceActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"

ALxMigrationServiceActor::ALxMigrationServiceActor()
{
    DisplayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("服务台网格"));
    SetRootComponent(DisplayMesh);
    Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("服务说明"));
    Label->SetupAttachment(DisplayMesh);
    Label->SetRelativeLocation(FVector(0.00,0.00,1.20*100.00));
    Label->SetText(FText::FromString(TEXT("测试服务台")));
    Interaction = CreateDefaultSubobject<ULxInteractableComponent>(TEXT("交互组件"));
}
