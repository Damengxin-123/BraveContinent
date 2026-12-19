#include "LxInteractionEntranceWidget.h"

#include "Components/ListView.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Text/STextBlock.h"
#include "LxSource/World/InteractionObjects/LxGardenBed.h"
#include "LxSource/Model/Interaction/Logic/LxInteractableComponent.h"
#include "Components/SizeBox.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "LxARPG/LxSource/Model/Input/DataType/LxInputActionConfig.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxInteractionNode.h"
#include "LxARPG/LxSource/Model/Interaction/Logic/LxItemTransferInteractionComponent.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxPlayerSettingsSubsystem.h"
#include "LxARPG/LxSource/UI/Option/LxOptionViewData.h"

ULxInteractionEntranceWidget::ULxInteractionEntranceWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	const TSoftObjectPtr<UTexture2D> DialogueIcon(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/交谈.交谈")));
	DefaultInteractionIcons.Add(ELxInteractionActionType::Entrance, DialogueIcon);
	DefaultInteractionIcons.Add(ELxInteractionActionType::Dialogue, DialogueIcon);
	DefaultInteractionIcons.Add(ELxInteractionActionType::TreasureChest,
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/宝箱.宝箱"))));
	DefaultInteractionIcons.Add(ELxInteractionActionType::Warehouse,
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/仓库.仓库"))));
	DefaultInteractionIcons.Add(ELxInteractionActionType::TriggerMechanism,
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/开门.开门"))));
	UnifiedPickupIcon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/交互/拾取.拾取")));
	DefaultInteractionIcons.Add(ELxInteractionActionType::ItemTransfer, UnifiedPickupIcon);
	DefaultInteractionIcons.Add(ELxInteractionActionType::LearnProfession,
		TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/UI图标/功能/职业.职业"))));
}

void ULxInteractionEntranceWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (EntranceListView) EntranceListView->SetScrollbarVisibility(ESlateVisibility::Collapsed);
	BindInputSettings();
	BindPlayerInteractionComponent();
	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->RefreshEntranceOptions();
	}
	UpdateEntranceVisibilityAndInputRegistration();
}

void ULxInteractionEntranceWidget::NativeDestruct()
{
	if (bIsInteractionInputRegistered)
	{
		if (PlayerInteractionComponent && PlayerInteractionComponent->OnConfirmEntrance.IsBoundToObject(this)) PlayerInteractionComponent->OnConfirmEntrance.Unbind();
		bIsInteractionInputRegistered = false;
	}

	UnbindPlayerInteractionComponent();
	UnbindInputSettings();
	InvalidateEntranceOptionCallbacks();
	CachedEntranceOptions.Reset();
	EntranceSnapshot.Reset();
	if (EntranceListView) EntranceListView->ClearListItems();
	CurrentEntranceOptionIndex = INDEX_NONE;
    if (GardenMarker) { GardenMarker->DestroyComponent(); GardenMarker=nullptr; }
	Super::NativeDestruct();
}

bool ULxInteractionEntranceWidget::HandleInputEvent(ELxInputActionID InputID, const FLxInputValue& Value)
{
	if (InputID != InteractionTriggerInputActionID || !Value.m_blValue || !ShouldShowEntrance())
	{
		return false;
	}

	HandleInteractionTriggerKeyPressed();
	return true;
}

void ULxInteractionEntranceWidget::SetPlayerInteractionComponent(ULxPlayerInteractionModule* InPlayerInteractionComponent)
{
	if (PlayerInteractionComponent == InPlayerInteractionComponent)
	{
		return;
	}

	UnbindPlayerInteractionComponent();
	PlayerInteractionComponent = InPlayerInteractionComponent;
	BindInputSettings();
	BindPlayerInteractionComponent();

	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->RefreshEntranceOptions();
	}
	else
	{
		HandleEntranceOptionsUpdated({});
	}
}

FText ULxInteractionEntranceWidget::GetEntranceOptionPromptText(int32 OptionIndex) const
{
	return CachedEntranceOptions.IsValidIndex(OptionIndex) ? CachedEntranceOptions[OptionIndex]->OptionText : FText();
}

void ULxInteractionEntranceWidget::SubmitEntranceOptionIndex(int32 OptionIndex)
{
	if (!ShouldShowEntrance() || !CachedEntranceOptions.IsValidIndex(OptionIndex))
	{
		return;
	}

	CurrentEntranceOptionIndex = OptionIndex;
	PlayerInteractionComponent->SelectEntranceOptionByIndex(CurrentEntranceOptionIndex);
	UpdateEntranceVisibilityAndInputRegistration();
	if (ShouldShowEntrance())
	{
		RefreshEntranceOptionSelection();
	}
}

void ULxInteractionEntranceWidget::SubmitCurrentEntranceOption()
{
	SubmitEntranceOptionIndex(GetCurrentEntranceOptionIndex());
}

void ULxInteractionEntranceWidget::ScrollEntrancePromptTexts(float MouseWheelValue)
{
	if (!ShouldShowEntrance() || !FMath::IsFinite(MouseWheelValue) || FMath::IsNearlyZero(MouseWheelValue))
	{
		return;
	}

	const int32 NewOptionIndex = FMath::Clamp(
		CurrentEntranceOptionIndex + (MouseWheelValue < 0.0f ? 1 : -1), 0, CachedEntranceOptions.Num() - 1);
	if (NewOptionIndex == CurrentEntranceOptionIndex)
	{
		return;
	}

	CurrentEntranceOptionIndex = NewOptionIndex;
	RefreshEntranceOptionSelection();
}

void ULxInteractionEntranceWidget::RefreshGardenMarker()
{
    const auto* Option=ShouldShowEntrance() && EntranceSnapshot.IsValidIndex(CurrentEntranceOptionIndex)
        ? &EntranceSnapshot[CurrentEntranceOptionIndex] : nullptr;
    auto* Bed=Option && IsValid(Option->SourceInteractionComponent)
        ? Cast<ALxGardenBed>(Option->SourceInteractionComponent->GetOwner()) : nullptr;
    auto* PC=GetOwningPlayer();
    if(!Bed || !PC || !Bed->IsDirectEntry())
    {
        if(GardenMarker) GardenMarker->SetVisibility(false);
        return;
    }
    if(!GardenMarker)
    {
        GardenMarker=NewObject<UWidgetComponent>(PC,NAME_None,RF_Transient);
        GardenMarker->SetWidgetSpace(EWidgetSpace::Screen);
        GardenMarker->SetOwnerPlayer(PC->GetLocalPlayer());
        GardenMarker->SetDrawAtDesiredSize(true);
        GardenMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        GardenMarker->SetCanEverAffectNavigation(false);
        GardenMarker->RegisterComponent();
    }
    GardenMarker->SetWorldLocation(Bed->GetActorTransform().TransformPosition(FVector(50,50,65)));
    GardenMarker->SetSlateWidget(SNew(STextBlock).Visibility(EVisibility::HitTestInvisible)
        .ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)
        .Text(FText::Format(NSLOCTEXT("Garden","PlotAction","[{0}] {1}"),GetInteractionTriggerKeyText(),Option->PromptText)));
    GardenMarker->SetVisibility(true);
}

void ULxInteractionEntranceWidget::RefreshEntranceOptionSelection()
{
    RefreshGardenMarker();
	InvalidateEntranceOptionCallbacks();
	for (int32 OptionIndex = 0; OptionIndex < CachedEntranceOptions.Num(); ++OptionIndex)
	{
		CachedEntranceOptions[OptionIndex] = CreateEntranceOptionViewData(
			CachedEntranceOptions[OptionIndex]->OptionText, CachedEntranceOptions[OptionIndex]->OptionIcon, OptionIndex,
			CachedEntranceOptions[OptionIndex]->Emphasis);
	}
	BroadcastEntranceOptionViewDataUpdated();
}

void ULxInteractionEntranceWidget::HandleInteractionTriggerKeyPressed_Implementation()
{
	SubmitCurrentEntranceOption();
}

void ULxInteractionEntranceWidget::BindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	PlayerInteractionComponent->OnEntranceOptionsUpdated.RemoveAll(this);
	PlayerInteractionComponent->OnEntranceOptionsUpdated.AddUObject(this, &ULxInteractionEntranceWidget::HandleEntranceOptionsUpdated);
	if (!PlayerInteractionComponent->OnInteractionOptionActivated.IsBoundToObject(this))
	{
		PlayerInteractionComponent->OnInteractionOptionActivated.AddUObject(this, &ULxInteractionEntranceWidget::HandleInteractionOptionActivated);
	}
	if (!PlayerInteractionComponent->OnInteractionCancelled.IsBoundToObject(this))
	{
		PlayerInteractionComponent->OnInteractionCancelled.AddUObject(this, &ULxInteractionEntranceWidget::HandleInteractionCancelled);
	}
}

void ULxInteractionEntranceWidget::UnbindPlayerInteractionComponent()
{
	if (!PlayerInteractionComponent)
	{
		return;
	}

	if (PlayerInteractionComponent->OnConfirmEntrance.IsBoundToObject(this)) PlayerInteractionComponent->OnConfirmEntrance.Unbind();
	bIsInteractionInputRegistered = false;
	PlayerInteractionComponent->OnEntranceOptionsUpdated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionOptionActivated.RemoveAll(this);
	PlayerInteractionComponent->OnInteractionCancelled.RemoveAll(this);
}

void ULxInteractionEntranceWidget::HandleEntranceOptionsUpdated(const TArray<FLxInteractionOption>& Options)
{
	InvalidateEntranceOptionCallbacks();
    // 选择种子会刷新入口文字，相邻农田仍保持当前选中的那一块。
    const auto* Previous=EntranceSnapshot.IsValidIndex(CurrentEntranceOptionIndex)
        ? EntranceSnapshot[CurrentEntranceOptionIndex].SourceInteractionComponent.Get() : nullptr;
    EntranceSnapshot = Options;
    CurrentEntranceOptionIndex = Options.IsEmpty() ? INDEX_NONE : 0;
    if(Previous && IsValid(Previous) && Cast<ALxGardenBed>(Previous->GetOwner()))
    {
        const int32 Found=Options.IndexOfByPredicate([Previous](const FLxInteractionOption& O){return O.SourceInteractionComponent==Previous;});
        if(Found!=INDEX_NONE) CurrentEntranceOptionIndex=Found;
    }
	UpdateEntranceVisibilityAndInputRegistration();
	RequestUIRefresh();
}

ULxOptionViewData* ULxInteractionEntranceWidget::CreateEntranceOptionViewData(const FText& Text, const TSoftObjectPtr<UTexture2D>& Icon,
	int32 OptionIndex, ELxInteractionEmphasis Emphasis)
{
	ULxOptionViewData* Data = NewObject<ULxOptionViewData>(this);
	Data->OptionText = Text;
	Data->Emphasis = Emphasis;
	Data->OptionIcon = Icon;
	Data->OptionIndex = OptionIndex;
	Data->bSelected = OptionIndex == CurrentEntranceOptionIndex;
	Data->TriggerKeyText = GetInteractionTriggerKeyText();
	Data->bShowTriggerKey = Data->bSelected;
	Data->OnOptionTriggered.BindUObject(this, &ULxInteractionEntranceWidget::SubmitEntranceOptionIndex);
	return Data;
}

TSoftObjectPtr<UTexture2D> ULxInteractionEntranceWidget::ResolveEntranceOptionIcon(const FLxInteractionOption& Option) const
{
	if (Option.InteractionType == ELxInteractionActionType::ItemTransfer && Option.InteractionNode)
	{
		const auto* Transfer = Cast<ULxItemTransferInteractionComponent>(Option.InteractionNode->GetInteractionFeature());
		// 拾取按功能方向判定，统一图标覆盖节点配置，绝不访问传递清单或具体物品图标。
		if (Transfer && Transfer->GetItemTransferDirection() == ELxItemTransferDirection::AddToPlayer) return UnifiedPickupIcon;
	}
	if (!Option.InteractionIcon.IsNull()) return Option.InteractionIcon;
	if (const auto* Icon = DefaultInteractionIcons.Find(Option.InteractionType); Icon && !Icon->IsNull()) return *Icon;
	const auto* DialogueIcon = DefaultInteractionIcons.Find(ELxInteractionActionType::Dialogue);
	return DialogueIcon ? *DialogueIcon : TSoftObjectPtr<UTexture2D>();
}

FText ULxInteractionEntranceWidget::GetInteractionTriggerKeyText() const
{
	UGameInstance* Game = GetGameInstance();
	const ULxPlayerSettingsSubsystem* Settings = Game ? Game->GetSubsystem<ULxPlayerSettingsSubsystem>() : nullptr;
	const FLxInputActionInfo* InputInfo = LxInputActionConfig::GetInputActionInfo(InteractionTriggerInputActionID);
	const FKey Key = Settings ? Settings->GetEffectiveKey(InteractionTriggerInputActionID) : InputInfo ? InputInfo->DefaultKey : FKey();
	return Key.IsValid() ? Key.GetDisplayName() : FText::GetEmpty();
}

void ULxInteractionEntranceWidget::BindInputSettings()
{
	UGameInstance* Game = GetGameInstance();
	ULxPlayerSettingsSubsystem* Settings = Game ? Game->GetSubsystem<ULxPlayerSettingsSubsystem>() : nullptr;
	if (PlayerSettings.Get() == Settings) return;
	UnbindInputSettings();
	PlayerSettings = Settings;
	if (Settings) Settings->OnInputSettingsChanged.AddUObject(this, &ULxInteractionEntranceWidget::HandleInputSettingsChanged);
}

void ULxInteractionEntranceWidget::UnbindInputSettings()
{
	if (PlayerSettings.IsValid()) PlayerSettings->OnInputSettingsChanged.RemoveAll(this);
	PlayerSettings.Reset();
}

void ULxInteractionEntranceWidget::HandleInputSettingsChanged()
{
	RefreshEntranceOptionSelection();
}

void ULxInteractionEntranceWidget::InvalidateEntranceOptionCallbacks()
{
	for (ULxOptionViewData* Data : CachedEntranceOptions)
	{
		Data->OnOptionTriggered.Unbind();
	}
}

void ULxInteractionEntranceWidget::BroadcastEntranceOptionViewDataUpdated()
{
	// 使用独立数组，蓝图回调重建入口列表时不会改变本次事件参数。
	const TArray<ULxOptionViewData*> Options = CachedEntranceOptions;
	OnEntranceOptionViewDataUpdated(Options);
	// 旧事件保留业务兼容，新列表在其完成后重读最新缓存，避免旧事件重入后恢复过期条目。
	if (EntranceListView)
	{
		EntranceListView->SetListItems(CachedEntranceOptions);
		if (CachedEntranceOptions.IsValidIndex(CurrentEntranceOptionIndex))
			EntranceListView->RequestScrollItemIntoView(CachedEntranceOptions[CurrentEntranceOptionIndex]);
	}
	// 条目高44、间距4，最后一行不保留尾间距；更多选项通过滚轮选择并滚入视图。
	if (EntranceListSize) EntranceListSize->SetHeightOverride(FMath::Max(0.f, FMath::Min(CachedEntranceOptions.Num(), 8) * 48.f - 4.f));
}

bool ULxInteractionEntranceWidget::ShouldShowEntrance() const
{
	return PlayerInteractionComponent && PlayerInteractionComponent->CanSelectEntranceOption()
		&& !EntranceSnapshot.IsEmpty();
}

void ULxInteractionEntranceWidget::HandleInteractionOptionActivated(
	const FLxInteractionOption& Option, ELxInteractionActionType InteractionType)
{
	UpdateEntranceVisibilityAndInputRegistration();
}

void ULxInteractionEntranceWidget::HandleInteractionCancelled()
{
	if (PlayerInteractionComponent)
	{
		PlayerInteractionComponent->RefreshEntranceOptions();
	}
}

void ULxInteractionEntranceWidget::UpdateEntranceVisibilityAndInputRegistration()
{
    RefreshGardenMarker();
	const bool bShouldShowEntrance = ShouldShowEntrance();
	SetVisibility(bShouldShowEntrance ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	if (bShouldShowEntrance && !bIsInteractionInputRegistered)
	{
		if (PlayerInteractionComponent) PlayerInteractionComponent->OnConfirmEntrance.BindUObject(this, &ThisClass::HandleInteractionTriggerKeyPressed);
		bIsInteractionInputRegistered = true;
	}
	else if (!bShouldShowEntrance && bIsInteractionInputRegistered)
	{
		if (PlayerInteractionComponent && PlayerInteractionComponent->OnConfirmEntrance.IsBoundToObject(this)) PlayerInteractionComponent->OnConfirmEntrance.Unbind();
		bIsInteractionInputRegistered = false;
	}
}

void ULxInteractionEntranceWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	InvalidateEntranceOptionCallbacks();
	CachedEntranceOptions.Reset(EntranceSnapshot.Num());
	for (int32 Index = 0; Index < EntranceSnapshot.Num(); ++Index)
	{
		const FLxInteractionOption& Option = EntranceSnapshot[Index];
		CachedEntranceOptions.Add(CreateEntranceOptionViewData(Option.GetDisplayText(), ResolveEntranceOptionIcon(Option), Index, Option.Emphasis));
	}
	BroadcastEntranceOptionViewDataUpdated();
}
