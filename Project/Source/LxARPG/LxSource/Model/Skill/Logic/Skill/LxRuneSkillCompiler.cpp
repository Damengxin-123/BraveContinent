#include "LxRuneSkillCompiler.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "GameFramework/Character.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"

#include "Engine/Texture2D.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSingleRaySkillUnitActor.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxElementAbnormalAttachSkillUnitActor.h"
#include "LxARPG/LxSource/UI/SkillBackpack/LxSkillDetailWidget.h"

namespace
{
	/** 在前一段的命中出口追加可独立存续的角色异常。 */
	void AppendRuneAbnormal(ULxSkillFlowAsset& Flow, ULxSkillFlowNode& Source, const FLxSkillElementAbnormalSpec& Spec, float Seconds)
	{
		auto* Node = NewObject<ULxSkillFlowNode>(&Flow);
		Node->Id = FGuid::NewGuid();
		Node->Kind = ELxSkillFlowNodeKind::ElementAbnormalAttach;
		Node->Lifetime = ELxSkillFlowLifetime::Independent;
		Node->ElementAbnormalAttachClass = ALxElementAbnormalAttachSkillUnitActor::StaticClass();
		Node->ElementAbnormalAttach.AttachEffectSpec.Duration = Seconds;
		Node->ElementAbnormalAttach.AbnormalSpec = Spec;
		Source.Hit.Add(Node->Id);
		Source.RunePerHitBranches.Add(Node->Id);
		Flow.Nodes.Add(Node);
	}

	/** 区分修饰的实际参数，并用于同功能等级互斥。 */
	enum class EModifier : uint8 { None, ExtraProjectiles, RayWidth, RayLength, Fire, Damage, Economy, AreaRadius, UtilityPower, ImpactBurst };

	/** 首版符文目录条目，效果通过现有的技能单元模板取得形态。 */
	struct FRuneDefinition
	{
		/** 存档及组装使用的技术标识。 */
		FName Id;
		/** 符文目录分类。 */
		ELxRuneCategory Category;
		/** 组装页显示的短名称。 */
		const TCHAR* Name;
		/** 选取符文时显示的作用和费用变化。 */
		const TCHAR* Description;
		/** 低阶由角色默认习得，高阶通过永久学习入口授予。 */
		int32 Tier;
		/** 本段基础费用或修饰符文附加的固定费用。 */
		float FlatMana;
		/** 修饰对本段额外施加的费用比例。 */
		float PercentMana;
		/** 所属的修饰功能，用于匹配生效参数和等级。 */
		EModifier Modifier;
		/** 该等级施加给阶段的数值。 */
		float Power;
		/** 效果对应的流程节点，或修饰兼容的节点类型。 */
		ELxSkillFlowNodeKind Kind = ELxSkillFlowNodeKind::Event;
		/** 提供流程节点模板的现有技能资产名称。 */
		const TCHAR* Template = nullptr;
		/** 以该阶段起手时的默认技能图标。 */
		const TCHAR* Icon = nullptr;
		/** 单次命中的攻击力倍率，负值沿用基础符文默认值。 */
		float DamageRatio = -1.00f;
		/** 本段基础伤害元素。 */
		const TCHAR* Element = TEXT("火焰");
		/** 投射物初速，单位米每秒。 */
		float Speed = 22.00f;
		/** 投射物射程，单位米。 */
		float Distance = 24.00f;
		/** 同次发射的基础投射物数量。 */
		int32 Count = 1;
		/** 基础穿透敌人数。 */
		int32 Pierce = 0;
		/** 范围法术的最终半径，单位米。 */
		float Radius = 2.50f;
		/** 描述射线长度与宽度相对于模板的两个倍率。 */
		FVector2D BeamScale = FVector2D(14.00, 1.00);
		/** 冲击波从中心扩散至边缘的时间，单位秒。 */
		float BurstSeconds = 0.20f;
	};

	/** 取得稳定符文目录，顺序同时用于组装界面的查阅列表。 */
	const TArray<FRuneDefinition>& GetCatalog()
	{
		static const TArray<FRuneDefinition> Catalog = {
			{TEXT("HearthFlame"), ELxRuneCategory::Production, TEXT("恒温烈焰"), TEXT("在符文厨具中维持稳定的炉温，可用于制备麦香旅行干粮。"),
				2, 0.00f, 0.00f, EModifier::None, 0.00f},
			{TEXT("Projectile"), ELxRuneCategory::Effect, TEXT("小火球"), TEXT("发射一枚直线飞行的小火球，造成火焰伤害。玩家基础消耗 30.00。"),
				1, 10.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("火球术"), TEXT("火球术")},
			{TEXT("Ray"), ELxRuneCategory::Effect, TEXT("灼热射线"), TEXT("沿瞄准方向释放一道火焰射线。基础消耗 12.00。"),
				1, 12.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::SingleRay, TEXT("火焰射线"), TEXT("火焰射线")},
			{TEXT("Area"), ELxRuneCategory::Effect, TEXT("烈焰新星"), TEXT("从释放者身边展开火焰冲击波，击退命中的魔物。基础消耗 8.00。"),
				1, 8.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::ScalingArea, TEXT("火球术"), TEXT("火焰爆弹")},
			{TEXT("LightningOrb"), ELxRuneCategory::Effect, TEXT("球形闪电"), TEXT("雷球缓慢直行，可穿透一个敌人。经过的敌人会持续受到电击。基础消耗 16.00。"),
                1, 16.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("火球术"), TEXT("雷霆射线"), 0.65f, TEXT("雷霆"), 9.00f, 24.00f, 1, 1},
            {TEXT("ArcaneArrow"), ELxRuneCategory::Effect, TEXT("破魔箭"), TEXT("快速射出一支可贯穿两个敌人的箭，对魔力护盾额外造成 50% 伤害。基础消耗 13.00。"),
                1, 13.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("贯穿箭"), TEXT("贯穿箭"), 0.65f, TEXT("物理"), 42.00f, 24.00f, 1, 2},
			{TEXT("VitalRenewal"), ELxRuneCategory::Effect, TEXT("生命复苏"), TEXT("恢复自身最大生命值的 25%。基础消耗 0.00。"),
				2, 0.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::RuneHeal, nullptr, TEXT("生命回复")},
			{TEXT("DeepRenewal"), ELxRuneCategory::EffectModifier, TEXT("强化复苏"), TEXT("回复量提升 50%。"),
				2, 0.00f, 0.00f, EModifier::UtilityPower, 0.50f, ELxSkillFlowNodeKind::RuneHeal},
			{TEXT("WindWings"), ELxRuneCategory::Effect, TEXT("御风飞行"), TEXT("开启后以 6.00 米/秒飞行，每秒消耗 3.00 魔力。再次释放或魔力耗尽时关闭。"),
				1, 18.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::RuneFlight, nullptr, TEXT("飞行术图标")},
			{TEXT("StrongWings"), ELxRuneCategory::EffectModifier, TEXT("强劲翼风"), TEXT("飞行速度提升 50%，本段魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::UtilityPower, 0.50f, ELxSkillFlowNodeKind::RuneFlight, nullptr, TEXT("飞行术图标")},
			{TEXT("FleetFoot"), ELxRuneCategory::Effect, TEXT("疾行术"), TEXT("6.00 秒内地面移动速度提升 35%。基础消耗 10.00。"),
				1, 10.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::RuneHaste, nullptr, TEXT("暗影突袭")},
			{TEXT("FleetStride"), ELxRuneCategory::EffectModifier, TEXT("迅捷步伐"), TEXT("疾行加速幅度提升 50%，本段魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::UtilityPower, 0.50f, ELxSkillFlowNodeKind::RuneHaste, nullptr, TEXT("暗影突袭")},
			{TEXT("FellTree"), ELxRuneCategory::Effect, TEXT("风刃伐木"), TEXT("从瞄准的可采树木中取出 1 份木材。玩家基础消耗 13.33。"),
				1, 6.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::RuneFell, nullptr, TEXT("旋风斩")},
			{TEXT("DeepCut"), ELxRuneCategory::EffectModifier, TEXT("深伐"), TEXT("每次多采 1 份木材，本段魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::UtilityPower, 1.00f, ELxSkillFlowNodeKind::RuneFell, nullptr, TEXT("旋风斩")},
			{TEXT("MineOre"), ELxRuneCategory::Effect, TEXT("碎岩采矿"), TEXT("从瞄准的矿脉中取出 1 份矿石。基础消耗 8.00。"),
				1, 8.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::RuneMine, nullptr, TEXT("碎岩重击")},
			{TEXT("OreFracture"), ELxRuneCategory::EffectModifier, TEXT("裂矿"), TEXT("每次多采 1 份矿石，本段魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::UtilityPower, 1.00f, ELxSkillFlowNodeKind::RuneMine, nullptr, TEXT("碎岩重击")},
			{TEXT("CinderDart"), ELxRuneCategory::Effect, TEXT("余烬弹"), TEXT("入门火术，射出一枚短程火星。基础消耗 3.00。"),
				1, 3.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("火球术"), TEXT("火球术"), 0.30f, TEXT("火焰"), 16.00f, 9.00f},
			{TEXT("IceNeedle"), ELxRuneCategory::Effect, TEXT("冰针"), TEXT("入门冰术，以细小冰晶快速击中单个目标。玩家基础消耗 26.00。"),
				1, 5.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("冰锥术"), TEXT("冰锥术"), 0.48f, TEXT("冰霜"), 32.00f, 16.00f},
			{TEXT("GlacierVolley"), ELxRuneCategory::Effect, TEXT("寒晶连矢"), TEXT("并列射出五枚可贯穿的冰矢，命中后冻结敌人脚步 2.50 秒。基础消耗 34.00。"),
				2, 34.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::Projectile, TEXT("冰锥术"), TEXT("冰锥术"), 0.90f, TEXT("冰霜"), 34.00f, 32.00f, 5, 1},
			{TEXT("SolarLance"), ELxRuneCategory::Effect, TEXT("日轮光枪"), TEXT("高阶火术，将日焰聚成一道宽阔的贯穿光束。基础消耗 72.00。"),
				3, 72.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::SingleRay, TEXT("火焰射线"), TEXT("火焰射线"), 4.50f, TEXT("火焰"), 22.00f, 24.00f, 1, 0, 2.50f, FVector2D(45.00, 3.50)},
			{TEXT("Worldfire"), ELxRuneCategory::Effect, TEXT("焚天日冕"), TEXT("禁咒，以落点为中心向四周推进一道半径 36.00 米的日冕火浪。基础消耗 240.00。"),
				4, 240.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::ScalingArea, TEXT("火球术"), TEXT("火之领域"), 12.00f, TEXT("火焰"), 22.00f, 24.00f, 1, 0, 36.00f, FVector2D(14.00,1.00), 1.80f},
			{TEXT("HeavenJudgment"), ELxRuneCategory::Effect, TEXT("天罚雷廊"), TEXT("禁咒，将前方战场贯通为一道宽阔雷廊。基础消耗 200.00。"),
				4, 200.00f, 0.00f, EModifier::None, 0.00f, ELxSkillFlowNodeKind::SingleRay, TEXT("雷霆射线"), TEXT("雷霆射线"), 10.00f, TEXT("雷霆"), 22.00f, 24.00f, 1, 0, 2.50f, FVector2D(5.00, 8.00)},
            {TEXT("AreaRadiusI"), ELxRuneCategory::EffectModifier, TEXT("提升范围 I"), TEXT("范围法术作用半径 +25%，魔力消耗 +20%。"),
                1, 0.00f, 0.20f, EModifier::AreaRadius, 0.25f, ELxSkillFlowNodeKind::ScalingArea, nullptr, TEXT("寒霜新星")},
            {TEXT("DamageI"), ELxRuneCategory::DamageModifier, TEXT("伤害强化 I"), TEXT("本段伤害 +20%。"),
				1, 0.00f, 0.00f, EModifier::Damage, 0.20f},
			{TEXT("DamageII"), ELxRuneCategory::DamageModifier, TEXT("伤害强化 II"), TEXT("本段伤害 +45%，魔力消耗 +30%。"),
				2, 0.00f, 0.30f, EModifier::Damage, 0.45f},
			{TEXT("ManaSaverI"), ELxRuneCategory::DamageModifier, TEXT("节流 I"), TEXT("本段魔力充能效率 +20%。"),
				1, 0.00f, 0.00f, EModifier::Economy, 0.20f},
			{TEXT("Fire"), ELxRuneCategory::DamageModifier, TEXT("火焰转换"), TEXT("将 50% 伤害转为火焰，并有 25% 几率灼烧目标，魔力消耗 +2.00。"),
				1, 2.00f, 0.00f, EModifier::Fire, 1.00f},
			{TEXT("ExtraProjectilesI"), ELxRuneCategory::EffectModifier, TEXT("额外投射物 I"), TEXT("发射数量 +1，魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::ExtraProjectiles, 1.00f, ELxSkillFlowNodeKind::Projectile},
			{TEXT("ExtraProjectilesII"), ELxRuneCategory::EffectModifier, TEXT("额外投射物 II"), TEXT("发射数量 +2，玩家的魔力消耗 +43%。"),
				2, 0.00f, 0.45f, EModifier::ExtraProjectiles, 2.00f, ELxSkillFlowNodeKind::Projectile},
			{TEXT("RayWidthI"), ELxRuneCategory::EffectModifier, TEXT("射线增宽 I"), TEXT("射线宽度 +50%，魔力消耗 +20%。"),
				1, 0.00f, 0.20f, EModifier::RayWidth, 0.50f, ELxSkillFlowNodeKind::SingleRay},
			{TEXT("RayWidthII"), ELxRuneCategory::EffectModifier, TEXT("射线增宽 II"), TEXT("射线宽度 +60%，魔力消耗 +45%。"),
				2, 0.00f, 0.45f, EModifier::RayWidth, 0.60f, ELxSkillFlowNodeKind::SingleRay},
			{TEXT("ImpactBurst"), ELxRuneCategory::EffectModifier, TEXT("爆裂扩散"), TEXT("投射物命中时在落点引爆 2.50 米范围，造成该段伤害的 60%，魔力消耗 +25%。"),
				2, 0.00f, 0.25f, EModifier::ImpactBurst, 0.60f, ELxSkillFlowNodeKind::Projectile},
			{TEXT("RayLengthI"), ELxRuneCategory::EffectModifier, TEXT("射线延长 I"), TEXT("射线长度 +25%，魔力消耗 +15%。"),
				1, 0.00f, 0.15f, EModifier::RayLength, 0.25f, ELxSkillFlowNodeKind::SingleRay}
		};
		return Catalog;
	}

	/** 解析存档或草稿引用的稳定技术标识。 */
	const FRuneDefinition* FindRune(FName Id)
	{
		return GetCatalog().FindByPredicate([Id](const FRuneDefinition& Rune) { return Rune.Id == Id; });
	}

	/** 从已确认的项目资源读取技能单元模板，正式流程只带走当前选中的节点。 */
	const ULxSkillFlowNode* LoadTemplate(const FRuneDefinition& Rune)
	{
		const FString Path = FString::Printf(TEXT("/Game/项目内容/功能资产/技能资产/技能资产/%s.%s"), Rune.Template, Rune.Template);
		const ULxSkillFlowAsset* Asset = LoadObject<ULxSkillFlowAsset>(nullptr, *Path);
		if (!Asset) return nullptr;
		const auto* Found = Asset->Nodes.FindByPredicate([&Rune](const ULxSkillFlowNode* Node)
		{
			return Node && Node->Kind == Rune.Kind && Node->GetSkillUnitClass();
		});
		return Found ? Found->Get() : nullptr;
	}

	/** 按玩家界面使用的两位小数生成阶段说明。 */
	FString DescribeStage(const ULxSkillFlowNode& Node, const TCHAR* Element, float Damage, float Mana, bool bFirst)
	{
		FString Shape;
		switch (Node.Kind)
		{
		case ELxSkillFlowNodeKind::Projectile:
			Shape = FString::Printf(TEXT("发射 %d 枚投射物，最远 %.2f 米"),
				Node.Projectile.ProjectileSpec.LaunchCount, Node.Projectile.ProjectileSpec.MaxFlightDistance);
			break;
		case ELxSkillFlowNodeKind::SingleRay:
			Shape = FString::Printf(TEXT("释放射线，宽度为基础的 %.0f%%，长度倍率 %.2f"),
				Node.SingleRay.RaySpec.RayWidthMultiplier * 100.00f, Node.SingleRay.RaySpec.RayLengthMultiplier);
			break;
		case ELxSkillFlowNodeKind::ScalingArea:
			Shape = FString::Printf(TEXT("在%s展开半径 %.2f 米的范围爆发"),
				bFirst ? TEXT("瞄准落点") : TEXT("命中点"), ULxSkillDescriptionLibrary::GetMaximumHitRadius(&Node));
			break;
		default:
			break;
		}
		return FString::Printf(TEXT("%s%s，造成 %.0f%% 攻击力的%s伤害（魔力 %.2f）"),
			bFirst ? TEXT("") : TEXT("上一段首次有效命中后，"), *Shape, Damage * 100.00f,
			Element, Mana);
	}
}

TArray<FLxRuneDisplayData> LxRuneSkill::ListLearned(const TArray<FName>& Learned)
{
	TArray<FLxRuneDisplayData> Result;
	for (const FRuneDefinition& Rune : GetCatalog())
	{
		if (!IsLearnedRune(Rune.Id, Learned)) continue;
		FLxRuneDisplayData& Entry = Result.AddDefaulted_GetRef();
		Entry.Id = Rune.Id;
		Entry.Category = Rune.Category;
		Entry.Name = FText::FromString(Rune.Name);
		Entry.Description = FText::FromString(Rune.Description);
	}
	return Result;
}

void LxRuneSkill::MigrateStarterRunes(TArray<FName>& Learned)
{
	for (const FRuneDefinition& Rune : GetCatalog())
		if (Rune.Tier == 1) Learned.AddUnique(Rune.Id);
}

bool LxRuneSkill::IsKnownRune(FName Id)
{
	return FindRune(Id) != nullptr;
}

bool LxRuneSkill::IsLearnedRune(FName Id, const TArray<FName>& Learned)
{
	const FRuneDefinition* Rune = FindRune(Id);
	return Rune && (Id == TEXT("CinderDart") || Learned.Contains(Id));
}

bool LxRuneSkill::IsEffect(FName Id)
{
	const FRuneDefinition* Rune = FindRune(Id);
	return Rune && Rune->Category == ELxRuneCategory::Effect;
}

bool LxRuneSkill::IsCompatible(FName Modifier, FName Effect)
{
	const FRuneDefinition* Mod = FindRune(Modifier);
	const FRuneDefinition* Base = FindRune(Effect);
	return Mod && Base && Mod->Modifier != EModifier::None && Base->Category == ELxRuneCategory::Effect
		&& (Mod->Kind == Base->Kind || (Mod->Kind == ELxSkillFlowNodeKind::Event
			&& Base->Kind < ELxSkillFlowNodeKind::RuneFlight));
}

bool LxRuneSkill::IsSameModifierFamily(FName First, FName Second)
{
	const FRuneDefinition* A = FindRune(First);
	const FRuneDefinition* B = FindRune(Second);
	return A && B && A->Modifier != EModifier::None && A->Modifier == B->Modifier;
}

bool LxRuneSkill::Validate(const FLxRuneSkillRecipe& Recipe, const TArray<FName>& Learned, bool bRequireName, FText& Error, int32 ModifierLimit)
{
	Error = FText::GetEmpty();
	const FString Name = Recipe.Name.TrimStartAndEnd();
	if (bRequireName && (Name.IsEmpty() || Recipe.Name.Len() > MaxNameLength
		|| Recipe.Name.Contains(TEXT("\n")) || Recipe.Name.Contains(TEXT("\r"))
		|| Recipe.Name.Contains(TEXT("<")) || Recipe.Name.Contains(TEXT(">"))))
	{
		Error = NSLOCTEXT("RuneSkill", "InvalidName", "请输入 1–24 字的技能名称，名称需为单行且不含尖括号。");
		return false;
	}
	if (Recipe.Stages.IsEmpty() || Recipe.Stages.Num() > MaxStages)
	{
		Error = NSLOCTEXT("RuneSkill", "InvalidStageCount", "请放入 1–3 个效果符文。");
		return false;
	}
	for (const FLxRuneSkillStage& Stage : Recipe.Stages)
	{
		if (!IsEffect(Stage.Effect) || !IsLearnedRune(Stage.Effect, Learned) || Stage.Modifiers.Num() > ModifierLimit)
		{
			Error = NSLOCTEXT("RuneSkill", "InvalidEffect", "效果符文未习得，或该阶段的修饰孔位已满。");
			return false;
		}
		const auto Kind = FindRune(Stage.Effect)->Kind;
		if ((Kind == ELxSkillFlowNodeKind::RuneFlight || Kind == ELxSkillFlowNodeKind::RuneHaste || Kind == ELxSkillFlowNodeKind::RuneHeal)
			&& &Stage != &Recipe.Stages.Last())
		{
			Error = FText::FromString(TEXT("飞行、疾行与复苏作用于自身，请放在最后一个阶段。"));
			return false;
		}
		TSet<EModifier> Families;
		for (FName Modifier : Stage.Modifiers)
		{
			if (!IsLearnedRune(Modifier, Learned) || !IsCompatible(Modifier, Stage.Effect)
				|| Families.Contains(FindRune(Modifier)->Modifier))
			{
				Error = NSLOCTEXT("RuneSkill", "InvalidModifier", "修饰符文未习得、与该阶段不兼容，或同功能符文已存在。");
				return false;
			}
			Families.Add(FindRune(Modifier)->Modifier);
		}
	}
	return true;
}

ULxSkillFlowAsset* LxRuneSkill::Compile(UObject* Outer, const FLxRuneSkillRecipe& Recipe, FText& Description, FText& Error,
	const ALxPlayerCharacter* Player)
{
	// 单个效果符文无需调和，组合效果或加装修饰符文时降低 8% 施放负荷。
	const bool bComposite = Recipe.Stages.Num() > 1
		|| (Recipe.Stages.Num() == 1 && !Recipe.Stages[0].Modifiers.IsEmpty());
	const float ManaLoad = Player && Player->GetCharacterRace() == ELxCharacterRaceType::Human && bComposite
		? 0.92f : 1.00f;
	ULxSkillFlowAsset* Flow = NewObject<ULxSkillFlowAsset>(Outer, NAME_None, RF_Transient);
	Flow->ManaCost = 0.00f;
	auto* Entry = NewObject<ULxSkillFlowNode>(Flow);
	Entry->Id = FGuid::NewGuid();
	Flow->Nodes.Add(Entry);

	ULxSkillFlowNode* Previous = Entry;
	TArray<FString> Text;
	for (const FLxRuneSkillStage& Stage : Recipe.Stages)
	{
		const FRuneDefinition& Effect = *FindRune(Stage.Effect);
		const bool bUtility = Effect.Kind >= ELxSkillFlowNodeKind::RuneFlight;
		const ULxSkillFlowNode* Template = bUtility ? nullptr : LoadTemplate(Effect);
		if (!bUtility && !Template)
		{
			Error = FText::Format(NSLOCTEXT("RuneSkill", "MissingTemplate", "找不到「{0}」的技能单元资源。"), FText::FromString(Effect.Name));
			return nullptr;
		}

		auto* Node = Template ? DuplicateObject<ULxSkillFlowNode>(Template, Flow) : NewObject<ULxSkillFlowNode>(Flow);
		Node->Kind = Effect.Kind;
		if (Effect.Kind == ELxSkillFlowNodeKind::RuneFlight) Node->UtilityPower = 6.00f;
		if (Effect.Kind == ELxSkillFlowNodeKind::RuneHeal) Node->UtilityPower = 0.25f;
		if (Effect.Kind == ELxSkillFlowNodeKind::RuneHaste) Node->UtilityPower = 0.35f;
		Node->Id = FGuid::NewGuid();
		Node->Next.Reset();
		Node->Hit.Reset();
		Node->Finished.Reset();
		Node->Lifetime = ELxSkillFlowLifetime::Independent;
		Node->TargetFilter = FLxSkillTargetFilterSpec();
		Node->bOverrideTargetRules = true;
		Node->HitLimit.MaxHitCountPerTarget = 1;
		Node->HitLimit.bCanHitSameTargetAgain = false;
		const bool bFirst = Previous == Entry;
		Node->SpawnLocation = !bFirst ? ELxSkillUnitResultSpawnLocationType::HitLocation
			: Effect.Kind == ELxSkillFlowNodeKind::ScalingArea ? ELxSkillUnitResultSpawnLocationType::AimLocation
			: ELxSkillUnitResultSpawnLocationType::CasterLocation;
		if (Stage.Effect == TEXT("Area") && bFirst) Node->SpawnLocation = ELxSkillUnitResultSpawnLocationType::CasterLocation;
		if (Stage.Effect == TEXT("Area")) Node->RuneKnockbackMetersPerSecond = 3.00f;
		Node->bRuneFreezeOnHit = Stage.Effect == TEXT("GlacierVolley");
		if (bFirst) Previous->Next.Add(Node->Id);
		else
		{
			Previous->bUseFirstValidHit = true;
			Previous->Hit.Add(Node->Id);
		}

		Node->Projectile.ProjectileSpec.FlightSpeed = Effect.Speed;
		Node->Projectile.ProjectileSpec.FlightAcceleration = 0.00f;
		Node->Projectile.ProjectileSpec.MaxFlightDistance = Effect.Distance;
		Node->Projectile.ProjectileSpec.LaunchSpacing = 0.55f;
		Node->Projectile.ProjectileSpec.MaxPierceCount = Effect.Pierce;
		Node->Projectile.ProjectileSpec.LaunchCount = Effect.Count;
		if (Effect.Pierce > 0) Node->HitLimit.MaxTotalHitCount = Effect.Pierce + 1;
		Node->SingleRay.RaySpec.RayLengthMultiplier = Effect.BeamScale.X;
		Node->SingleRay.RaySpec.RayWidthMultiplier = Effect.BeamScale.Y;
		Node->SingleRay.RaySpec.bPassThroughObstacles = false;
		if (Node->Kind == ELxSkillFlowNodeKind::ScalingArea)
		{
			// 保留模板的碰撞和表现，按符文配置缩放最终覆盖半径。
			const float BurstRadiusMeters = Effect.Radius;
			Node->ScalingArea.AreaEffectSpec.Duration = Effect.BurstSeconds;
			if (Effect.Tier >= 4) Node->HitLimit.MaxTotalHitCount = 0;
			const float TemplateRadius = ULxSkillDescriptionLibrary::GetMaximumHitRadius(Node);
			if (TemplateRadius > 0.00f)
				Node->ScalingArea.ScalingAreaEffectSpec.ScaleRatio *= BurstRadiusMeters / TemplateRadius;
		}
		// 以实习魔法师的 20.00 魔力/秒校准设计表中的玩家示例，AI 保留原有配置。
		static const TMap<FName, float> PlayerBaseMana = {{TEXT("Projectile"),30.00f},{TEXT("IceNeedle"),26.00f},{TEXT("FellTree"),13.33f}};
		const float* CalibratedMana = Player ? PlayerBaseMana.Find(Stage.Effect) : nullptr;
		float FlatMana = CalibratedMana ? *CalibratedMana : Effect.FlatMana;
		float PercentMana = 0.00f;
		// 先结算其余修饰的费用，再按节流提高本段充能效率。
		float ManaChargeEfficiency = 1.00f;
		float Damage = Effect.Kind == ELxSkillFlowNodeKind::Projectile ? 0.65f : 1.00f;
		if (Effect.DamageRatio >= 0.00f) Damage = Effect.DamageRatio;
		const FString ElementName = Effect.Element;
		bool bFireConversion = false;
		// 为零时保留原投射物流程，非零时追加独立的命中爆裂节点。
		float ImpactBurstRatio = 0.00f;
		if (Stage.Effect == TEXT("LightningOrb")) Node->ProjectileClass = ALxLightningOrbUnit::StaticClass();

		for (FName Id : Stage.Modifiers)
		{
			const FRuneDefinition& Mod = *FindRune(Id);
			FlatMana += Mod.FlatMana;
			PercentMana += Player && Id == TEXT("ExtraProjectilesII") ? 0.43f : Mod.PercentMana;
			switch (Mod.Modifier)
			{
			case EModifier::ExtraProjectiles:
				Node->Projectile.ProjectileSpec.LaunchCount += FMath::RoundToInt(Mod.Power);
				break;
			case EModifier::UtilityPower:
				Node->UtilityPower *= 1.00f + Mod.Power;
				if (Node->Kind == ELxSkillFlowNodeKind::RuneFell || Node->Kind == ELxSkillFlowNodeKind::RuneMine)
					Node->bEnhancedGather = true;
				break;
			case EModifier::AreaRadius:
                Node->ScalingArea.ScalingAreaEffectSpec.ScaleRatio *= 1.00f + Mod.Power;
                break;
            case EModifier::RayWidth:
				Node->SingleRay.RaySpec.RayWidthMultiplier *= 1.00f + Mod.Power;
				break;
			case EModifier::RayLength:
				Node->SingleRay.RaySpec.RayLengthMultiplier *= 1.00f + Mod.Power;
				break;
			case EModifier::Fire:
				bFireConversion = true;
				break;
			case EModifier::Damage:
				Damage *= 1.00f + Mod.Power;
				break;
			case EModifier::Economy:
				ManaChargeEfficiency += Mod.Power;
				break;
			case EModifier::ImpactBurst:
				ImpactBurstRatio = Mod.Power;
				break;
			default:
				break;
			}
		}

		// 矮人的爆裂回路强化范围、连发、拓宽射线，以及单独结算的命中爆裂。
		if (Player && Player->GetCharacterRace() == ELxCharacterRaceType::Dwarves)
		{
			if (Node->Kind == ELxSkillFlowNodeKind::ScalingArea
				|| (Node->Kind == ELxSkillFlowNodeKind::Projectile && Node->Projectile.ProjectileSpec.LaunchCount > 1)
				|| (Node->Kind == ELxSkillFlowNodeKind::SingleRay && Node->SingleRay.RaySpec.RayWidthMultiplier > Effect.BeamScale.Y))
			{
				Damage *= 1.10f;
			}
			else ImpactBurstRatio *= 1.10f;
		}
		const float ManaBeforeRounding = FlatMana * (1.00f + PercentMana) * ManaLoad / ManaChargeEfficiency;
		const float StageMana = FlatMana == 0.00f ? 0.00f : FMath::RoundToFloat(FMath::Max(0.01f, ManaBeforeRounding) * 100.00f) / 100.00f;
		Flow->ManaCost += StageMana;
		if (bUtility)
		{
			FString Action;
			switch (Effect.Kind)
			{
			case ELxSkillFlowNodeKind::RuneFlight:
			{
				Node->Kind = ELxSkillFlowNodeKind::StartFlight;
				Node->FlightConfig.Speed = Node->UtilityPower;
				Flow->ReleaseType = ELxSkillReleaseType::Toggle;
				Entry->Event = ELxSkillFlowEvent::ToggleOn;
				// 将整套配方原有的六秒消耗折算为每秒维持消耗。
				Flow->ToggleManaPerSecond = Flow->ManaCost / 6.00f;
				auto* Off = NewObject<ULxSkillFlowNode>(Flow);
				Off->Id = FGuid::NewGuid();
				Off->Event = ELxSkillFlowEvent::ToggleOff;
				auto* Stop = NewObject<ULxSkillFlowNode>(Flow);
				Stop->Id = FGuid::NewGuid();
				Stop->Kind = ELxSkillFlowNodeKind::StopFlight;
				Off->Next.Add(Stop->Id);
				Flow->Nodes.Add(Off);
				Flow->Nodes.Add(Stop);
				Action = FString::Printf(TEXT("以 %.2f 米/秒飞行，技能开启期间每秒消耗 %.2f 魔力，再次释放或魔力耗尽时关闭"), Node->UtilityPower, Flow->ToggleManaPerSecond);
				break;
			}
			case ELxSkillFlowNodeKind::RuneHeal:
				Action = FString::Printf(TEXT("恢复自身最大生命值的 %.2f%%"), Node->UtilityPower * 100.00f);
				break;
			case ELxSkillFlowNodeKind::RuneHaste:
				Action = FString::Printf(TEXT("地面移速提升 %.1f%%，持续 %.2f 秒"), Node->UtilityPower * 100.00f, Node->UtilitySeconds);
				break;
			default:
				Action = FString::Printf(TEXT("采集 %.2f 米内的%s，最多获得 %d 份%s"), Node->GatherReach,
					Effect.Kind == ELxSkillFlowNodeKind::RuneFell ? TEXT("树木") : TEXT("矿脉"),
					FMath::RoundToInt(Node->UtilityPower), Effect.Kind == ELxSkillFlowNodeKind::RuneFell ? TEXT("木材") : TEXT("矿石"));
				break;
			}
			if (Node->Kind == ELxSkillFlowNodeKind::StartFlight) Text.Add(FString(Effect.Name) + TEXT(" · ") + (bFirst ? TEXT("") : TEXT("上一段首次有效命中后，")) + Action);
			else Text.Add(FString::Printf(TEXT("%s · %s%s（魔力 %.2f）"), Effect.Name,
				bFirst ? TEXT("") : TEXT("上一段首次有效命中后，"), *Action, StageMana));
			Flow->Nodes.Add(Node);
			Previous = Node;
			continue;
		}
		FLxSkillEntryPackage StageDamage;
		if (Stage.Effect == TEXT("ArcaneArrow")) StageDamage.ShieldDamageMultiplier = 1.50f;
		FLxEntryQuote& Quote = StageDamage.EntryQuotes.AddDefaulted_GetRef();
		const FString DamageTag = ElementName == TEXT("火焰")
			? TEXT("词条.造成伤害.伤害转换.基础伤害转换为火焰伤害")
			: FString(TEXT("词条.造成伤害.战技.")) + ElementName;
		Quote.EntryID = FGameplayTag::RequestGameplayTag(FName(*DamageTag), false);
		if (!Quote.EntryID.IsValid())
		{
			Error = NSLOCTEXT("RuneSkill", "MissingDamage", "技能伤害词条尚未配置。");
			return nullptr;
		}
		Quote.EntryProportion = Damage;
		const bool bSplitDamage = bFireConversion && ElementName != TEXT("火焰");
		if (bSplitDamage)
		{
			Quote.EntryProportion *= 0.50f;
			auto& Fire = StageDamage.EntryQuotes.AddDefaulted_GetRef();
			Fire.EntryID = FGameplayTag::RequestGameplayTag(TEXT("词条.造成伤害.伤害转换.基础伤害转换为火焰伤害"));
			Fire.EntryProportion = Damage * 0.50f;
		}
		Node->EntryPackageIndex = Flow->EntryPackages.Add(StageDamage);
		const FString DamageLabel = bSplitDamage ? ElementName + TEXT(" / 火焰各半") : ElementName;
		Text.Add(FString(Effect.Name) + TEXT(" · ") + DescribeStage(*Node, *DamageLabel, Damage, StageMana, bFirst));
		Flow->Nodes.Add(Node);
		if (bFireConversion || Stage.Effect == TEXT("Worldfire"))
		{
			const bool bWorldfire = Stage.Effect == TEXT("Worldfire");
			FLxSkillElementAbnormalSpec Burn;
			Burn.ProcChance = bWorldfire ? 100.00f : 25.00f;
			Burn.StateTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.燃烧")));
			Burn.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.火焰伤害"));
			Burn.DamagePerTick = bWorldfire ? 12.00f : 4.00f;
			Burn.DamageInterval = 1.00f;
			if (bWorldfire)
				Burn.Buffs.AddDefaulted_GetRef().BuffIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.buff.属性提升效果.日冕熔甲"));
			AppendRuneAbnormal(*Flow, *Node, Burn, bWorldfire ? 6.00f : 4.00f);
			Text.Add(bWorldfire ? TEXT("命中使敌人灼烧并降低 20% 护甲，持续 6.00 秒") : TEXT("火焰转换 · 命中有 25% 几率灼烧，持续 4.00 秒"));
		}
		if (Stage.Effect == TEXT("LightningOrb") || Stage.Effect == TEXT("HeavenJudgment"))
		{
			const bool bCorridor = Stage.Effect == TEXT("HeavenJudgment");
			FLxSkillElementAbnormalSpec Shock;
			Shock.DamageTypeTag = FGameplayTag::RequestGameplayTag(TEXT("通用效果.伤害效果.雷霆伤害"));
			Shock.DamagePerTick = bCorridor ? 12.00f : 4.00f;
			Shock.DamageInterval = bCorridor ? 0.50f : 1.00f;
			AppendRuneAbnormal(*Flow, *Node, Shock, bCorridor ? 2.00f : 3.00f);
			Text.Add(bCorridor ? TEXT("雷廊内命中的敌人承受 4 次持续雷击") : TEXT("穿过的敌人承受 3 次电击"));
		}
		if (Stage.Effect == TEXT("IceNeedle"))
		{
			FLxSkillElementAbnormalSpec Chill;
			Chill.StateTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("角色状态.元素异常状态.寒意")));
			Chill.Buffs.AddDefaulted_GetRef().BuffIDTag = FGameplayTag::RequestGameplayTag(TEXT("物品.buff.属性提升效果.冰针寒意"));
			AppendRuneAbnormal(*Flow, *Node, Chill, 2.00f);
			Text.Add(TEXT("命中施加寒意，降低移动速度，持续 2.00 秒"));
		}
		if (ImpactBurstRatio > 0.00f)
		{
			const auto* AreaTemplate = LoadTemplate(*FindRune(TEXT("Area")));
			if (!AreaTemplate)
			{
				Error = NSLOCTEXT("RuneSkill", "MissingImpactBurstTemplate", "爆裂扩散缺少范围技能单元资源。");
				return nullptr;
			}
			auto* Burst = DuplicateObject<ULxSkillFlowNode>(AreaTemplate, Flow);
			Burst->Id = FGuid::NewGuid();
			Burst->Next.Reset();
			Burst->Hit.Reset();
			Burst->Finished.Reset();
			Burst->Lifetime = ELxSkillFlowLifetime::Independent;
			Burst->SpawnLocation = ELxSkillUnitResultSpawnLocationType::HitLocation;
			Burst->TargetFilter = Node->TargetFilter;
			Burst->HitLimit = Node->HitLimit;
			Burst->HitLimit.MaxTotalHitCount = 0;
			Burst->bOverrideTargetRules = true;
			Burst->bRuneImpactBurst = true;
			Burst->ScalingArea.AreaEffectSpec.Duration = 0.25f;
			const float TemplateRadius = ULxSkillDescriptionLibrary::GetMaximumHitRadius(Burst);
			if (TemplateRadius > 0.00f) Burst->ScalingArea.ScalingAreaEffectSpec.ScaleRatio *= 2.50f / TemplateRadius;
			for (FLxEntryQuote& BurstQuote : StageDamage.EntryQuotes) BurstQuote.EntryProportion *= ImpactBurstRatio;
			Burst->EntryPackageIndex = Flow->EntryPackages.Add(MoveTemp(StageDamage));
			Node->RunePerHitBranches.Add(Burst->Id);
			Node->Hit.Add(Burst->Id);
			Flow->Nodes.Add(Burst);
			Text.Add(TEXT("爆裂扩散 · 投射物命中后在 2.50 米范围内爆炸"));
		}
		Previous = Node;
	}

	Flow->NormalizeManaCosts();
	if (!Flow->Validate(Error)) return nullptr;
	Description = FText::FromString(FString::Join(Text, TEXT("\n")));
	return Flow;
}

UTexture2D* LxRuneSkill::LoadIcon(FName Effect)
{
	const FRuneDefinition* Rune = FindRune(Effect);
	if (!Rune || !Rune->Icon) return nullptr;
	const TCHAR* Directory = FCString::Strcmp(Rune->Icon, TEXT("飞行术图标")) == 0
		? TEXT("/Game/项目内容/美术资产/UI资产/UI图标/技能")
		: TEXT("/Game/项目内容/美术资产/UI资产/道具图标/背包");
	const FString Path = FString::Printf(TEXT("%s/%s.%s"), Directory, Rune->Icon, Rune->Icon);
	return LoadObject<UTexture2D>(nullptr, *Path);
}
