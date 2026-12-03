#include "Player/BCPlayerController.h"
#include "Character/BCCharacter.h"
#include "Character/BCLocomotionComponent.h"
#include "CharacterSystem/BCCharacterContentComponent.h"
#include "CharacterSystem/BCCharacterAttackComponent.h"
#include "CharacterSystem/BCCharacterInteractionComponent.h"
#include "CharacterSystem/BCGameplayDefinitions.h"
#include "UI/BCPlayerUISubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CoreDelegates.h"

ABCPlayerController::ABCPlayerController()
{
	bShowMouseCursor = false;
	InputYawScale_DEPRECATED = 1.00f;
	InputPitchScale_DEPRECATED = 1.00f;
}

UInputAction* ABCPlayerController::CreateAction(FName Name, EInputActionValueType ValueType)
{
	UInputAction* Action = NewObject<UInputAction>(this, Name);
	Action->ValueType = ValueType;
	Action->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	Actions.Add(Action);
	return Action;
}

void ABCPlayerController::MapAxis(UInputAction* Action, FKey Key, bool bYAxis, bool bNegative)
{
	FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(Action, Key);
	if (bNegative) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
	if (bYAxis)
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(MappingContext);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}
}

void ABCPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!ensureMsgf(Input, TEXT("基础框架需要 EnhancedInputComponent。"))) return;
	if (MappingContext) return;
	MappingContext = NewObject<UInputMappingContext>(this, TEXT("AdventureInput"));
	UInputAction* MoveAction = CreateAction(TEXT("Move"), EInputActionValueType::Axis2D);
	MapAxis(MoveAction, EKeys::W, true, false);
	MapAxis(MoveAction, EKeys::S, true, true);
	MapAxis(MoveAction, EKeys::D, false, false);
	MapAxis(MoveAction, EKeys::A, false, true);
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABCPlayerController::Move);
	Input->BindAction(MoveAction, ETriggerEvent::Completed, this, &ABCPlayerController::Move);
	Input->BindAction(MoveAction, ETriggerEvent::Canceled, this, &ABCPlayerController::Move);
	UInputAction* LookAction = CreateAction(TEXT("Look"), EInputActionValueType::Axis2D);
	MapAxis(LookAction, EKeys::MouseX, false, false);
	MapAxis(LookAction, EKeys::MouseY, true, true);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABCPlayerController::Look);
	UInputAction* JumpAction = CreateAction(TEXT("Jump"), EInputActionValueType::Boolean);
	MappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ABCPlayerController::JumpStarted);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ABCPlayerController::JumpReleased);
	Input->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ABCPlayerController::JumpReleased);
	UInputAction* SprintAction = CreateAction(TEXT("Sprint"), EInputActionValueType::Boolean);
	MappingContext->MapKey(SprintAction, EKeys::LeftShift);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ABCPlayerController::SprintStarted);
	Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABCPlayerController::SprintReleased);
	Input->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ABCPlayerController::SprintReleased);
	UInputAction* WalkAction = CreateAction(TEXT("Walk"), EInputActionValueType::Boolean);
	MappingContext->MapKey(WalkAction, EKeys::C);
	Input->BindAction(WalkAction, ETriggerEvent::Started, this, &ABCPlayerController::WalkToggled);
	UInputAction* PanelAction = CreateAction(TEXT("Panel"), EInputActionValueType::Boolean);
	MappingContext->MapKey(PanelAction, EKeys::Tab);
	Input->BindAction(PanelAction, ETriggerEvent::Started, this, &ABCPlayerController::ToggleDataPanel);
	UInputAction* ZoomAction = CreateAction(TEXT("Zoom"), EInputActionValueType::Axis1D);
	MappingContext->MapKey(ZoomAction, EKeys::MouseWheelAxis);
	Input->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ABCPlayerController::Zoom);
	UInputAction* ResetAction = CreateAction(TEXT("Reset"), EInputActionValueType::Boolean);
	MappingContext->MapKey(ResetAction, EKeys::R);
	Input->BindAction(ResetAction, ETriggerEvent::Started, this, &ABCPlayerController::ResetCharacter);
	UInputAction* AttackAction = CreateAction(TEXT("PrimaryAttack"), EInputActionValueType::Boolean);
	MappingContext->MapKey(AttackAction, EKeys::LeftMouseButton);
	Input->BindAction(AttackAction, ETriggerEvent::Started, this, &ABCPlayerController::PrimaryAttack);
	UInputAction* FirstSkillAction = CreateAction(TEXT("FirstSkill"), EInputActionValueType::Boolean);
	MappingContext->MapKey(FirstSkillAction, EKeys::One);
	Input->BindAction(FirstSkillAction, ETriggerEvent::Started, this, &ABCPlayerController::FirstSkill);
	UInputAction* SecondSkillAction = CreateAction(TEXT("SecondSkill"), EInputActionValueType::Boolean);
	MappingContext->MapKey(SecondSkillAction, EKeys::Two);
	Input->BindAction(SecondSkillAction, ETriggerEvent::Started, this, &ABCPlayerController::SecondSkill);
	UInputAction* ThirdSkillAction = CreateAction(TEXT("ThirdSkill"), EInputActionValueType::Boolean);
	MappingContext->MapKey(ThirdSkillAction, EKeys::Three);
	Input->BindAction(ThirdSkillAction, ETriggerEvent::Started, this, &ABCPlayerController::ThirdSkill);
	UInputAction* InteractionAction = CreateAction(TEXT("Interact"), EInputActionValueType::Boolean);
	MappingContext->MapKey(InteractionAction, EKeys::E);
	Input->BindAction(InteractionAction, ETriggerEvent::Started, this, &ABCPlayerController::Interact);
	UInputAction* EquipmentAction = CreateAction(TEXT("Equipment"), EInputActionValueType::Boolean);
	MappingContext->MapKey(EquipmentAction, EKeys::F);
	Input->BindAction(EquipmentAction, ETriggerEvent::Started, this, &ABCPlayerController::ToggleEquipment);
	UInputAction* ConsumableAction = CreateAction(TEXT("Consumable"), EInputActionValueType::Boolean);
	MappingContext->MapKey(ConsumableAction, EKeys::Q);
	Input->BindAction(ConsumableAction, ETriggerEvent::Started, this, &ABCPlayerController::UseConsumable);
	InstallInputContext();
}

void ABCPlayerController::InstallInputContext()
{
	if (!GetLocalPlayer() || !MappingContext) return;
	if (UEnhancedInputLocalPlayerSubsystem* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
	{
		if (!Input->HasMappingContext(MappingContext)) Input->AddMappingContext(MappingContext, 0);
	}
}

void ABCPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	InstallInputContext();
	RefreshPlayerUI();
	SetInputMode(FInputModeGameOnly());
	SetControlRotation(FRotator(-15.00f, 0.00f, 0.00f));
	if (PlayerCameraManager) { PlayerCameraManager->ViewPitchMin = -65.00f; PlayerCameraManager->ViewPitchMax = 35.00f; }
	DeactivateHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this, &ABCPlayerController::HandleApplicationDeactivated);
}

void ABCPlayerController::SetPawn(APawn* InPawn)
{
	if (ABCCharacter* Previous = GetAdventureCharacter())
	{
		Previous->GetLocomotion()->ReleaseInput();
		Previous->GetAttack()->CancelCast();
		Previous->GetInteraction()->CancelInteraction();
	}
	Super::SetPawn(InPawn);
	if (HasActorBegunPlay()) RefreshPlayerUI();
}

ABCCharacter* ABCPlayerController::GetAdventureCharacter() const
{
	return Cast<ABCCharacter>(GetPawn());
}

void ABCPlayerController::RefreshPlayerUI()
{
	if (GetLocalPlayer())
	{
		UBCPlayerUISubsystem* UI = GetLocalPlayer()->GetSubsystem<UBCPlayerUISubsystem>();
		UI->AttachPlayer(this, GetAdventureCharacter());
		UI->SetDetailsVisible(bDataPanelOpen);
	}
}

void ABCPlayerController::ReleaseHeldInput()
{
	if (ABCCharacter* ControlledCharacter = GetAdventureCharacter())
	{
		ControlledCharacter->GetLocomotion()->ReleaseInput();
		ControlledCharacter->GetAttack()->CancelCast();
		ControlledCharacter->GetInteraction()->CancelInteraction();
		ControlledCharacter->GetCharacterMovement()->StopMovementImmediately();
	}
	if (PlayerInput) PlayerInput->FlushPressedKeys();
}

void ABCPlayerController::HandleApplicationDeactivated()
{
	ReleaseHeldInput();
}

void ABCPlayerController::ToggleDataPanel()
{
	SetDataPanelOpen(!bDataPanelOpen);
}

void ABCPlayerController::SetDataPanelOpen(bool bOpen)
{
	if (bDataPanelOpen == bOpen) return;
	bDataPanelOpen = bOpen;
	if (bOpen) ReleaseHeldInput();
	else
	{
		// 关闭面板只释放控制输入，允许刚从 UI 发起的技能继续完成准备阶段。
		if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->ReleaseInput();
		if (PlayerInput) PlayerInput->FlushPressedKeys();
	}
	bShowMouseCursor = bDataPanelOpen;
	RefreshPlayerUI();
	if (bDataPanelOpen)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		if (GetLocalPlayer()) GetLocalPlayer()->GetSubsystem<UBCPlayerUISubsystem>()->FocusCharacterPanel();
	}
	else SetInputMode(FInputModeGameOnly());
}

void ABCPlayerController::Move(const FInputActionValue& Value)
{
	if (ABCCharacter* ControlledCharacter = GetAdventureCharacter())
		ControlledCharacter->GetLocomotion()->SetMoveInput(bDataPanelOpen ? FVector2D::ZeroVector : Value.Get<FVector2D>());
}

void ABCPlayerController::Look(const FInputActionValue& Value)
{
	if (bDataPanelOpen) return;
	if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->HandleLookInput(Value.Get<FVector2D>());
}

void ABCPlayerController::JumpStarted()
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->HandleJump(true);
}

void ABCPlayerController::JumpReleased()
{
	if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->HandleJump(false);
}

void ABCPlayerController::SprintStarted()
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->SetSprintRequested(true);
}

void ABCPlayerController::SprintReleased()
{
	if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->SetSprintRequested(false);
}

void ABCPlayerController::WalkToggled()
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetLocomotion()->ToggleWalking();
}

void ABCPlayerController::Zoom(const FInputActionValue& Value)
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->ZoomCamera(Value.Get<float>());
}

void ABCPlayerController::ResetCharacter()
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter())
	{
		ReleaseHeldInput();
		ControlledCharacter->ReturnToStart();
	}
}

void ABCPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(DeactivateHandle);
	ReleaseHeldInput();
	if (GetLocalPlayer())
	{
		GetLocalPlayer()->GetSubsystem<UBCPlayerUISubsystem>()->ReleasePlayer();
		if (UEnhancedInputLocalPlayerSubsystem* Input = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			Input->RemoveMappingContext(MappingContext);
	}
	Super::EndPlay(EndPlayReason);
}

void ABCPlayerController::UseSkillSlot(int32 Index)
{
	ABCCharacter* ControlledCharacter = GetAdventureCharacter();
	if (bDataPanelOpen || !ControlledCharacter) return;
	const TArray<UBCSkillDefinition*> Skills = ControlledCharacter->GetContent()->GetSkills();
	if (!Skills.IsValidIndex(Index)) return;
	ControlledCharacter->GetAttack()->TryStartSkill(Skills[Index], ControlledCharacter->GetAttack()->FindTarget(Skills[Index]));
}

void ABCPlayerController::PrimaryAttack() { UseSkillSlot(0); }
void ABCPlayerController::FirstSkill() { UseSkillSlot(1); }
void ABCPlayerController::SecondSkill() { UseSkillSlot(2); }
void ABCPlayerController::ThirdSkill() { UseSkillSlot(3); }

void ABCPlayerController::Interact()
{
	if (!bDataPanelOpen) if (ABCCharacter* ControlledCharacter = GetAdventureCharacter()) ControlledCharacter->GetInteraction()->InteractNearest();
}

void ABCPlayerController::ToggleEquipment()
{
	ABCCharacter* ControlledCharacter = GetAdventureCharacter();
	if (bDataPanelOpen || !ControlledCharacter || !ControlledCharacter->GetContent()->IsAlive()) return;
	UBCCharacterContentComponent* Content = ControlledCharacter->GetContent();
	if (Content->GetEquippedInstance(EBCEquipmentSlot::MainHand).IsValid()) { Content->Unequip(EBCEquipmentSlot::MainHand); return; }
	for (const FBCItemStack& Item : Content->GetItems())
		if (Item.Definition && Item.Definition->EquipmentSlot == EBCEquipmentSlot::MainHand && Item.EquippedSlot == EBCEquipmentSlot::None)
		{ Content->EquipItem(Item.InstanceId); return; }
}

void ABCPlayerController::UseConsumable()
{
	ABCCharacter* ControlledCharacter = GetAdventureCharacter();
	if (bDataPanelOpen || !ControlledCharacter || !ControlledCharacter->GetContent()->IsAlive()) return;
	for (const FBCItemStack& Item : ControlledCharacter->GetContent()->GetItems())
		if (Item.Definition && !Item.Definition->UseEntries.IsEmpty()) { ControlledCharacter->GetContent()->UseItem(Item.InstanceId); return; }
}
