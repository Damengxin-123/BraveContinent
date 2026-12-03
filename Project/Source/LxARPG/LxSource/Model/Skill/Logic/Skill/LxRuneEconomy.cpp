#include "LxRuneEconomy.h"

const TArray<FName>& LxRuneEconomy::Shop()
{
    static const TArray<FName> Ids = {TEXT("Projectile"), TEXT("IceNeedle"), TEXT("FellTree"), TEXT("MineOre"), TEXT("DamageI"), TEXT("ManaSaverI"), TEXT("Fire")};
    return Ids;
}

const TArray<FName>& LxRuneEconomy::Monster()
{
    static const TArray<FName> Ids = {TEXT("LightningOrb"), TEXT("ArcaneArrow"), TEXT("GlacierVolley"), TEXT("DamageII"), TEXT("ExtraProjectilesII"), TEXT("HeavenJudgment")};
    return Ids;
}

const TArray<FName>& LxRuneEconomy::Chest()
{
    static const TArray<FName> Ids = {TEXT("Area"), TEXT("AreaRadiusI"), TEXT("DeepCut"), TEXT("OreFracture"), TEXT("RayWidthII"), TEXT("Worldfire")};
    return Ids;
}

FGameplayTag LxRuneEconomy::Scroll(FName Rune)
{
    return FGameplayTag::RequestGameplayTag(FName(*(TEXT("物品.材料.符文卷轴.") + Rune.ToString())));
}

FName LxRuneEconomy::ReadScroll(FGameplayTag Tag)
{
    static const FGameplayTag Parent = FGameplayTag::RequestGameplayTag(TEXT("物品.材料.符文卷轴"));
    if (!Tag.MatchesTag(Parent) || Tag == Parent) return NAME_None;
    FString Prefix, Id;
    Tag.ToString().Split(TEXT("."), &Prefix, &Id, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
    return FName(*Id);
}

FGameplayTag LxRuneEconomy::Crystal()
{
    return FGameplayTag::RequestGameplayTag(TEXT("物品.材料.符文水晶"));
}
