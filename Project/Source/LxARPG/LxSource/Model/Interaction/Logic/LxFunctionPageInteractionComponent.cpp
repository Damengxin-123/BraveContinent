#include "LxFunctionPageInteractionComponent.h"
#include "LxARPG/LxSource/UI/Crafting/LxEquipmentCraftingWidget.h"
#include "LxARPG/LxSource/UI/Crafting/LxItemCraftingWidget.h"
#include "LxARPG/LxSource/UI/SkillBackpack/LxRuneAssemblerWidget.h"

#include "LxARPG/LxSource/Core/Database/LxUIBaseObject.h"
#include "LxARPG/LxSource/Model/PlayerControl/Logic/LxPlayerInteractionModule.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxARPG/LxSource/UI/Interaction/LxInteractionUIManager.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "GameFramework/PlayerController.h"

ULxFunctionPageInteractionComponent::ULxFunctionPageInteractionComponent()
{
	InteractionActionType = ELxInteractionActionType::FunctionPage;
	bOpenFunctionUI = true;
}

void ULxFunctionPageInteractionComponent::ApplyConfig(const FLxFunctionPageInteractionConfig& InConfig)
{
	CraftService = InConfig.CraftService;
	FunctionPageID = InConfig.FunctionPageID;
    PageWidgetClass = InConfig.PageWidgetClass;
    // 普通打造替换历史默认入口；珠宝工坊及显式定制页面沿用各自的服务。
    if (IsEquipmentCraftingPage() && !CraftService.bGemSocketing
        && (!PageWidgetClass || PageWidgetClass->GetPathName() == TEXT("/Game/项目内容/UI/角色UI界面/制造界面/装备打造.装备打造_C")))
    {
        if (auto* ForgeClass = LoadClass<ULxEquipmentCraftingWidget>(nullptr, TEXT("/Game/项目内容/UI/角色UI界面/制造界面/工坊打造.工坊打造_C")))
            PageWidgetClass = ForgeClass;
    }
    if (!PageWidgetClass && IsEquipmentCraftingPage())
        PageWidgetClass = LoadClass<ULxEquipmentCraftingWidget>(nullptr, TEXT("/Game/项目内容/UI/角色UI界面/制造界面/装备打造.装备打造_C"));
    if (!PageWidgetClass && FunctionPageID == ELxFunctionPageID::ItemCrafting)
        PageWidgetClass = LoadClass<ULxItemCraftingWidget>(nullptr, TEXT("/Game/项目内容/UI/角色UI界面/制造界面/物品制作.物品制作_C"));
    if (!PageWidgetClass && FunctionPageID == ELxFunctionPageID::RuneAssembly)
        PageWidgetClass = LoadClass<ULxRuneAssemblerWidget>(nullptr, TEXT("/Game/项目内容/UI/角色UI界面/角色面板/符文技能组装.符文技能组装_C"));
}

bool ULxFunctionPageInteractionComponent::CheckInteractionRequirement_Implementation(
	ULxPlayerInteractionModule* PlayerInteractionComponent) const
{
	return Super::CheckInteractionRequirement_Implementation(PlayerInteractionComponent)
		&& PageWidgetClass && !PageWidgetClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated)
        && (!IsEquipmentCraftingPage() || PageWidgetClass->IsChildOf(ULxEquipmentCraftingWidget::StaticClass()))
        && (FunctionPageID != ELxFunctionPageID::RuneAssembly || PageWidgetClass->IsChildOf(ULxRuneAssemblerWidget::StaticClass()));
}

bool ULxFunctionPageInteractionComponent::ExecuteInteraction_Implementation(
	ULxPlayerInteractionModule* PlayerInteractionComponent)
{
	if (!Super::ExecuteInteraction_Implementation(PlayerInteractionComponent))
	{
		return false;
	}

	const ALxPlayerCharacter* Character = PlayerInteractionComponent->GetPlayerCharacter();
	const APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	ULxLocalPlayerSubsystem* Subsystem = Controller
		? ULxLocalPlayerSubsystem::GetFromLocalPlayer(Controller->GetLocalPlayer()) : nullptr;
	ULxUIManager* UIManager = Subsystem ? Subsystem->GetUIManager() : nullptr;
	ULxInteractionUIManager* InteractionUIManager = UIManager ? UIManager->GetInteractionUIManager() : nullptr;
	if (!InteractionUIManager || !InteractionUIManager->OpenFunctionPage(this, PlayerInteractionComponent))
	{
		return false;
	}

	SetInteractionState(ELxInteractionDataState::Interacting);
	return true;
}
