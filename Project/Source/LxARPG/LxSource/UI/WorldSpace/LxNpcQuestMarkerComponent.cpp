#include "LxNpcQuestMarkerComponent.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxQuestInteractionComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

ULxNpcQuestMarkerComponent::ULxNpcQuestMarkerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	SetWidgetSpace(EWidgetSpace::World);
	SetBlendMode(EWidgetBlendMode::Masked);
	SetDrawSize(FVector2D(128.00, 128.00));
	SetPivot(FVector2D(0.50, 1.00));
	SetManuallyRedraw(true);
	SetVisibility(false);
	SetAbsolute(false, true, true);
	// 绘制区域为 0.64 米见方，在组件边界换算为引擎厘米。
	SetRelativeScale3D(FVector(0.64 * 100.00 / 128.00));
}

void ULxNpcQuestMarkerComponent::SetPresentationSource(ULxInteractableComponent* Source, UWidgetComponent* Nameplate)
{
	InteractionSource = Source;
	NameWidget = Nameplate;
}

void ULxNpcQuestMarkerComponent::BeginPlay()
{
	Super::BeginPlay();
	SetSlateWidget(SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		[
			SAssignNew(Glyph, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 104))
			.ShadowOffset(FVector2D(2.00, 2.00))
			.ShadowColorAndOpacity(FLinearColor::Black)
		]);
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	LocalPlayerSystem = ULxLocalPlayerSubsystem::GetFromLocalPlayer(
		GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr);
	if (ULxLocalPlayerSubsystem* System = LocalPlayerSystem.Get())
	{
		System->GetQuestSyncModule().OnUpdated.AddUObject(this, &ThisClass::RefreshHint);
	}
	RefreshHint();
}

void ULxNpcQuestMarkerComponent::EndPlay(EEndPlayReason::Type Reason)
{
	if (ULxLocalPlayerSubsystem* System = LocalPlayerSystem.Get())
	{
		System->GetQuestSyncModule().OnUpdated.RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void ULxNpcQuestMarkerComponent::RefreshHint()
{
	ELxQuestHint Hint = ELxQuestHint::None;
	ULxLocalPlayerSubsystem* System = LocalPlayerSystem.Get();
	const ULxInteractableComponent* Source = InteractionSource.Get();
	if (System && Source)
	{
		const FLxLocalQuestSyncModule& Sync = System->GetQuestSyncModule();
		const auto* Data = Sync.GetSource();
		const auto* Player = Data ? Cast<ALxPlayerCharacter>(Data->GetOwner()) : nullptr;
		if (Player && Player->GetWorld() == GetWorld())
		{
			ULxPlayerInteractionModule* PlayerInteraction = ULxCharacterDataTransactionComponent::InteractionContext(Player);
			for (const ULxInteractionActionComponentBase* Feature : Source->GetInteractionFeatures())
			{
				const auto* Quest = Cast<ULxQuestInteractionComponent>(Feature);
				if (!Quest) continue;
				const FLxQuestInteractionConfig Config = Quest->GetQuestInteractionConfig();
				const ELxQuestHint Candidate = Sync.GetHint(Config.QuestSeriesId, Config.QuestId);
				if (Candidate <= Hint) continue;

				// 连同父节点检查入口条件，只提示玩家实际能抵达的任务。
				const ULxInteractionNode* Node = Quest->GetOwnerInteractionNode();
				while (Node && Node->IsNodeInteractable(PlayerInteraction))
				{
					Node = Node->GetParentNode();
				}
				if (!Node) Hint = Candidate;
			}
		}
	}

	if (!Glyph || DisplayedHint == Hint) return;
	DisplayedHint = Hint;

	const bool bShowHint = Hint != ELxQuestHint::None;
	if (bShowHint)
	{
		Glyph->SetText(LxQuestHint::GetSymbol(Hint));
		Glyph->SetColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(LxQuestHint::GetColor(Hint))));
	}
	SetVisibility(bShowHint);
	SetComponentTickEnabled(bShowHint);
	if (bShowHint) RequestRenderUpdate();
}

void ULxNpcQuestMarkerComponent::TickComponent(
	float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->IsLocalController()) return;

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	FVector Anchor = GetOwner()->GetActorLocation();
	if (UWidgetComponent* Nameplate = NameWidget.Get())
	{
		Anchor = Nameplate->GetComponentLocation();
		const double LabelTop = Nameplate->GetCurrentDrawSize().Y * Nameplate->GetPivot().Y
			* FMath::Abs(Nameplate->GetComponentScale().Z);
		Anchor.Z += LabelTop + 0.08f * 100.00f;
	}
	else if (const auto* Capsule = GetOwner()->FindComponentByClass<UCapsuleComponent>())
	{
		Anchor.Z += Capsule->GetScaledCapsuleHalfHeight() + 0.35f * 100.00f;
	}
	else
	{
		const FBox CollidingBounds = GetOwner()->GetComponentsBoundingBox();
		Anchor.Z = CollidingBounds.IsValid ? CollidingBounds.Max.Z + 0.35f * 100.00f : Anchor.Z + 1.80f * 100.00f;
	}

	const FVector ToView = ViewLocation - Anchor;
	SetWorldLocationAndRotation(Anchor, FRotator(0.00f, ToView.Rotation().Yaw, 0.00f));
}
