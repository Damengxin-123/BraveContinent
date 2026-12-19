#include "LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementControlComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterMovementManagementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationInvokerComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxAICharacter.h"
#include "LxARPG/LxSource/Systems/NavigationSystem/LxNpcPathSubsystem.h"
#include "LxARPG/LxSource/Systems/SettingSystem/LxGameSettings.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"

#include "LxCharacterIDTags.h"
#include "LxCharacterNameTags.h"

#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "LxARPG/LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterCombatManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataManagementComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterItemManagementComponent.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntry.h"
#include "Net/UnrealNetwork.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetComponent.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"

ALxBaseCharacter::ALxBaseCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	NpcNameplate = CreateDefaultSubobject<UWidgetComponent>(TEXT("公共NPC名称"));
	NpcNameplate->SetupAttachment(GetRootComponent());
	NpcNameplate->SetWidgetSpace(EWidgetSpace::World);
	NpcNameplate->SetBlendMode(EWidgetBlendMode::Transparent);
	NpcNameplate->SetDrawAtDesiredSize(true);
	NpcNameplate->SetPivot(FVector2D(0.50, 0.00));
	NpcNameplate->SetAbsolute(false, true, true);
	// 世界空间名称牌原有的小号比例，避免角色缩放和屏幕空间投影放大字体。
	NpcNameplate->SetRelativeScale3D(FVector(0.375));
	NpcNameplate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NpcNameplate->SetGenerateOverlapEvents(false);
	NpcNameplate->SetCastShadow(false);
	NpcNameplate->SetVisibility(false);
	CreateDefaultSubobject<ULxGameplayAudioComponent>(TEXT("角色音效组件"));
	bReplicates = true;
	SetReplicateMovement(true);
	CharacterIDTag = LxTag_CharacterID_DefaultCharacter;
	CharacterNameIDTag = LxTag_UnitNaming_DefaultNaming;
	DataTransactionComponent = CreateDefaultSubobject<ULxCharacterDataTransactionComponent>(TEXT("角色数据事务接口组件"));
	DataManagementComponent = CreateDefaultSubobject<ULxCharacterDataManagementComponent>(TEXT("角色数据管理组件"));
	CreateDefaultSubobject<ULxCharacterMovementControlComponent>(TEXT("角色移动控制组件"));
	CreateDefaultSubobject<ULxCharacterMovementManagementComponent>(TEXT("角色运动管理组件"));
	CombatManagementComponent = CreateDefaultSubobject<ULxCharacterCombatManagementComponent>(TEXT("角色战斗管理组件"));
	ItemManagementComponent = CreateDefaultSubobject<ULxCharacterItemManagementComponent>(TEXT("角色物品管理组件"));
	m_pSkillReleaseAnchorPoint = CreateDefaultSubobject<ULxCharacterAnchorPointComponent>(TEXT("SkillReleaseAnchorPoint"));
	m_pSkillReleaseAnchorPoint->SetupAttachment(GetRootComponent());
	m_pSkillReleaseAnchorPoint->SetRelativeLocation(FVector(80.f, 0.f, 60.f));
	m_pSkillReleaseAnchorPoint->SetAnchorPointType(ELxCharacterAnchorPointType::SkillRelease);
	m_pAuraEffectAnchorPoint = CreateDefaultSubobject<ULxCharacterAnchorPointComponent>(TEXT("AuraEffectAnchorPoint"));
	m_pAuraEffectAnchorPoint->SetupAttachment(GetRootComponent());
	m_pAuraEffectAnchorPoint->SetAnchorPointType(ELxCharacterAnchorPointType::AuraEffect);
}

ULxCharacterAnchorPointComponent* ALxBaseCharacter::GetSkillReleaseAnchorPoint() const
{
	const auto* Behavior = DataTransactionComponent.Get();
	if (Behavior && Behavior->IsCombatStanceActive())
		if (const auto* Equipment = FindComponentByClass<ULxCharacterDataTransactionComponent>())
			if (auto* Point = Equipment->GetWeaponReleasePoint()) return Point;
	return m_pSkillReleaseAnchorPoint;
}

FTransform ALxBaseCharacter::GetSkillReleaseAnchorTransform() const
{
	// 武器只替换出生位置。准星和目标仍决定发射方向，武器缩放不传给技能。
	FTransform Origin = m_pSkillReleaseAnchorPoint->GetComponentTransform();
	Origin.SetLocation(GetSkillReleaseAnchorPoint()->GetComponentLocation());
	return Origin;
}

FGameplayTag ALxBaseCharacter::GetCharacterIDTag() const
{
	// 原生标签可能晚于角色类默认对象完成注册，因此未配置时在运行期返回已注册的默认角色标签。
	return CharacterIDTag.IsValid() ? CharacterIDTag : LxTag_CharacterID_DefaultCharacter.GetTag();
}

bool ALxBaseCharacter::HasCharacterFeature(ELxCharacterFeature Feature) const
{
	return IsValid(DataTransactionComponent) && DataTransactionComponent->HasFeature(Feature);
}

void ALxBaseCharacter::InitialCharacterInformation()
{
	if (IsInitialized)
	{
		return;
	}

	InitializeCharacterNamingText();
	// 所有新模块的初始化可重复调用，兼容先于 BeginPlay 创建角色档案的场景。
	DataManagementComponent->BaseComponentInitialize();
	ItemManagementComponent->BaseComponentInitialize();
	if (auto* Control = FindComponentByClass<ULxCharacterMovementControlComponent>())
		Control->BaseComponentInitialize();
	if (auto* Movement = FindComponentByClass<ULxCharacterMovementManagementComponent>())
		Movement->BaseComponentInitialize();
	CombatManagementComponent->BaseComponentInitialize();
	ApplyDefaultEntryConfig();
	IsInitialized = true;
}

void ALxBaseCharacter::ApplyDefaultEntryConfig()
{
	if (!HasAuthority() || !DataTransactionComponent || DefaultEntryConfig.IsEmpty()) return;
	FLxEffectPackage Package;
	Package.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
	Package.SourceContext.SourceName = TEXT("CharacterDefault");
	Package.TargetActor = this;
	Package.ApplyPolicy = ELxEffectPackageApplyPolicy::ReplaceSameSource;
	for (const auto& Quote : DefaultEntryConfig)
	{
		auto* Entry = ULxEntryObjectBase::CreateEnterObject(DataTransactionComponent, Quote);
		if (Entry && Entry->GetEntryBase()) Entry->AppendEffectsToPackage(Package, 1.00f);
	}
	Package.DamageEffects.Reset();
	DataTransactionComponent->ApplyEffectPackage(Package);
}

void ALxBaseCharacter::InitializeCharacterNamingText()
{
	CharacterNamingText = SceneNamingOverride;
	if (!CharacterNamingText.IsEmpty()) return;
	if (!CharacterNameIDTag.IsValid())
	{
		CharacterNameIDTag = LxTag_UnitNaming_DefaultNaming;
	}

	if (!CharacterNamingTable)
	{
		return;
	}

	const FString ContextString = TEXT("ALxBaseCharacter::InitializeCharacterNamingText");
	const FLxCharacterNamingRow* NamingRow = CharacterNamingTable->FindRow<FLxCharacterNamingRow>(CharacterNameIDTag.GetTagName(), ContextString, false);
	if (!NamingRow)
	{
		for (const TPair<FName, uint8*>& RowPair : CharacterNamingTable->GetRowMap())
		{
			const FLxCharacterNamingRow* CurrentRow = reinterpret_cast<const FLxCharacterNamingRow*>(RowPair.Value);
			if (CurrentRow && CurrentRow->NamingIDTag == CharacterNameIDTag)
			{
				NamingRow = CurrentRow;
				break;
			}
		}
	}

	if (NamingRow)
	{
		CharacterNamingText = NamingRow->NamingText;
	}
}
void ALxBaseCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALxBaseCharacter, m_nCharacterState);
	DOREPLIFETIME(ALxBaseCharacter, bSceneNpcDormant);
}

bool ALxBaseCharacter::IsInvulnerable() const
{
	const auto* Attributes = DataTransactionComponent.Get();
	return Attributes && Attributes->HasStateTag(LxTag_CharacterState_Combat_Invulnerable);
}

float ALxBaseCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	return IsInvulnerable() ? 0.00f : Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool ALxBaseCharacter::SetCharacterInteractionTree(ULxInteractionTreeAsset* Tree)
{
	if (!HasAuthority()) return false;
	auto* Interaction = FindComponentByClass<ULxInteractableComponent>();
	return Interaction && Interaction->SetInteractionTreeAsset(Tree);
}

void ALxBaseCharacter::SetSceneNpcDormant(bool bDormant)
{
	if (bSceneNpcDormant == bDormant) return;
	bSceneNpcDormant = bDormant;
	if (bDormant) bSceneNpcWasHidden = IsHidden();
	SetActorHiddenInGame(bDormant || bSceneNpcWasHidden);
	ApplySceneNpcDormancy();
	ForceNetUpdate();
}

void ALxBaseCharacter::ApplySceneNpcDormancy()
{
	if (!HasActorBegunPlay() || bSceneNpcDormancyApplied == bSceneNpcDormant) return;
	bSceneNpcDormancyApplied = bSceneNpcDormant;
	if (bSceneNpcDormant)
	{
		bSceneNpcWasTicking = IsActorTickEnabled();
		SetActorTickEnabled(false);
		if (HasAuthority()) GetCharacterMovement()->StopMovementImmediately();
		TInlineComponentArray<UActorComponent*> Components(this);
		for (UActorComponent* Component : Components)
		{
			if (auto* Invoker = Cast<UNavigationInvokerComponent>(Component))
			{
				if (Invoker->IsActive())
				{
					DormantInvokers.Add(Invoker);
					Invoker->Deactivate();
				}
				continue;
			}
			auto* MeshComponent = Cast<USkeletalMeshComponent>(Component);
			if (MeshComponent && !MeshComponent->bPauseAnims)
			{
				DormantAnimations.Add(MeshComponent);
				MeshComponent->bPauseAnims = true;
			}
			if (Component->IsComponentTickEnabled() && (MeshComponent || Component == GetCharacterMovement() ||
				Component->IsA<ULxCharacterMovementControlComponent>() || Component->IsA<ULxCharacterMovementManagementComponent>() || Component == NpcNameplate))
			{
				DormantTicks.Add(Component);
				Component->SetComponentTickEnabled(false);
			}
		}
		return;
	}

	for (const auto& Entry : DormantInvokers)
		if (auto* Invoker = Entry.Get()) Invoker->Activate();
	for (const auto& Entry : DormantAnimations)
		if (auto* MeshComponent = Entry.Get()) MeshComponent->bPauseAnims = false;
	for (const auto& Entry : DormantTicks)
		if (auto* Component = Entry.Get()) Component->SetComponentTickEnabled(true);
	DormantInvokers.Reset();
	DormantAnimations.Reset();
	DormantTicks.Reset();
	SetActorTickEnabled(bSceneNpcWasTicking);
}

void ALxBaseCharacter::SetCharacterState(const ELxCharacterState InState)
{
	if (m_nCharacterState == InState)
	{
		return;
	}

	m_nCharacterState = InState;
	OnCharacterStateChange.Broadcast(m_nCharacterState);

	if (!HasAuthority() && IsLocallyControlled())
	{
		ServerSetCharacterState(InState);
	}
}

const ELxCharacterState ALxBaseCharacter::GetCurrentState()
{
	return m_nCharacterState;
}

void ALxBaseCharacter::ServerSetCharacterState_Implementation(ELxCharacterState InState)
{
	SetCharacterState(InState);
}

void ALxBaseCharacter::ServerSetCharacterRotation_Implementation(FRotator InRotation)
{
	InRotation.Pitch = 0.0f;
	InRotation.Roll = 0.0f;
	SetActorRotation(InRotation);
}

void ALxBaseCharacter::OnRep_CharacterState()
{
	OnCharacterStateChange.Broadcast(m_nCharacterState);
}

void ALxBaseCharacter::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
		SetNetCullDistanceSquared(FMath::Square(GetDefault<ULxGameSettings>()->DedicatedReplicationDistanceMeters * 100.00f));
	InitialCharacterInformation();
	InitializeNpcNameplate();
	ApplySceneNpcDormancy();
	if (HasAuthority())
	{
		if (auto* Npc = Cast<ALxAICharacter>(this); Npc && Npc->UsesNpcBehaviorTree())
			if (auto* Crowd = GetWorld()->GetSubsystem<ULxNpcPathSubsystem>()) Crowd->RegisterNpc(*Npc);
	}
}

void ALxBaseCharacter::InitializeNpcNameplate()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	static const FName NameplateClassName(TEXT("NPC头顶标签_C"));
	TInlineComponentArray<UWidgetComponent*> Widgets(this);
	for (UWidgetComponent* Source : Widgets)
	{
		if (Source == NpcNameplate) continue;
		bool bIsNameplate = Source->ComponentHasTag(TEXT("NPC名牌"));
		for (const UClass* Class = Source->GetWidgetClass(); Class && !bIsNameplate; Class = Class->GetSuperClass())
		{
			bIsNameplate = Class->GetFName() == NameplateClassName;
		}
		if (bIsNameplate) Source->InitWidget();
		UUserWidget* Content = Source->GetUserWidgetObject();
		// 部分岗位标签是复制出来的独立蓝图，保留了原布局的文字和图标名称。
		if (Content && (bIsNameplate || (Content->GetWidgetFromName(TEXT("标签文字"))
			&& Content->GetWidgetFromName(TEXT("标签图标")))))
		{
			// 先隐藏旧渲染组件。旧蓝图仍可引用它设置同一控件的名称、图标和颜色。
			Source->SetVisibility(false);
			Source->SetHiddenInGame(true);
			NpcNameplate->SetWorldLocation(Source->GetComponentLocation());
			NpcNameplate->SetWidget(Content);
			NpcNameplate->SetVisibility(true);
			break;
		}
	}
	// 场景岗位名同时用于蓝图名牌和直接配置在公共组件上的居民名牌。
	if (!SceneNamingOverride.IsEmpty())
	{
		NpcNameplate->InitWidget();
		if (UUserWidget* Content = NpcNameplate->GetUserWidgetObject())
		{
			if (UTextBlock* Label = Cast<UTextBlock>(Content->GetWidgetFromName(TEXT("标签文字"))))
			{
				Label->SetText(SceneNamingOverride);
				NpcNameplate->SetVisibility(true);
			}
		}
	}
}

UWidgetComponent* ALxBaseCharacter::GetNpcNameplate() const
{
	return NpcNameplate && NpcNameplate->IsVisible() ? NpcNameplate.Get() : nullptr;
}

void ALxBaseCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UWidgetComponent* Plate = GetNpcNameplate())
	{
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		if (!Player || !Player->IsLocalController()) return;
		FVector ViewLocation;
		FRotator ViewRotation;
		Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
		const FVector ToView = ViewLocation - Plate->GetComponentLocation();
		const double Yaw = ToView.IsNearlyZero() ? ViewRotation.Yaw + 180.00 : ToView.Rotation().Yaw;
		Plate->SetWorldRotation(FRotator(0.00, Yaw, 0.00));
	}
}
