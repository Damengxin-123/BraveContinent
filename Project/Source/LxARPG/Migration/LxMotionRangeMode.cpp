#include "LxMotionRangeMode.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InputComponent.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterBaseAttributeSet.h"
#include "LxSource/Model/Attribute/Logic/LxCharacterFactionAttributeObject.h"
#include "LxSource/Model/BehaviorControl/LxCharacterLocomotionComponent.h"
#include "LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxSource/Model/Item/Logic/LxCharacterBackpackComponent.h"
#include "LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxSource/Model/Item/DataType/ConstData/LxItemConstData.h"
#include "NativeGameplayTags.h"
#include "Engine/Engine.h"
#include "LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualComponent.h"
#include "LxSource/Model/Tags/LxAttributeEntryTags.h"
#include "LxSource/Systems/LxLocalPlayerSubsystem.h"
#include "LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxSource/UI/Manager/LxUIManager.h"
#include "TimerManager.h"

// 独立装备标识，不改动猎人皮靴的定义或其他地图的初始装备。
UE_DEFINE_GAMEPLAY_TAG_STATIC(Tag_TravelBoots, TEXT("物品.装备.鞋子.疾风靴"));

namespace
{
/** 使用现有的鞋图标和移速词条，穿脱时由角色装备模块应用或撤销加成。 */
void RegisterTravelBoots()
{
	FLxEquipmentInformation Boots;
	Boots.ItemIDTag = Tag_TravelBoots;
	Boots.EquipmentType = ELxEquipmentType::Boots;
	Boots.EntryPlacement = FGameplayTag::RequestGameplayTag(TEXT("词条位置.装备.鞋子"));
	Boots.ItemRarity = ELxItemRarityType::Rare;
	Boots.bFixedNormalEntries = true;
	Boots.ItemDisplayName = FText::FromString(TEXT("疾风靴"));
	Boots.ItemDisplayDescription = FText::FromString(TEXT("勇者大陆地图试玩专用。移动速度变为六倍。按住左 Shift 奔跑，按 J 穿脱。"));
	Boots.ItemIcon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/Game/项目内容/美术资产/UI资产/道具图标/装备/猎人皮靴.猎人皮靴")));
	FLxEntryQuote Speed;
	Speed.EntryID = FGameplayTag::RequestGameplayTag(TEXT("词条.属性修改.标量.基础移动速度总增1"));
	Speed.EntryProportion = 500.00f;
	Boots.ItemEntryConfigs.Emplace(Speed, ELxEntryLogicType::Base);
	LxItemConfig::SetEquipmentItemData(Boots);
}
}

void ALxMotionRangeMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
	Super::InitGame(MapName, Options, Error);
	for (TActorIterator<ALxBaseCharacter> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("动作试验玩家"))) PracticePlayer = Cast<ALxPlayerCharacter>(*It);
		if (It->ActorHasTag(TEXT("动作试验靶"))) Target = *It;
	}
	bDirectPractice = PracticePlayer && GetNetMode() == NM_Standalone && bShowingMainMenu;
	if (bDirectPractice)
	{
		bShowingMainMenu = false;
		PracticePlayer->GetCharacterSaveComponent()->SetSessionIdentity(
			PracticePlayer->GetCharacterSaveComponent()->GetSaveID(), FGuid(), false);
	}
	else if (PracticePlayer)
	{
		PracticePlayer->Destroy();
		PracticePlayer = nullptr;
	}
}

void ALxMotionRangeMode::RestartPlayer(AController* Controller)
{
	if (!bDirectPractice) { Super::RestartPlayer(Controller); return; }
	if (Controller && PracticePlayer && Controller->GetPawn() != PracticePlayer)
	{
		Controller->Possess(PracticePlayer);
		Controller->SetControlRotation(PracticePlayer->GetActorRotation());
	}
}

APawn* ALxMotionRangeMode::SpawnPlayerCharacter(AController* Controller)
{
	return bDirectPractice ? PracticePlayer.Get() : Super::SpawnPlayerCharacter(Controller);
}

void ALxMotionRangeMode::StartPlay()
{
	Super::StartPlay();
	if (Target)
	{
		Target->InitialCharacterInformation();
		TargetStart = Target->GetActorTransform();
		auto* Attributes = Target->GetCharacterAttributeComponent();
		FLxEffectSourceContext Source;
		Source.SourceActor = Target;
		Source.SourceName = TEXT("倒地试验靶");
		TArray<FLxAttributeModifierEffect> Limits;
		for (auto Tag : {LxTag_Attribute_Resource_Health.GetTag(), LxTag_Attribute_Resource_Shield.GetTag(), LxTag_Attribute_Combat_Armor.GetTag()})
		{
			auto& Limit = Limits.AddDefaulted_GetRef();
			Limit.AttributeIDTag = Tag;
			Limit.ModifierTarget = Tag == LxTag_Attribute_Combat_Armor ? ELxAttributeModifierTarget::ToValue : ELxAttributeModifierTarget::ToValueLimit;
			Limit.ModifierOperation = ELxAttributeModifierOperation::UseMinimumValue;
			Limit.ModifierValue = Tag == LxTag_Attribute_Resource_Health ? 1.0f : 0.0f;
		}
		Attributes->ReceiveAttributeModifierEffects(Source, ELxEffectPackageApplyPolicy::ReplaceSameSource, Limits);
		Attributes->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, 1.0f}});
		FLxCharacterFactionData Faction;
		Faction.FriendlyTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.怪物")));
		Faction.HostileTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("阵营.种类.市民")));
		Attributes->GetFactionAttributeObject()->SetCharacterFactionData(Faction);
		Attributes->OnLifecycleStateChanged.AddUObject(this, &ThisClass::TargetLifeChanged);
	}
	if (!bDirectPractice || !PracticePlayer) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	RestartPlayer(PC);
	PC->SetViewTarget(PracticePlayer);
	PC->SetInputMode(FInputModeGameOnly());
	PC->bShowMouseCursor = false;
	if (auto* Local = ULxLocalPlayerSubsystem::GetFromLocalPlayer(PC->GetLocalPlayer()))
	{
		Local->SetGameState(ELxGameState::InGame);
		if (Local->GetUIManager()) Local->GetUIManager()->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	AdjustSpeed(0.00f);
	EnableInput(PC);
	if (InputComponent)
	{
		InputComponent->BindKey(EKeys::T, IE_Released, this, &ThisClass::EquipHammer);
		InputComponent->BindKey(EKeys::Y, IE_Released, this, &ThisClass::EquipStaff);
		InputComponent->BindKey(EKeys::LeftBracket, IE_Released, this, &ThisClass::WalkSlower);
		InputComponent->BindKey(EKeys::RightBracket, IE_Released, this, &ThisClass::WalkFaster);
	}
	EquipStaff();
	if (TravelSpeedReference > 0.00f)
	{
		RegisterTravelBoots();
		if (InputComponent) InputComponent->BindKey(EKeys::J, IE_Released, this, &ThisClass::ToggleTravelBoots);
		ToggleTravelBoots();
	}
}

void ALxMotionRangeMode::AdjustSpeed(float DeltaMetersPerSecond)
{
	if (!PracticePlayer) return;
	if (LastSpeedChangeFrame == GFrameCounter) return;
	LastSpeedChangeFrame = GFrameCounter;
	WalkMetersPerSecond = FMath::Clamp(WalkMetersPerSecond + DeltaMetersPerSecond, 0.65f, 7.00f);
	auto* Base = PracticePlayer->GetCharacterAttributeComponent()->GetRuntimeAttributeSet();
	FLxScalarAttributeData Speed;
	if (Base && Base->GetScalarAttribute(LxTag_Attribute_Action_BaseMovementSpeed, Speed) && Speed.Value > 0.0f)
	{
		FLxAIMovementConfig Gaits;
		FLxScalarAttributeData Bonus;
		Base->GetScalarAttribute(LxTag_Attribute_Action_MovementSpeedBonus, Bonus);
		float ActualBase = FMath::Max(0.01f, Speed.Value * (1.0f + Bonus.Value));
		if (TravelSpeedReference > 0.00f) ActualBase = TravelSpeedReference;
		else if (UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) == TEXT("/Game/项目内容/关卡/勇者大陆地图"))
			TravelSpeedReference = ActualBase;
		Gaits.LowSpeedMultiplier = WalkMetersPerSecond / ActualBase;
		Gaits.MediumSpeedMultiplier = 7.00f / ActualBase;
		Gaits.HighSpeedMultiplier = Gaits.MediumSpeedMultiplier;
		PracticePlayer->GetCharacterLocomotionComponent()->SetMovementConfig(Gaits);
	}

}

void ALxMotionRangeMode::ToggleTravelBoots()
{
	if (!PracticePlayer) return;
	auto* Equipment = PracticePlayer->GetCharacterEquipmentComponent();
	auto* Bag = PracticePlayer->GetCharacterBackpackComponent();
	if (!Equipment || !Bag) return;
	for (ULxItemSlotData* Foot : Equipment->GetEquipmentSlots())
	{
		if (!Foot || Foot->GetItemTypeTag() != LxTag_Item_Equipment_Boots) continue;
		const bool bWearing = Foot->GetItem() && Foot->GetItem()->ItemIDTag() == Tag_TravelBoots;
		bool bChanged = false;
		if (bWearing)
		{
			for (ULxItemSlotData* Slot : Bag->GetAllItems())
			{
				if (Slot && !Slot->GetItem() && Equipment->MoveEquipmentItem(Slot, Foot) == ELxItemSlotDropResult::EnterSuccess)
				{
					bChanged = true;
					break;
				}
			}
		}
		else
		{
			ULxItemBase* Boots = nullptr;
			for (ULxItemSlotData* Slot : Bag->GetAllItems())
			{
				if (Slot && Slot->GetItem() && Slot->GetItem()->ItemIDTag() == Tag_TravelBoots)
				{
					Boots = Slot->GetItem();
					break;
				}
			}
			if (!Boots) Boots = ULxItemBase::CreateItemObject(PracticePlayer, FLxItemQuote(Tag_TravelBoots, 1));
			bChanged = Boots && Equipment->SetEquipmentItem(Foot, Boots);
		}
		if (GEngine)
		{
			const TCHAR* Message = !bChanged ? TEXT("穿脱未完成，请检查背包空间")
				: bWearing ? TEXT("已脱下疾风靴 · J 重新穿上") : TEXT("已穿上疾风靴 · 左 Shift 奔跑 · J 脱下");
			GEngine->AddOnScreenDebugMessage(uint64(GetUniqueID()), 4.00f, FColor::Cyan, Message);
		}
		return;
	}
}

void ALxMotionRangeMode::EquipPracticeWeapon(bool bHammer)
{
	if (!PracticePlayer) return;
	auto* Equipment = PracticePlayer->GetCharacterEquipmentComponent();
	auto* Bag = PracticePlayer->GetCharacterBackpackComponent();
	if (!Bag || !Equipment || Equipment->GetEquipmentSlots().IsEmpty()) return;
	auto* Main = Equipment->GetEquipmentSlots()[0].Get();
	const auto Staff = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.法杖.单手法杖.蓝晶法杖"));
	const auto Hammer = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.战锤.雷鸣战锤"));
	const auto Wanted = bHammer ? Hammer : Staff;
	if (Main->GetItem() && Main->GetItem()->ItemIDTag() == Wanted) return;
	for (const auto& Slot : Bag->GetAllItems())
	{
		if (Slot && Slot->GetItem() && Slot->GetItem()->ItemIDTag() == Wanted)
		{
			Equipment->SetEquipmentItem(Main, Slot->GetItem());
			return;
		}
	}
	if (auto* Item = ULxItemBase::CreateItemObject(PracticePlayer, FLxItemQuote(Wanted, 1)))
		Equipment->SetEquipmentItem(Main, Item);
}

void ALxMotionRangeMode::TargetLifeChanged(bool bAlive, FGameplayTag State)
{
	if (bAlive || !Target) return;
	Target->SetLifeSpan(0.0f);
	GetWorldTimerManager().SetTimer(ResetTimer, this, &ThisClass::ResetTarget, 2.50f, false);
}

void ALxMotionRangeMode::ResetTarget()
{
	if (!IsValid(Target)) return;
	Target->SetActorTransform(TargetStart, false, nullptr, ETeleportType::TeleportPhysics);
	auto* Attributes = Target->GetCharacterAttributeComponent();
	Attributes->SetCharacterAlive();
	Attributes->ApplyResourceRecoveryDeltas({{LxTag_Attribute_Resource_Health, 1.0f}});
	Target->SetCharacterState(ELxCharacterState::Idle);
	Target->GetCharacterMovement()->StopMovementImmediately();
}
