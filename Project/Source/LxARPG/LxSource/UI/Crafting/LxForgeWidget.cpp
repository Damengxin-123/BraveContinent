#include "LxForgeWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"
#include "LxARPG/LxSource/Model/Item/Crafting/LxItemManufacturingComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualDefinition.h"

void ULxForgePromotion::Start(const FLxEquipmentCraftResult& Result)
{
    Elapsed = 0.f;
    if (auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("确认"))))
    {
        Button->SetIsEnabled(false);
        Button->OnClicked.AddUniqueDynamic(this, &ThisClass::Confirm);
    }
    if (auto* Title = Cast<UTextBlock>(GetWidgetFromName(TEXT("升阶说明"))))
    {
        const UEnum* Enum = StaticEnum<ELxItemRarityType>();
        Title->SetText(FText::Format(NSLOCTEXT("Forge","Promotion","{0}　{1} → {2}"), Result.EquipmentName,
            Enum->GetDisplayNameTextByValue(int64(Result.PreviousRarity)), Enum->GetDisplayNameTextByValue(int64(Result.NewRarity))));
    }
}

void ULxForgePromotion::NativeTick(const FGeometry& Geometry, float Delta)
{
    Super::NativeTick(Geometry, Delta);
    if (Elapsed >= 1.f) return;
    Elapsed = FMath::Min(1.f, Elapsed + Delta);
    if (auto* Ring = GetWidgetFromName(TEXT("升阶光环")))
    {
        Ring->SetRenderScale(FVector2D(.65f + .35f * Elapsed));
        Ring->SetRenderTransformAngle(30.f * (1.f - Elapsed));
    }
    if (auto* Label = GetWidgetFromName(TEXT("升阶说明"))) Label->SetRenderOpacity(Elapsed);
    if (Elapsed >= 1.f)
        if (auto* Button = GetWidgetFromName(TEXT("确认"))) Button->SetIsEnabled(true);
}

void ULxForgePromotion::Confirm()
{
    if (Elapsed >= 1.f && GetOwningUIManager()) GetOwningUIManager()->UnmountRoleWindow(this);
}

void ULxForgeWidget::PresentCraftResult(const FLxEquipmentCraftResult& Result)
{
    if (!Result.bExecuted || !IsVisible()) return;
    if (Result.Operation == ELxEquipmentCraftOperation::Enhance || Result.Operation == ELxEquipmentCraftOperation::AdjustEntries)
    {
        GlowRemaining = 1.f;
        if (auto* Glow = GetWidgetFromName(TEXT("敲击光环"))) Glow->SetVisibility(ESlateVisibility::HitTestInvisible);
        UGameplayStatics::PlaySound2D(this, HammerSound);
        if (Result.Operation == ELxEquipmentCraftOperation::AdjustEntries && Result.bEntryImproved)
            UGameplayStatics::PlaySound2D(this, GrowthSound);
    }
    if (Result.Operation != ELxEquipmentCraftOperation::AddEntry || !Result.bSuccess) return;
    UGameplayStatics::PlaySound2D(this, AdditionSound);
    if (Result.NewRarity <= Result.PreviousRarity || !PromotionClass || !GetOwningUIManager()) return;
    if (auto* Popup = CreateWidget<ULxForgePromotion>(GetOwningPlayer(), PromotionClass))
    {
        if (GetOwningUIManager()->MountRoleWindow(Popup, true))
        {
            Promotion = Popup;
            Popup->SetVisibility(ESlateVisibility::Visible);
            Popup->Start(Result);
            GetOwningUIManager()->ActivateRoleWindow(Popup);
        }
    }
}

void ULxForgeWidget::NativeTick(const FGeometry& Geometry, float Delta)
{
    Super::NativeTick(Geometry, Delta);
    if (GlowRemaining <= 0.f) return;
    GlowRemaining = FMath::Max(0.f, GlowRemaining - Delta);
    if (auto* Glow = GetWidgetFromName(TEXT("敲击光环")))
    {
        Glow->SetRenderOpacity(GlowRemaining);
        Glow->SetRenderScale(FVector2D(1.18f - .35f * GlowRemaining));
        Glow->SetRenderTransformAngle(35.f * (1.f - GlowRemaining));
        if (GlowRemaining == 0.f) Glow->SetVisibility(ESlateVisibility::Hidden);
    }
}

void ULxForgeWidget::RefreshUIFromSnapshot_Implementation()
{
    Super::RefreshUIFromSnapshot_Implementation();
    if (auto* Base = Cast<UTextBlock>(GetWidgetFromName(TEXT("武器基础伤害"))))
    {
        const auto* Item = GetManufacturingComponent() ? GetManufacturingComponent()->GetSelectedEquipment() : nullptr;
        const bool bWeapon = Item && Item->GetHandSlotTag() == LxTag_Item_Equipment_Weapon;
        Base->SetVisibility(bWeapon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (bWeapon)
        {
            const auto* Weapon = Item->EquipmentInformation().VisualDefinition.LoadSynchronous();
            Base->SetText(FText::Format(NSLOCTEXT("Forge","Damage","基础攻击伤害　{0}"),
                FText::AsNumber((Weapon ? Weapon : GetDefault<ULxEquipmentVisualDefinition>())->Damage)));
        }
    }
}

void ULxForgeWidget::NativeDestruct()
{
    if (Promotion.IsValid() && GetOwningUIManager()) GetOwningUIManager()->UnmountRoleWindow(Promotion.Get());
    Promotion.Reset();
    GlowRemaining = 0.f;
    Super::NativeDestruct();
}
