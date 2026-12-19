#include "LxSkillDetailWidget.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/RichTextBlock.h"
#include "Engine/Texture2D.h"
#include "Internationalization/Regex.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "LxARPG/LxSource/Model/Entry/DataType/LxEntryTableConfig.h"
#include "LxARPG/LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Skill/Logic/SkillUnit/LxSkillUnitActor.h"

namespace
{
	/** 统一采用最多两位小数，不显示千位分隔符。 */
	FString Number(double Value)
	{
		FNumberFormattingOptions Options;
		Options.SetMaximumFractionalDigits(2).SetMinimumFractionalDigits(0).SetUseGrouping(false);
		return FText::AsNumber(FMath::IsFinite(Value) ? Value : 0.0, &Options).ToString();
	}
	/** 项目标签末级为中文业务名，不把完整技术路径展示给玩家。 */
	FString TagName(FGameplayTag Tag)
	{
		FString Name = Tag.ToString(); int32 Dot;
		if (Name.FindLastChar(TEXT('.'), Dot)) Name.RightChopInline(Dot + 1);
		return Name;
	}
	/** 获取可视化名称，没有命名的节点使用明确的形态名称。 */
	FString UnitName(const ULxSkillFlowNode* Node)
	{
		const FText Name = Node->GetSkillUnitDisplayName();
		if (!Name.IsEmpty()) return Name.ToString();
		switch (Node->Kind)
		{
		case ELxSkillFlowNodeKind::TameBeast: return TEXT("驯服野兽");
		case ELxSkillFlowNodeKind::RaiseMonster: return TEXT("复活怪物");
		case ELxSkillFlowNodeKind::SummonCompanion: return TEXT("召唤伙伴");
		case ELxSkillFlowNodeKind::CommandSummons: return TEXT("指挥召唤物");
		case ELxSkillFlowNodeKind::StartFlight: return TEXT("自由飞行");
		case ELxSkillFlowNodeKind::StopFlight: return TEXT("停止飞行");
		case ELxSkillFlowNodeKind::Projectile: return TEXT("投射物");
		case ELxSkillFlowNodeKind::Area: return TEXT("范围效果");
		case ELxSkillFlowNodeKind::ScalingArea: return TEXT("缩放范围效果");
		case ELxSkillFlowNodeKind::ElementAbnormalAttach: return TEXT("元素异常");
		default: return TEXT("技能效果");
		}
	}
	/** 根据节点参数描述召唤时间、指令和接收范围，打包后也不依赖编辑器枚举名称。 */
	FString CompanionSkillText(const ULxSkillFlowNode* Node)
	{
		if (Node->Kind == ELxSkillFlowNodeKind::TameBeast)
			return FString::Printf(TEXT("驯服 %.2f 米内选定的野兽"), Node->CompanionRangeMeters);
		if (Node->Kind == ELxSkillFlowNodeKind::RaiseMonster)
			return FString::Printf(TEXT("复活 %.2f 米内选定的怪物，使其成为自己的召唤物"), Node->CompanionRangeMeters);
		if (Node->Kind == ELxSkillFlowNodeKind::SummonCompanion)
			return Node->SummonLifetimeSeconds > 0.00f
				? FString::Printf(TEXT("在身边召唤一名伙伴，持续 %.2f 秒"), Node->SummonLifetimeSeconds)
				: FString(TEXT("在身边召唤一名伙伴，无时间限制"));
		const FString Scope = Node->bCommandAll ? TEXT("命令全部召唤物") : TEXT("命令选中的召唤物");
		switch (Node->SummonOrder)
		{
		case ELxSummonOrder::Follow: return Scope + TEXT("跟随自己");
		case ELxSummonOrder::Guard: return Scope + TEXT("进入守护状态，在自己周围迎敌，敌人远离后回防");
		case ELxSummonOrder::Stay: return Scope + TEXT("原地待命");
		case ELxSummonOrder::MoveTo: return Scope + TEXT("前往指定地点");
		case ELxSummonOrder::Attack: return Scope + TEXT("进入攻击状态，主动寻找并攻击附近敌人");
		case ELxSummonOrder::FightToDeath: return Scope + TEXT("与指定敌人死战");
		case ELxSummonOrder::Detonate:
			if (Node->RequiresSummonTarget()) return Scope + TEXT("接近指定敌人后自爆");
			if (Node->RequiresSummonLocation()) return Scope + TEXT("到达指定地点后自爆");
			return Scope + TEXT("原地自爆");
		default: return TEXT("召唤指令无效");
		}
	}
	/** 从伤害类型和词条引用比例生成技能自身倍率，不读角色属性。 */
	FString DamageText(const ULxSkillFlowAsset* Flow, const ULxSkillFlowNode* Node)
	{
		TArray<FString> Parts;
		if (!Flow->EntryPackages.IsValidIndex(Node->EntryPackageIndex)) return FString();
		for (const FLxEntryQuote& Quote : Flow->EntryPackages[Node->EntryPackageIndex].EntryQuotes)
		{
			const FLxEntryBase* Entry = LxEntryConfig::GetEntryData(Quote.EntryID);
			if (!Entry) { Parts.Add(TEXT("词条数据暂不可用")); continue; }
			if (Entry->EntryType == ELxEntryType::Damage)
			{
				const auto* Damage = static_cast<const FLxEntryDamage*>(Entry);
				Parts.Add(FString::Printf(TEXT("造成相当于%s%%%s的%s"), *Number(Damage->SourceAttributeRatio * Quote.EntryProportion * 100.0),
					*TagName(Damage->SourceAttributeIDTag), *TagName(Damage->DamageTypeTag)));
			}
			else if (!Entry->EntryText.EntryDescribeText.IsEmpty()) Parts.Add(Entry->EntryText.EntryDescribeText.ToString());
		}
		return FString::Join(Parts, TEXT("，"));
	}
	/** 元素异常作为所属子单元的后缀，包含概率、持续时间和周期伤害。 */
	FString AbnormalText(const ULxSkillFlowNode* Node)
	{
		const auto& Params = Node->ElementAbnormalAttach;
		const auto& Spec = Params.AbnormalSpec;
		TArray<FString> States;
		for (FGameplayTag Tag : Spec.StateTags) States.Add(TagName(Tag));
		States.Sort();
		const FString Names = States.IsEmpty() ? UnitName(Node) : FString::Join(States, TEXT("、"));
		const float Chance = FMath::Clamp(Spec.ProcChance, 0.f, 100.f);
		FString Result = Chance >= 100.f ? TEXT("使命中的目标陷入") + Names
			: FString::Printf(TEXT("有%s%%几率使命中的目标陷入%s"), *Number(Chance), *Names);
		if (Params.AttachEffectSpec.Duration > 0.f) Result += TEXT("，持续") + Number(Params.AttachEffectSpec.Duration) + TEXT("秒");
		if (Spec.DamagePerTick > 0.f) Result += TEXT("，期间每") + Number(FMath::Max(.1f, Spec.DamageInterval)) + TEXT("秒受到")
			+ Number(Spec.DamagePerTick) + TEXT("点") + TagName(Spec.DamageTypeTag);
		return Result;
	}
	/** 对配置文本转义后标记数值，避免名称中的符号被富文本解释。 */
	FString Styled(const FString& Text)
	{
		FString Escaped = Text.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;"));
		FRegexMatcher Matcher(FRegexPattern(TEXT("[0-9]+(?:\\.[0-9]+)?%?")), Escaped);
		FString Result; int32 Offset = 0;
		while (Matcher.FindNext())
		{
			Result += Escaped.Mid(Offset, Matcher.GetMatchBeginning() - Offset) + TEXT("<value>") + Matcher.GetCaptureGroup(0) + TEXT("</>");
			Offset = Matcher.GetMatchEnding();
		}
		Result += Escaped.Mid(Offset);
		for (const TCHAR* Word : {TEXT("火焰伤害"), TEXT("燃烧")}) Result.ReplaceInline(Word, *(FString(TEXT("<effect>")) + Word + TEXT("</>")));
		return Result;
	}
}

double ULxSkillDescriptionLibrary::GetCollisionRadius(const UPrimitiveComponent* Component, const FTransform& Transform)
{
	const FVector Center = Transform.GetLocation();
	const FVector Scale = Transform.GetScale3D().GetAbs();
	if (const auto* Sphere = Cast<USphereComponent>(Component))
		return Center.Size() + Sphere->GetUnscaledSphereRadius() * Scale.GetMin();
	if (const auto* Capsule = Cast<UCapsuleComponent>(Component))
	{
		const double Radius = Capsule->GetUnscaledCapsuleRadius() * FMath::Min(Scale.X, Scale.Y);
		const double HalfHeight = FMath::Max(Radius, Capsule->GetUnscaledCapsuleHalfHeight() * Scale.Z);
		const FVector Axis = Transform.GetRotation().GetAxisZ() * (HalfHeight - Radius);
		return FMath::Max((Center + Axis).Size(), (Center - Axis).Size()) + Radius;
	}
	if (const auto* Box = Cast<UBoxComponent>(Component))
	{
		double Radius = 0;
		for (int32 X : {-1, 1}) for (int32 Y : {-1, 1}) for (int32 Z : {-1, 1})
			Radius = FMath::Max(Radius, Transform.TransformPosition(Box->GetUnscaledBoxExtent() * FVector(X, Y, Z)).Size());
		return Radius;
	}
	return 0;
}

float ULxSkillDescriptionLibrary::GetMaximumHitRadius(const ULxSkillFlowNode* Node)
{
	if (!Node || !Node->GetSkillUnitClass()) return 0.f;
	UClass* Class = Node->GetSkillUnitClass();
	TArray<const USceneComponent*> Components;
	AActor::GetActorClassDefaultComponents(Class, Components);
	TMap<const USceneComponent*, const USceneComponent*> Parents;
	for (const USceneComponent* Component : Components) Parents.Add(Component, Component->GetAttachParent());
	// 蓝图模板未实例化挂接，使用SCS连线还原父子层级，并读取子类覆盖后的模板。
	auto* ActualClass = Cast<UBlueprintGeneratedClass>(Class);
	for (UClass* Current = Class; Current; Current = Current->GetSuperClass())
	{
		auto* BlueprintClass = Cast<UBlueprintGeneratedClass>(Current);
		if (!BlueprintClass || !BlueprintClass->SimpleConstructionScript) continue;
		for (USCS_Node* SCSNode : BlueprintClass->SimpleConstructionScript->GetAllNodes())
		{
			auto* Component = Cast<USceneComponent>(SCSNode->GetActualComponentTemplate(ActualClass));
			if (!Component) continue;
			if (!SCSNode->ParentComponentOrVariableName.IsNone())
				Parents.Add(Component, Cast<USceneComponent>(AActor::GetActorClassDefaultComponentByName(Class,
					USceneComponent::StaticClass(), SCSNode->ParentComponentOrVariableName)));
			for (USCS_Node* Child : SCSNode->GetChildNodes())
				if (auto* ChildComponent = Cast<USceneComponent>(Child->GetActualComponentTemplate(ActualClass))) Parents.Add(ChildComponent, Component);
		}
	}
	const auto* Root = Class->GetDefaultObject<AActor>()->GetRootComponent();
	double Radius = 0;
	const float MaximumScale = Node->Kind == ELxSkillFlowNodeKind::ScalingArea
		? FMath::Max(1.f, Node->ScalingArea.ScalingAreaEffectSpec.ScaleRatio) : 1.f;
	for (const USceneComponent* Component : Components)
	{
		const auto* Primitive = Cast<UPrimitiveComponent>(Component);
		if (!Primitive || !Primitive->IsQueryCollisionEnabled()) continue;
		TArray<const USceneComponent*> Chain;
		const USceneComponent* Parent = Component;
		while (Parent && Parent != Root && !Chain.Contains(Parent))
		{
			Chain.Add(Parent); Parent = Parents.FindRef(Parent);
		}
		// 技能生成后会覆盖根变换，采用单位初始缩放；分别计算初始与结束尺寸，绝对缩放不继承父级。
		for (float Scale : {1.f, MaximumScale})
		{
			FTransform Transform(FQuat::Identity, FVector::ZeroVector, FVector(Scale));
			for (int32 Index = Chain.Num() - 1; Index >= 0; --Index)
			{
				const USceneComponent* Part = Chain[Index];
				const FTransform Relative = Part->GetRelativeTransform();
				Transform = Relative * Transform;
				if (Part->IsUsingAbsoluteLocation()) Transform.SetLocation(Relative.GetLocation());
				if (Part->IsUsingAbsoluteRotation()) Transform.SetRotation(Relative.GetRotation());
				if (Part->IsUsingAbsoluteScale()) Transform.SetScale3D(Relative.GetScale3D());
			}
			Radius = FMath::Max(Radius, GetCollisionRadius(Primitive, Transform));
		}
	}
	return FMath::RoundToFloat(Radius) / 100.f;
}

FLxSkillDetailData ULxSkillDescriptionLibrary::DescribeFlow(const ULxSkillFlowAsset* Flow)
{
	FLxSkillDetailData Data;
	if (!Flow) return Data;
	Data.bHasSkill = true;
	Data.ManaText = FText::FromString(Flow->ReleaseType == ELxSkillReleaseType::Toggle
		? TEXT("开启后消耗：") + Number(Flow->ToggleManaPerSecond) + TEXT("魔力/秒，关闭后停止消耗")
		: Flow->ReleaseType == ELxSkillReleaseType::SustainedRelease
		? TEXT("启动消耗：") + Number(Flow->GetManaCostForRelease()) + TEXT("魔力\n持续消耗：") + Number(Flow->GetSustainedManaPerSecond()) + TEXT("魔力/秒")
		: TEXT("魔力消耗：") + Number(Flow->GetManaCostForRelease()));
	TMap<FGuid, const ULxSkillFlowNode*> Nodes;
	for (const ULxSkillFlowNode* Node : Flow->Nodes) if (Node) Nodes.Add(Node->Id, Node);
	TSet<FGuid> Path;
	int32 Visits = 0;
	/** 深度优先保持连线顺序；路径集合防止错误循环，不吞掉分支共享节点。 */
	TFunction<void(const ULxSkillFlowNode*, const FString&)> Visit;
	Visit = [&](const ULxSkillFlowNode* Node, const FString& Source)
	{
		if (!Node || Path.Contains(Node->Id) || ++Visits > 256) return;
		Path.Add(Node->Id);
		const FString Name = UnitName(Node);
		FString Line;
		if (Node->Kind == ELxSkillFlowNodeKind::Projectile)
		{
			const auto& Spec = Node->Projectile.ProjectileSpec;
			const FString Count = Spec.LaunchCount <= 1 ? TEXT("一") : Number(Spec.LaunchCount);
			Line = FString::Printf(TEXT("发射%s枚%s，沿直线%s飞行"), *Count, *Name,
				Spec.FlightAcceleration > 0 ? TEXT("加速") : Spec.FlightAcceleration < 0 ? TEXT("减速") : TEXT(""));
			if (Spec.MaxFlightDistance > 0) Line += TEXT("，最远飞行") + Number(Spec.MaxFlightDistance) + TEXT("米");
		}
		else if (Node->Kind == ELxSkillFlowNodeKind::Area || Node->Kind == ELxSkillFlowNodeKind::ScalingArea)
		{
			Line = TEXT("引发") + Name;
			const float Radius = GetMaximumHitRadius(Node);
			if (Radius > 0) Line += TEXT("，最大影响半径") + Number(Radius) + TEXT("米");
			else Line += TEXT("，命中半径暂不可用");
		}
		else if (Node->IsCompanionControl()) Line = CompanionSkillText(Node);
		else if (Node->Kind == ELxSkillFlowNodeKind::StartFlight)
			Line = TEXT("按下开启飞行，再次按下关闭。前后移动跟随相机方向，可通过抬头和低头控制升降，飞行速度")
				+ Number(Node->FlightConfig.Speed) + TEXT("米/秒。飞行期间可正常释放其他技能，魔力耗尽时自动停止飞行");
		else if (Node->Kind == ELxSkillFlowNodeKind::StopFlight) Line = TEXT("停止飞行并恢复下落或地面移动");
		else if (Node->Kind == ELxSkillFlowNodeKind::ElementAbnormalAttach) Line = AbnormalText(Node);
		else if (Node->Kind != ELxSkillFlowNodeKind::Event) Line = TEXT("触发") + Name;
		if (!Line.IsEmpty())
		{
			if (!Source.IsEmpty()) Line = Source + Line;
			const FString Damage = DamageText(Flow, Node);
			if (!Damage.IsEmpty()) Line += (Node->Kind == ELxSkillFlowNodeKind::Area || Node->Kind == ELxSkillFlowNodeKind::ScalingArea
				? TEXT("，对范围内目标") : TEXT("。命中时")) + Damage;
			// 先附加本子单元的异常，再访问爆炸等后续形态，避免异常被误归到下一段。
			for (const TArray<FGuid>* Links : {&Node->Next, &Node->Hit, &Node->Finished})
				for (const FGuid& Id : *Links)
					if (const auto* Child = Nodes.FindRef(Id); Child && Child->Kind == ELxSkillFlowNodeKind::ElementAbnormalAttach)
					{
						Line += TEXT("。\n") + AbnormalText(Child);
						const FString AbnormalDamage = DamageText(Flow, Child);
						if (!AbnormalDamage.IsEmpty()) Line += TEXT("，异常生效时") + AbnormalDamage;
					}
			Data.Paragraphs.Add(FText::FromString(Line + TEXT("。")));
			Data.Headings.Add(FText::FromString(Name));
		}
		for (const TArray<FGuid>* Links : {&Node->Next, &Node->Hit, &Node->Finished})
			for (const FGuid& Id : *Links)
			{
				const auto* Child = Nodes.FindRef(Id);
				if (Child && Child->Kind == ELxSkillFlowNodeKind::ElementAbnormalAttach && Node->Kind != ELxSkillFlowNodeKind::Event)
				{
					if (Path.Contains(Child->Id)) continue;
					Path.Add(Child->Id);
					for (const TArray<FGuid>* Following : {&Child->Next, &Child->Hit, &Child->Finished})
						for (const FGuid& NextId : *Following) Visit(Nodes.FindRef(NextId), UnitName(Child) + TEXT("命中时，"));
					Path.Remove(Child->Id);
				}
				else Visit(Child, Node->Kind == ELxSkillFlowNodeKind::Event ? FString()
					: Name + (Node->IsCompanionControl() ? TEXT("成功后，") : Links == &Node->Finished ? TEXT("结束时，") : TEXT("命中时，")));
			}
		Path.Remove(Node->Id);
	};
	const ELxSkillFlowEvent EntryEvent = Flow->ReleaseType == ELxSkillReleaseType::Toggle ? ELxSkillFlowEvent::ToggleOn
		: Flow->ReleaseType == ELxSkillReleaseType::SustainedRelease ? ELxSkillFlowEvent::SustainStart
		: Flow->ReleaseType == ELxSkillReleaseType::ChargeRelease ? ELxSkillFlowEvent::ChargeEnd : ELxSkillFlowEvent::Direct;
	for (const ULxSkillFlowNode* Node : Flow->Nodes)
		if (Node && Node->Kind == ELxSkillFlowNodeKind::Event && Node->Event == EntryEvent) Visit(Node, FString());
	if (Data.Paragraphs.IsEmpty()) Data.Paragraphs.Add(FText::FromString(TEXT("暂无可显示的技能效果。")));
	return Data;
}

void ULxSkillDetailWidget::SetSkill(ULxSkillItem* Skill)
{
	SelectedSkill = Skill;
	RefreshDetails();
}

void ULxSkillDetailWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshDetails();
}

void ULxSkillDetailWidget::RefreshDetails()
{
	RequestUIRefresh();
}

FText ULxSkillDetailWidget::GetSkillNameText() const
{
	return Details.bHasSkill ? Details.Name : FText::FromString(TEXT("技能详情"));
}

FText ULxSkillDetailWidget::GetDescriptionText() const
{
	if (!Details.bHasSkill) return FText::FromString(TEXT("点击左侧技能查看详情"));
	TArray<FString> Lines;
	for (const FText& Paragraph : Details.Paragraphs) Lines.Add(TEXT("* ") + Paragraph.ToString());
	return FText::FromString(FString::Join(Lines, TEXT("\n\n")));
}

FText ULxSkillDetailWidget::GetStyledDescriptionText() const
{
	if (!Details.bHasSkill) return FText::FromString(TEXT("选择左侧技能，查看释放方式与效果。"));
	TArray<FString> Sections;
	for (int32 Index = 0; Index < Details.Paragraphs.Num(); ++Index)
	{
		FString Title;
		if (Details.Headings.IsValidIndex(Index))
			Title = TEXT("<heading>") + Details.Headings[Index].ToString().Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;")) + TEXT("</>\n");
		Sections.Add(Title + Styled(Details.Paragraphs[Index].ToString()));
	}
	return FText::FromString(FString::Join(Sections, TEXT("\n\n")));
}

FSlateBrush ULxSkillDetailWidget::GetSkillIconBrush() const
{
	FSlateBrush Brush;
	if (IsValid(SelectedSkill) && Details.bHasSkill)
	{
		Brush.SetResourceObject(SelectedSkill->ItemIcon().LoadSynchronous());
		Brush.ImageSize = FVector2D(88);
	}
	else Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
	return Brush;
}

FText ULxSkillDetailWidget::GetSkillSummaryText() const
{
	if (!IsValid(SelectedSkill) || !Details.bHasSkill) return FText::FromString(TEXT("技能效果与释放信息"));
	const auto* Flow = SelectedSkill->GetSkillItemInformation().SkillFlow.Get();
	if (!Flow) return FText::GetEmpty();
	const FString Release = Flow->ReleaseType == ELxSkillReleaseType::Toggle ? TEXT("开关型技能")
		: Flow->ReleaseType == ELxSkillReleaseType::SustainedRelease ? TEXT("持续释放")
		: Flow->ReleaseType == ELxSkillReleaseType::ChargeRelease ? TEXT("蓄力释放") : TEXT("直接释放");
	return FText::FromString(Release + TEXT("  /  ") + Number(Details.Paragraphs.Num()) + TEXT("项效果"));
}

void ULxSkillDetailWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	Details = FLxSkillDetailData();
	if (IsValid(SelectedSkill) && SelectedSkill->ItemIsValid())
	{
		Details = ULxSkillDescriptionLibrary::DescribeFlow(SelectedSkill->GetSkillItemInformation().SkillFlow);
		Details.bHasSkill = true;
		Details.Name = SelectedSkill->ItemDisplayName();
		if (!SelectedSkill->GetSkillItemInformation().SkillFlow)
		{
			Details.ManaText = FText::FromString(TEXT("魔力消耗：未配置"));
			const FText Description = SelectedSkill->ItemDisplayDescription();
			Details.Paragraphs.Add(Description.IsEmpty() ? FText::FromString(TEXT("暂无技能效果信息。")) : Description);
		}
	}
	if (auto* Text = Cast<URichTextBlock>(GetWidgetFromName(TEXT("技能效果正文")))) Text->SetText(GetStyledDescriptionText());
	OnDetailsUpdated(Details);
}
