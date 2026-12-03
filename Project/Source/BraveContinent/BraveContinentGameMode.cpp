#include "BraveContinentGameMode.h"
#include "Character/BCCharacter.h"
#include "Player/BCPlayerController.h"

ABraveContinentGameMode::ABraveContinentGameMode()
{
	DefaultPawnClass = ABCCharacter::StaticClass();
	PlayerControllerClass = ABCPlayerController::StaticClass();
}
