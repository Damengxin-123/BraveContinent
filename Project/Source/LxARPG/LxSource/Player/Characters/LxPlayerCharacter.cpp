#include "LxPlayerCharacter.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "NavigationInvokerComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxARPG/LxSource/World/AISpawn/LxSceneSpawner.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "LxARPG/LxSource/Model/Companion/Logic/LxCompanionComponent.h"
#include "LxARPG/LxSource/Systems/GameMode/LxARPGGameMode.h"

void ALxPlayerCharacter::FellOutOfWorld(const UDamageType& DamageType)
{
	CompanionComponent->ForceDismount();
	if (auto* Mode = GetWorld()->GetAuthGameMode<ALxARPGGameMode>(); Mode && Mode->RecoverPlayer(this)) return;
	Super::FellOutOfWorld(DamageType);
}

#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionProbeComponent.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerControlComponent.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"

ALxPlayerCharacter::ALxPlayerCharacter()
{
    // 在共享大陆边界内仅生成玩家周边的导航瓦片。
    CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("周边导航"))->SetGenerationRadii(15000.00f, 18000.00f);
	CompanionComponent = CreateDefaultSubobject<ULxCompanionComponent>(TEXT("伙伴组件"));
    InteractionProbe = CreateDefaultSubobject<ULxPlayerInteractionProbeComponent>(TEXT("玩家交互探测组件"));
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
	return InteractionProbe ? InteractionProbe->InteractionModule.Get() : nullptr;
}

void ALxPlayerCharacter::InitialCharacterInformation()
{
	Super::InitialCharacterInformation();
	if (GetCharacterRace() == ELxCharacterRaceType::Fairy) InitializeFairyAppearance();
	else if (GetCharacterRace() == ELxCharacterRaceType::Beastmen_1 || GetCharacterRace() == ELxCharacterRaceType::Beastmen_2)
		InitializeBeastAppearance();
	if (HasAuthority())
	{
		InitializeDefaultGameplayContent();
		if (GetCharacterRace() == ELxCharacterRaceType::Beastmen_1 || GetCharacterRace() == ELxCharacterRaceType::Beastmen_2)
		{
			const bool bHalfBeast = GetCharacterRace() == ELxCharacterRaceType::Beastmen_1;
			if (auto* Jobs = FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				// 正式读档会覆盖初始职业，旧存档不因种族初始化而重复获职。
				Jobs->GrantProfession(FGameplayTag::RequestGameplayTag(
					bHalfBeast ? TEXT("职业.战斗.海岸游侠") : TEXT("职业.战斗.战士.见习战士")), 1, true);
				Jobs->GrantProfession(FGameplayTag::RequestGameplayTag(TEXT("职业.采集.伐木工")), 1, true);
				if (!bHalfBeast) Jobs->GrantProfession(FGameplayTag::RequestGameplayTag(TEXT("职业.采集.矿工")), 1, true);
			}
			if (auto* Skills = FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				if (bHalfBeast)
				{
					Skills->LearnRune(TEXT("ArcaneArrow"));
					Skills->LearnRune(TEXT("FleetFoot"));
					Skills->LearnRune(TEXT("FleetStride"));
					Skills->LearnRune(TEXT("FellTree"));
				}
				else
				{
					Skills->LearnRune(TEXT("DamageI"));
					Skills->LearnRune(TEXT("MineOre"));
				}
			}
		}
		if (GetCharacterRace() == ELxCharacterRaceType::Fairy)
		{
			if (auto* Skills = FindComponentByClass<ULxCharacterDataTransactionComponent>())
			{
				// 亲和符文仍通过已有水晶封装并进入技能栏。
				for (const FName Rune : {FName(TEXT("WindWings")), FName(TEXT("FleetFoot")), FName(TEXT("IceNeedle")),
					FName(TEXT("LightningOrb")), FName(TEXT("ManaSaverI"))})
					Skills->LearnRune(Rune);
			}
		}
	}

	// 旧玩家蓝图没有保存阵营标签时补齐默认市民阵营，确保敌方过滤可以识别怪物角色。
	if (auto* FactionObject = FindComponentByClass<ULxCharacterDataTransactionComponent>())
	{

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

	RefreshControlBindings();
	if (CharacterSaveComponent)
	{
		CharacterSaveComponent->InitializeSaveComponent();
	}
}

float ALxPlayerCharacter::GetWildSenseMultiplier() const
{
	if (GetCharacterRace() != ELxCharacterRaceType::Beastmen_1 || !GetWorld()) return 1.00f;
	if (!AncestrySenseRegion.IsValid())
	{
		for (TActorIterator<ALxSceneSpawner> It(GetWorld()); It; ++It)
		{
			if ((*It)->GetCityVolumes().IsEmpty()) continue;
			AncestrySenseRegion = *It;
			break;
		}
	}
	const auto* Region = AncestrySenseRegion.Get();
	return Region && !Region->IsInsideCity(GetActorLocation()) ? 1.06f : 1.00f;
}

bool ALxPlayerCharacter::IsBelowHalfHealth() const
{
	const auto* Data = FindComponentByClass<ULxCharacterDataTransactionComponent>();
	FLxResourceAttributeData Health;
	return Data && Data->GetResourceAttribute(LxTag_Attribute_Resource_Health, Health)
		&& Health.Value > 0.00f && Health.Value < Health.ValueLimit * 0.50f;
}

void ALxPlayerCharacter::RecordAncestryHit(FGameplayTag SkillID)
{
	if (!HasAuthority() || !GetWorld()) return;
	const auto Race = GetCharacterRace();
	float ChargePercent = 0.00f;
	if (Race == ELxCharacterRaceType::Beastmen_1)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastAncestryHitTime > 4.00) ConsecutiveAncestryHits = 0;
		LastAncestryHitTime = Now;
		if (++ConsecutiveAncestryHits < 3) return;
		ConsecutiveAncestryHits = 0;
		ChargePercent = 10.00f;
	}
	else if (Race == ELxCharacterRaceType::Beastmen_2
		&& (SkillID.GetTagName() == TEXT("物品.技能.碎岩重击") || SkillID.GetTagName() == TEXT("物品.技能.旋风斩")))
	{
		ChargePercent = 12.00f;
	}
	if (ChargePercent <= 0.00f) return;
	if (auto* Cache = FindComponentByClass<ULxCharacterDataTransactionComponent>())
	{
		FLxEffectPackage Package;
		Package.SourceContext.SourceActor = this;
		Package.SourceContext.SourceObject = this;
		Package.SourceContext.SourceName = TEXT("兽裔种族充能");
		Package.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
		auto& Effect = Package.AttributeModifierEffects.AddDefaulted_GetRef();
		Effect.AttributeIDTag = LxTag_Attribute_Resource_Mana;
		Effect.ModifierTarget = ELxAttributeModifierTarget::ToOutputPerSecond;
		Effect.ModifierOperation = ELxAttributeModifierOperation::AddTotalPercent;
		Effect.ModifierValue = ChargePercent;
		Cache->ApplyOrUpdateCachedEffectPackage(TEXT("兽裔种族充能"), Package);
		GetWorldTimerManager().SetTimer(AncestryChargeTimer, this, &ThisClass::ClearAncestryCharge, 4.00f, false);
	}
}

void ALxPlayerCharacter::ClearAncestryCharge()
{
	if (auto* Cache = FindComponentByClass<ULxCharacterDataTransactionComponent>()) Cache->RemoveCachedEffectPackage(TEXT("兽裔种族充能"));
}

void ALxPlayerCharacter::InitializeBeastAppearance()
{
	if (GetCharacterRace() == ELxCharacterRaceType::Beastmen_2) SetActorScale3D(FVector(1.12));
	if (GetNetMode() == NM_DedicatedServer || !GetMesh()) return;
	const auto AttachFeature = [this](UStaticMesh* FeatureMesh, const TCHAR* Name, FName Socket, FVector OffsetMeters)
	{
		if (!FeatureMesh || FindObjectFast<UStaticMeshComponent>(this, FName(Name))) return;
		auto* Feature = NewObject<UStaticMeshComponent>(this, Name);
		Feature->SetStaticMesh(FeatureMesh);
		Feature->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Feature->SetCanEverAffectNavigation(false);
		AddInstanceComponent(Feature);
		Feature->RegisterComponent();
		const FVector Origin = GetMesh()->DoesSocketExist(Socket) ? GetMesh()->GetSocketLocation(Socket) : GetActorLocation();
		Feature->SetWorldTransform(FTransform(GetActorRotation() + FRotator(0.00, 90.00, 0.00),
			Origin + GetActorTransform().TransformVector(OffsetMeters * 100.00), GetActorScale3D()));
		Feature->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform, Socket);
	};
	AttachFeature(BeastHeadMesh, TEXT("兽裔头部"), TEXT("head"), FVector(0.00, 0.00, 0.04));
	AttachFeature(BeastTailMesh, TEXT("兽尾"), TEXT("pelvis"), FVector(-0.11, 0.00, -0.02));
}

void ALxPlayerCharacter::InitializeFairyAppearance()
{
	if (FairyLeftWing || FairyRightWing) return;
	SetActorScale3D(FVector(0.78));
	const auto AttachWing = [this](UStaticMesh* WingMesh, const TCHAR* Name) -> UStaticMeshComponent*
	{
		if (!WingMesh) return nullptr;
		auto* Wing = NewObject<UStaticMeshComponent>(this, Name);
		Wing->SetStaticMesh(WingMesh);
		Wing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wing->SetCanEverAffectNavigation(false);
		Wing->SetupAttachment(GetRootComponent());
		Wing->SetRelativeLocation(FVector(-0.23, 0.00, 0.26) * 100.00);
		Wing->SetRelativeRotation(FRotator(0.00, 90.00, 0.00));
		AddInstanceComponent(Wing);
		Wing->RegisterComponent();
		return Wing;
	};
	FairyLeftWing = AttachWing(FairyLeftWingMesh, TEXT("妖精左翼"));
	FairyRightWing = AttachWing(FairyRightWingMesh, TEXT("妖精右翼"));
}

void ALxPlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!FairyLeftWing || !FairyRightWing || GetNetMode() == NM_DedicatedServer) return;
	const bool bFlying = GetCharacterMovement() && GetCharacterMovement()->IsFlying();
	const double Amplitude = bFlying ? 30.00 : 4.00;
	const double Frequency = bFlying ? 4.00 : 0.75;
	const double Flap = Amplitude * FMath::Sin(GetWorld()->GetTimeSeconds() * Frequency * 2.00 * PI);
	FairyLeftWing->SetRelativeRotation(FRotator(0.00, 90.00 - Flap, 0.00));
	FairyRightWing->SetRelativeRotation(FRotator(0.00, 90.00 + Flap, 0.00));
}

void ALxPlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed) InteractionProbe->StopRest();
	if (CharacterSaveComponent)
	{
		CharacterSaveComponent->CacheSaveData();
		CharacterSaveComponent->DetachFromSaveManager();
	}
	Super::EndPlay(EndPlayReason);
}

void ALxPlayerCharacter::UnPossessed()
{
	if (auto* Movement = FindComponentByClass<ULxCharacterMovementControlComponent>())
		Movement->MoveInputModule->ShutdownModule();
	if (auto* Combat = FindComponentByClass<ULxCharacterCombatManagementComponent>())
		Combat->AimModule->ShutdownModule();
	InteractionProbe->InteractionModule->ShutdownModule();
	CompanionComponent->ForceDismount();
	CompanionComponent->ClearParty();
	InteractionProbe->StopRest();
	if (auto* Data = FindComponentByClass<ULxCharacterDataTransactionComponent>()) Data->ReleasePlayerInput();
	Super::UnPossessed();
}

void ALxPlayerCharacter::ServerSetCharacterRotation_Implementation(FRotator InRotation)
{
	if (!InteractionProbe->IsResting() && !CompanionComponent->IsDriving())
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

ULxManagedManufacturingModule* ALxPlayerCharacter::GetItemManufacturingComponent() const
{
	const auto* Items = FindComponentByClass<ULxCharacterItemManagementComponent>();
	return Items ? Items->Manufacturing.Get() : nullptr;
}

void ALxPlayerCharacter::RefreshControlBindings()
{
	if (m_pPlayerControlComponent)
	{
		if (auto* Movement = FindComponentByClass<ULxCharacterMovementControlComponent>())
			Movement->MoveInputModule->InitializeModule(m_pPlayerControlComponent);
		if (auto* Combat = FindComponentByClass<ULxCharacterCombatManagementComponent>())
		{
			Combat->AimModule->InitializeModule(m_pPlayerControlComponent);
			if (IsLocallyControlled()) Combat->SetComponentTickEnabled(true);
		}
		InteractionProbe->InteractionModule->InitializeModule(m_pPlayerControlComponent);
		if (IsLocallyControlled())
			if (auto* Data = FindComponentByClass<ULxCharacterDataTransactionComponent>()) Data->BindPlayerInput(m_pPlayerControlComponent);
	}
}

void ALxPlayerCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	RefreshControlBindings();
}

void ALxPlayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	RefreshControlBindings();
}
