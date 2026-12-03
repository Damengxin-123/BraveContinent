#include "LxEquipmentCraftingTypes.h"

#include "LxEquipmentCraftingSettings.h"

namespace
{
    /** 启动时应用的打造规则，缺省时使用内置数值。 */
    FLxEquipmentCraftingSettings CraftSettings;

    /** 金额、倍率和惩罚阈值只能为非负有限值。 */
    bool IsNonNegative(double Value)
    {
        return FMath::IsFinite(Value) && Value >= 0.0;
    }

    /** 概率使用零到一的比例。 */
    bool IsProbability(double Value)
    {
        return Value >= 0.0 && Value <= 1.0;
    }

    /** 检查随机区间有序，并避免整数随机区间发生溢出。 */
    bool IsPercentRange(int32 Minimum, int32 Maximum)
    {
        return Minimum >= 0 && Maximum >= Minimum && Maximum < MAX_int32;
    }

    /** 检查成功率衰减公式的参数可以安全参与计算。 */
    bool IsValidSuccess(const FLxCraftSuccessSettings& Settings)
    {
        return IsProbability(Settings.InitialChance) && IsProbability(Settings.MinimumChance)
            && IsProbability(Settings.DecayFactor) && Settings.DecayFactor > 0.0
            && FMath::IsFinite(Settings.DecayInterval) && Settings.DecayInterval > 0.0;
    }

    /** 在计算基础成功率后统一应用全局和 NPC 倍率。 */
    float CalculateSuccess(const FLxCraftSuccessSettings& Settings, double Progress, double ServiceMultiplier)
    {
        const double Chance = Settings.InitialChance * FMath::Pow(Settings.DecayFactor, Progress / Settings.DecayInterval);
        return static_cast<float>(FMath::Clamp(
            FMath::Max(Settings.MinimumChance, Chance) * CraftSettings.SuccessMultiplier * ServiceMultiplier, 0.0, 1.0));
    }
}

bool LxEquipmentCrafting::SetSettings(const FLxEquipmentCraftingSettings& Settings)
{
    const auto& Enhance = Settings.Enhance;
    const auto& Add = Settings.AddEntry;
    const auto& Adjust = Settings.AdjustEntry;
    const bool bValid = IsNonNegative(Settings.SuccessMultiplier) && IsNonNegative(Settings.GoldMultiplier)
        && IsValidSuccess(Enhance.Success) && IsNonNegative(Enhance.BaseGold) && IsNonNegative(Enhance.GoldPerEnhancement)
        && IsNonNegative(Enhance.FailurePenaltyThreshold)
        && IsPercentRange(Enhance.MinimumChangePercent, Enhance.MaximumChangePercent)
        && IsValidSuccess(Add.Success) && IsNonNegative(Add.BaseGold) && IsNonNegative(Add.GoldPerEntry)
        && IsPercentRange(Add.MinimumInitialPercent, Add.MaximumInitialPercent)
        && IsNonNegative(Adjust.GoldPerEntry) && IsProbability(Adjust.IncreaseChance)
        && IsPercentRange(Adjust.MinimumChangePercent, Adjust.MaximumChangePercent)
        && IsNonNegative(Settings.RemoveEntryGoldPerEntry);

    CraftSettings = bValid ? Settings : FLxEquipmentCraftingSettings{};
    return bValid;
}

FLxEquipmentCraftQuote LxEquipmentCrafting::CalculateQuote(ELxEquipmentCraftOperation Operation,
    float Enhancement, int32 EntryCount, const FLxEquipmentCraftService& Service)
{
    FLxEquipmentCraftQuote Quote;
    if (!IsNonNegative(Enhancement) || EntryCount < 0
        || !IsNonNegative(Service.SuccessMultiplier) || !IsNonNegative(Service.GoldMultiplier))
    {
        Quote.Reason = FText::FromString(TEXT("打造配置无效"));
        return Quote;
    }

    double BaseCost;
    switch (Operation)
    {
    case ELxEquipmentCraftOperation::Enhance:
        Quote.SuccessChance = CalculateSuccess(CraftSettings.Enhance.Success, Enhancement, Service.SuccessMultiplier);
        BaseCost = CraftSettings.Enhance.BaseGold + CraftSettings.Enhance.GoldPerEnhancement * Enhancement;
        break;
    case ELxEquipmentCraftOperation::AddEntry:
        Quote.SuccessChance = CalculateSuccess(CraftSettings.AddEntry.Success, EntryCount, Service.SuccessMultiplier);
        BaseCost = CraftSettings.AddEntry.BaseGold + CraftSettings.AddEntry.GoldPerEntry * EntryCount;
        break;
    case ELxEquipmentCraftOperation::AdjustEntries:
        Quote.SuccessChance = 1.f;
        BaseCost = CraftSettings.AdjustEntry.GoldPerEntry * EntryCount;
        break;
    case ELxEquipmentCraftOperation::RemoveEntry:
        Quote.SuccessChance = 1.f;
        BaseCost = CraftSettings.RemoveEntryGoldPerEntry * EntryCount;
        break;
    default:
        Quote.Reason = FText::FromString(TEXT("未知打造操作"));
        return Quote;
    }

    const double Cost = CraftSettings.GoldMultiplier == 0.0 || Service.GoldMultiplier == 0.f
        ? 0.0 : BaseCost * CraftSettings.GoldMultiplier * Service.GoldMultiplier;
    if (!FMath::IsFinite(Cost) || Cost > MAX_int32)
    {
        Quote.Reason = FText::FromString(TEXT("金币费用超出有效范围"));
        return Quote;
    }
    Quote.GoldCost = FMath::CeilToInt(Cost - 1.e-6);
    Quote.bAvailable = true;
    return Quote;
}

float LxEquipmentCrafting::RollEnhancement(float Current, bool bSuccess, FRandomStream& Random)
{
    const auto& Settings = CraftSettings.Enhance;
    if (!bSuccess && Current <= Settings.FailurePenaltyThreshold)
    {
        return Current;
    }

    const float Delta = Random.RandRange(Settings.MinimumChangePercent, Settings.MaximumChangePercent) / 100.f;
    return FMath::RoundToFloat(FMath::Max(0.f, Current + (bSuccess ? Delta : -Delta)) * 100.f) / 100.f;
}

float LxEquipmentCrafting::RollProportion(float Current, FRandomStream& Random)
{
    const auto& Settings = CraftSettings.AdjustEntry;
    const bool bIncrease = Random.FRand() >= 1.0 - Settings.IncreaseChance;
    const float Delta = Random.RandRange(Settings.MinimumChangePercent, Settings.MaximumChangePercent) / 100.f;
    return float(FMath::RoundToDouble(FMath::Max(0., double(Current) + (bIncrease ? Delta : -Delta)) * 100.) / 100.);
}

float LxEquipmentCrafting::RollNewEntryProportion(FRandomStream& Random)
{
    const auto& Settings = CraftSettings.AddEntry;
    return Random.RandRange(Settings.MinimumInitialPercent, Settings.MaximumInitialPercent) / 100.f;
}
