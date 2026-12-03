#include "LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxRestComponent.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"

void ALxPlayerCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	CompanionComponent->ForceDismount();
	if (auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>(); Mode && Mode->RecoverPlayer(this)) return;
	Super::FellOutOfWorld(DamageType);
}

#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "Kismet/GameplayStatics.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterFactionAttributeObject.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"

ALxPlayerCharacter::ALxPlayerCharacter()
{
	CompanionComponent = CreateDefaultSubobject<ULxCompanionComponent>(TEXT("伙伴组件"));
	RestComponent = CreateDefaultSubobject<ULxRestComponent>(TEXT("RestComponent"));
    InteractionProbe = CreateDefaultSubobject<ULxPlayerInteractionProbeComponent>(TEXT("玩家交互探测组件"));
	ItemManufacturingComponent = CreateDefaultSubobject<ULxItemManufacturingComponent>(TEXT("物品制造组件"));
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	m_pPlayerControlComponent = CreateDefaultSubobject<ULxPlayerControlComponent>(TEXT("玩家操控组件"));
	CharacterSaveComponent = CreateDefaultSubobject<ULxCharacterSaveComponent>(TEXT("玩家存档组件"));

	m_pCameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("相机弹簧臂"));
	m_pCameraBoom->SetupAttachment(RootComponent);
	m_pCameraBoom->TargetArmLength = 360.f;
	m_pCameraBoom->bUsePawnControlRotation = true;
	m_pCameraBoom->bInheritPitch = true;
	m_pCameraBoom->bInheritYaw = true;
	m_pCameraBoom->bInheritRoll = true;

	m_pFollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("跟随相机"));
	m_pFollowCamera->SetupAttachment(m_pCameraBoom, USpringArmComponent::SocketName);
	m_pFollowCamera->bUsePawnControlRotation = false;
}

ULxPlayerInteractionModule* ALxPlayerCharacter::GetPlayerInteractionComponent() const
{
	return m_pPlayerControlComponent ? m_pPlayerControlComponent->GetInteractionModule() : nullptr;
}

ULxPlayerAimModule* ALxPlayerCharacter::GetPlayerAimComponent() const
{
	return m_pPlayerControlComponent ? m_pPlayerControlComponent->GetAimModule() : nullptr;
}

void ALxPlayerCharacter::InitialCharacterInformation()
{
	Super::InitialCharacterInformation();
	if (HasAuthority())
	{
		// 新旧两张正式地图的旅人都从村长处登记；恢复角色档时沿用档内任务进度。
		const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
		if (auto* Data = GetCharacterDataTransferComponent();
			Data && (LevelName == TEXT("主关卡") || LevelName == TEXT("勇者大陆地图")))
		{
			Data->AcceptDialogueQuest(FGameplayTag::RequestGameplayTag(TEXT("任务.海岸巡行"), false),
				FGameplayTag::RequestGameplayTag(TEXT("任务.海岸巡行.巡行名册"), false));
		}
		InitializeDefaultGameplayContent();
	}

	// 旧玩家蓝图没有保存阵营标签时补齐默认市民阵营，确保敌方过滤可以识别怪物角色。
	if (m_pCharacterAttributeComponent)
	{
		ULxCharacterFactionAttributeObject* FactionObject =
			m_pCharacterAttributeComponent->GetFactionAttributeObject();
		if (FactionObject && FactionObject->IsFactionConfigurationEmpty())
		{
			FLxCharacterFactionData DefaultPlayerFaction;
			DefaultPlayerFaction.FriendlyTags.AddTag(
				FGameplayTag::RequestGameplayTag(FName(TEXT("阵营.种类.市民"))));
			DefaultPlayerFaction.HostileTags.AddTag(
				FGameplayTag::RequestGameplayTag(FName(TEXT("阵营.种类.怪物"))));
			FactionObject->SetCharacterFactionData(DefaultPlayerFaction);
		}
	}

	if (m_pPlayerControlComponent)
	{
		m_pPlayerControlComponent->BaseComponentInitialize();
	}
	if (CharacterSaveComponent)
	{
		CharacterSaveComponent->InitializeSaveComponent();
	}
}

void ALxPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed) RestComponent->StopRest();
	if (CharacterSaveComponent)
	{
		CharacterSaveComponent->CacheSaveData();
		CharacterSaveComponent->DetachFromSaveManager();
	}
	Super::EndPlay(EndPlayReason);
}

void ALxPlayerCharacter::UnPossessed()
{
	CompanionComponent->ForceDismount();
	CompanionComponent->ClearParty();
	RestComponent->StopRest();
	Super::UnPossessed();
}

void ALxPlayerCharacter::ServerSetCharacterRotation_Implementation(FRotator InRotation)
{
	if (!RestComponent->IsResting() && !CompanionComponent->IsDriving())
		Super::ServerSetCharacterRotation_Implementation(InRotation);
}

void ALxPlayerCharacter::ReceiveInteractableComponent_Implementation(ULxInteractableComponent* InInteractableComponent)
{
	if (ULxPlayerInteractionModule* PlayerInteractionModule = GetPlayerInteractionComponent())
	{
		PlayerInteractionModule->AddInteractableComponent(InInteractableComponent);
	}
}

void ALxPlayerCharacter::RemoveInteractableComponent_Implementation(ULxInteractableComponent* InInteractableComponent)
{
	if (ULxPlayerInteractionModule* PlayerInteractionModule = GetPlayerInteractionComponent())
	{
		PlayerInteractionModule->RemoveInteractableComponent(InInteractableComponent);
	}
}
