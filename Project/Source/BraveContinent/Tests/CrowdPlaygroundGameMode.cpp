#include "Tests/CrowdPlaygroundGameMode.h"

#include "Blueprint/UserWidget.h"
#include "GameFramework/PlayerController.h"

void ACrowdPlaygroundGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
	if (NewPlayer && NewPlayer->IsLocalController() && FrameRateWidgetClass)
	{
		if (UUserWidget* FrameRateWidget = CreateWidget<UUserWidget>(NewPlayer, FrameRateWidgetClass))
		{
			FrameRateWidget->AddToPlayerScreen(50);
		}
	}
}
