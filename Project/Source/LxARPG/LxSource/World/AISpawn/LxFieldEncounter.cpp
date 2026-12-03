#include "LxFieldEncounter.h"

#include "LxARPG/LxSource/Model/Attribute/DataType/LxCharacterBaseAttributeConfig.h"

FLxFieldEncounter FLxFieldEncounter::Resolve(FGameplayTag SpawnId, const FVector& CenterMeters, bool bIsElite, bool bIsBoss)
{
	FLxFieldEncounter Result;
	const FString Id = SpawnId.ToString();
	if (Id.StartsWith(TEXT("AI.刷怪点.主关卡.主城岛.")) || Id.StartsWith(TEXT("AI.刷怪点.主关卡.史莱姆")))
	{
		// 主城小地图北朝正 X。沿城门南行可逐档深入，不必乘船或传送。
		const double SouthMeters = -CenterMeters.X;
		const double GateDistanceMeters = FVector::Dist2D(CenterMeters, FVector(6.18, -46.17, 0.00));
		if (SouthMeters >= 110.00)
		{
			Result.Region = TEXT("狼脊高地");
			Result.Level = GateDistanceMeters < 131.00 ? 9 : SouthMeters < 126.00 ? 10 : SouthMeters < 150.00 ? 11 : 12;
		}
		else if (SouthMeters >= 82.00)
		{
			Result.Region = TEXT("南坡林地");
			Result.Level = SouthMeters < 90.50 ? 5 : SouthMeters < 96.50 ? 6 : SouthMeters < 104.50 ? 7 : 8;
		}
		else
		{
			Result.Region = TEXT("城郊草地");
			Result.Level = GateDistanceMeters < 65.00 ? 1 : GateDistanceMeters < 80.00 ? 2 : GateDistanceMeters < 90.00 ? 3 : 4;
		}
		Result.bEliteCamp = Id == TEXT("AI.刷怪点.主关卡.史莱姆09")
			|| Id == TEXT("AI.刷怪点.主关卡.主城岛.环形.R2P2")
			|| Id == TEXT("AI.刷怪点.主关卡.主城岛.环形.R3P13");
	}
	else if (Id.StartsWith(TEXT("AI.刷怪点.主关卡.水磨村镇岛.")))
	{
		Result.Region = TEXT("水磨村镇");
		Result.Level = CenterMeters.X > -475.00 ? 5 : 6;
	}
	else if (Id.StartsWith(TEXT("AI.刷怪点.主关卡.风格化森林岛.")))
	{
		Result.Region = TEXT("森林岛");
		Result.Level = CenterMeters.X > -1370.00 ? 7 : 8;
	}
	else if (Id.StartsWith(TEXT("AI.刷怪点.主关卡.五生境岛.")))
	{
		Result.Region = TEXT("五生境岛");
		Result.Level = CenterMeters.X < 760.00 ? 9 : CenterMeters.X < 950.00 ? 10 : CenterMeters.X < 1140.00 ? 11 : 12;
	}
	else return Result;
	Result.Tier = 1 + (Result.Level - 1) / 4;
	Result.bBoss = bIsBoss;
	Result.bElite = bIsElite || bIsBoss;
	if (bIsBoss) Result.Level = Result.Tier * 4;
	else if (bIsElite) Result.Level = FMath::Min(Result.Level + 1, Result.Tier * 4);
	return Result;
}

void FLxFieldEncounter::ApplyAttributes(FLxCharacterBaseAttributeConfig& Config) const
{
	if (Tier == 0) return;
	// 消除默认角色的护盾与被动回血，初期普通怪约三次普攻可击败。
	const float Step = static_cast<float>(Level - 1);
	Config.Health.ValueLimit = (160.00f + 42.00f * Step) * (bBoss ? 3.20f : bElite ? 1.75f : 1.00f);
	Config.Health.Value = Config.Health.ValueLimit;
	Config.Health.RecoveryPerSecond = 0.00f;
	Config.Shield.ValueLimit = Config.Shield.Value = Config.Shield.RecoveryPerSecond = 0.00f;
	Config.Armor.Value = 6.00f + 2.00f * Step;
	Config.AttackPower.Value = (65.00f + 9.00f * Step) * (bBoss ? 1.35f : bElite ? 1.15f : 1.00f);
	Config.AttackPower.UpwardFloatingRatio = Config.AttackPower.DownwardFloatingRatio = 0.10f;
	if (Tier == 1) Config.CriticalChance.Value = 0.00f;
}

FGameplayTag FLxFieldEncounter::GetMaterial() const
{
	if (!Tier) return {};
	const FName Name(Tier == 1 ? TEXT("物品.材料.潮纹石") : Tier == 2 ? TEXT("物品.材料.林心琥珀") : TEXT("物品.材料.星砂晶"));
	return FGameplayTag::RequestGameplayTag(Name, false);
}

int32 FLxFieldEncounter::GetGold() const
{
	return (Tier == 1 ? 4 : Tier == 2 ? 9 : Tier == 3 ? 16 : 0) * (bElite ? 3 : 1);
}

int32 FLxFieldEncounter::GetExperience() const
{
	return (Tier == 1 ? 12 : Tier == 2 ? 27 : Tier == 3 ? 55 : 0) * (bElite ? 3 : 1);
}

FText FLxFieldEncounter::GetRegionTitle() const
{
	return Tier ? FText::FromString(FString::Printf(TEXT("%s %d至%d级"), Region, Tier * 4 - 3, Tier * 4)) : FText::GetEmpty();
}
