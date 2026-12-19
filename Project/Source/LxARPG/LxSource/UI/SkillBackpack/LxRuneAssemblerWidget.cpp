#include "LxRuneAssemblerWidget.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/UI/Interaction/LxInteractionUIManager.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"

#include "Blueprint/DragDropOperation.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "LxARPG/LxSource/Model/Skill/DataType/LxSkillFlowAsset.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxRuneSkillCompiler.h"
#include "LxARPG/LxSource/UI/Manager/LxUIManager.h"

void ULxRuneSlotWidget::Configure(ULxRuneAssemblerWidget* InAssembler, FName InRune, const FText& Label,
	const FText& Tip, int32 InStage, int32 InModifier, bool bInDragPreview)
{
	Assembler = InAssembler;
	Rune = InRune;
	Stage = InStage;
	Modifier = InModifier;
	SlotLabel = Label;
	bDragPreview = bInDragPreview;
	// 正式符文接收指针事件，悬浮的拖动影像让出鼠标命中。
	SetVisibility(bDragPreview ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
	SetToolTipText(Tip);
}

TSharedRef<SWidget> ULxRuneSlotWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget && Assembler)
	{
		const bool bInLibrary = Stage == INDEX_NONE;
		const bool bEffect = bInLibrary ? LxRuneSkill::IsEffect(Rune) : Modifier == INDEX_NONE;
		const float Size = bInLibrary ? 69.00f : (bEffect ? 73.00f : 49.00f);
		// 外观只在蓝图类上配置，直接读取类默认对象以兼容已有的控件实例模板。
		const auto* Art = Assembler->GetClass()->GetDefaultObject<ULxRuneAssemblerWidget>();
		UTexture2D* Shell = bEffect
			? (Rune.IsNone() ? Art->EffectSocket.Get() : Art->EffectShell.Get())
			: (Rune.IsNone() ? Art->ModifierSocket.Get() : Art->ModifierShell.Get());
		UTexture2D* Glow = bEffect ? Art->EffectHighlight.Get() : Art->ModifierHighlight.Get();
		UTexture2D* Icon = Art->RuneIcons.FindRef(Rune);
		if (!Icon && !Rune.IsNone()) Icon = LxRuneSkill::LoadIcon(Rune);

		UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
		Content->SetVisibility(ESlateVisibility::Visible);
		USizeBox* TileSize = WidgetTree->ConstructWidget<USizeBox>();
		TileSize->SetWidthOverride(Size);
		TileSize->SetHeightOverride(Size);
		Content->AddChildToVerticalBox(TileSize)->SetHorizontalAlignment(HAlign_Center);
		UOverlay* Layers = WidgetTree->ConstructWidget<UOverlay>();
		TileSize->SetContent(Layers);

		// 用等宽等高的贴图层叠放外壳、内图标和交互高亮。
		const auto AddImage = [this, Layers](UTexture2D* Texture, float ImageSize)
		{
			if (!Texture) return static_cast<UImage*>(nullptr);
			UImage* Image = WidgetTree->ConstructWidget<UImage>();
			FSlateBrush Brush;
			Brush.SetResourceObject(Texture);
			Brush.SetImageSize(FVector2D(ImageSize, ImageSize));
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Image->SetBrush(Brush);
			Image->SetVisibility(ESlateVisibility::HitTestInvisible);
			UOverlaySlot* ImageSlot = Layers->AddChildToOverlay(Image);
			ImageSlot->SetHorizontalAlignment(HAlign_Center);
			ImageSlot->SetVerticalAlignment(VAlign_Center);
			return Image;
		};
		AddImage(Shell, Size);
		AddImage(Icon, Size * (bEffect ? 0.59f : 0.62f));
		HighlightImage = AddImage(Glow, Size);
		if (!bDragPreview)
		{
			UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
			FSlateFontInfo Font = Assembler->RuneSummary ? Assembler->RuneSummary->GetFont() : Text->GetFont();
			Font.Size = bInLibrary || bEffect ? 15.00f : 13.00f;
			Text->SetFont(Font);
			Text->SetText(SlotLabel);
			Text->SetColorAndOpacity(FSlateColor(Rune.IsNone()
				? FLinearColor(0.27f, 0.36f, 0.38f) : FLinearColor(0.07f, 0.14f, 0.17f)));
			Text->SetVisibility(ESlateVisibility::HitTestInvisible);
			Content->AddChildToVerticalBox(Text)->SetHorizontalAlignment(HAlign_Center);
		}
		WidgetTree->RootWidget = Content;
		UpdateColor(false);
	}
	return Super::RebuildWidget();
}

void ULxRuneSlotWidget::UpdateColor(bool bHighlight)
{
	if (!HighlightImage) return;
	const bool bSelected = Assembler && Stage == INDEX_NONE && Assembler->SelectedRune == Rune;
	const bool bModifier = !Rune.IsNone() && !LxRuneSkill::IsEffect(Rune);
	const int32 Target = Stage == INDEX_NONE ? Assembler->ActiveStage : Stage;
	const bool bShowCompatibility = bModifier && Assembler->Draft.Stages.IsValidIndex(Target);
	const bool bActiveEffect = Stage != INDEX_NONE && Modifier == INDEX_NONE && Stage == Assembler->ActiveStage;
	FLinearColor Tint = FLinearColor::White;
	if (bShowCompatibility)
	{
		const bool bCompatible = LxRuneSkill::IsCompatible(Rune, Assembler->Draft.Stages[Target].Effect);
		Tint = bCompatible ? FLinearColor(0.03f, 1.00f, 0.08f) : FLinearColor(1.00f, 0.02f, 0.02f);
	}
	HighlightImage->SetColorAndOpacity(Tint);
	HighlightImage->SetRenderOpacity(bShowCompatibility || bActiveEffect || bHighlight || bSelected ? 1.00f : 0.00f);
}

FReply ULxRuneSlotWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	if (!Assembler) return FReply::Unhandled();
	if (Stage != INDEX_NONE)
	{
		if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			Assembler->RemoveRune(Stage, Modifier);
		else if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Modifier == INDEX_NONE && !Rune.IsNone())
		{
			Assembler->ActiveStage = Stage;
			Assembler->SelectedRune = NAME_None;
			Assembler->RefreshRuneList();
			Assembler->RefreshStages();
		}
		else if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && !Assembler->SelectedRune.IsNone())
			Assembler->PlaceRune(Assembler->SelectedRune, Stage, Modifier);
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	Assembler->SelectRune(Rune);
	if (UPanelWidget* Parent = GetParent())
	{
		for (UWidget* Child : Parent->GetAllChildren())
			if (auto* Tile = Cast<ULxRuneSlotWidget>(Child)) Tile->UpdateColor(false);
	}
	return UWidgetBlueprintLibrary::DetectDragIfPressed(MouseEvent, this, EKeys::LeftMouseButton).NativeReply;
}

void ULxRuneSlotWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& MouseEvent,
	UDragDropOperation*& OutOperation)
{
	if (!Assembler || Stage != INDEX_NONE || Rune.IsNone()) return;
	OutOperation = NewObject<UDragDropOperation>(this);
	OutOperation->Payload = this;
	OutOperation->Pivot = EDragPivot::CenterCenter;
	auto* Visual = CreateWidget<ULxRuneSlotWidget>(GetOwningPlayer());
	if (Visual)
	{
		Visual->Configure(Assembler, Rune, SlotLabel, FText::GetEmpty(), INDEX_NONE, INDEX_NONE, true);
		OutOperation->DefaultDragVisual = Visual;
	}
}

bool ULxRuneSlotWidget::NativeOnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	const auto* Source = Operation ? Cast<ULxRuneSlotWidget>(Operation->Payload) : nullptr;
	const bool bAccept = Stage != INDEX_NONE && Source && Assembler && Source->Assembler == Assembler
		&& Assembler->CanPlaceRune(Source->Rune, Stage, Modifier);
	UpdateColor(bAccept);
	return bAccept;
}

void ULxRuneSlotWidget::NativeOnDragLeave(const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	UpdateColor(false);
	Super::NativeOnDragLeave(Event, Operation);
}

bool ULxRuneSlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
	UpdateColor(false);
	const auto* Source = Operation ? Cast<ULxRuneSlotWidget>(Operation->Payload) : nullptr;
	return Source && Stage != INDEX_NONE && Assembler && Source->Assembler == Assembler
		&& Assembler->PlaceRune(Source->Rune, Stage, Modifier);
}

bool ULxRuneAssemblerWidget::BeginAssembly(ULxCharacterDataTransactionComponent* InBackpack, FGuid EditId)
{
	if (!InBackpack) return false;
	ActiveStage = INDEX_NONE;
	Draft = FLxRuneSkillRecipe();
	if (EditId.IsValid())
	{
		if (!InBackpack->FindRuneRecipe(EditId, Draft)) return false;
		ActiveStage = Draft.Stages.IsEmpty() ? INDEX_NONE : 0;
	}
	Backpack = InBackpack;
	return true;
}

void ULxRuneAssemblerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RuneName->SetText(FText::FromString(Draft.Name));
	RuneName->OnTextChanged.AddUniqueDynamic(this, &ThisClass::ChangeName);
	RuneEffects->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowEffects);
	RuneDamage->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowDamageModifiers);
	RuneModifiers->OnClicked.AddUniqueDynamic(this, &ThisClass::ShowEffectModifiers);
	RuneSeal->OnClicked.AddUniqueDynamic(this, &ThisClass::SealSkill);
	RuneClose->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseUIDisplay);
	if (Backpack)
	{
		Backpack->OnRuneSkillSubmitted.AddUniqueDynamic(this, &ThisClass::OnSkillSubmitted);
		Backpack->OnDataChange.AddUObject(this, &ThisClass::RefreshLearnedRunes);
	}
	RefreshLearnedRunes();
}

void ULxRuneAssemblerWidget::NativeDestruct()
{
	if (Backpack)
	{
		Backpack->OnDataChange.RemoveAll(this);
		Backpack->OnRuneSkillSubmitted.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void ULxRuneAssemblerWidget::CloseUIDisplay()
{
	if (auto* Manager = GetOwningUIManager())
	{
		auto* Interaction = Manager->GetInteractionUIManager();
		if (Interaction && Interaction->IsActiveFunctionPageWidget(this)) Interaction->CloseFunctionPage();
		else Manager->UnmountRoleWindow(this);
	}
	else RemoveFromParent();
}

void ULxRuneAssemblerWidget::ShowEffects()
{
	Category = ELxRuneCategory::Effect;
	RefreshRuneList();
}

void ULxRuneAssemblerWidget::ShowDamageModifiers()
{
	Category = ELxRuneCategory::DamageModifier;
	RefreshRuneList();
}

void ULxRuneAssemblerWidget::ShowEffectModifiers()
{
	Category = ELxRuneCategory::EffectModifier;
	RefreshRuneList();
}

void ULxRuneAssemblerWidget::ChangeName(const FText& Text)
{
	if (PendingRequest.IsValid()) return;
	Draft.Name = Text.ToString();
	RefreshPreview();
}

void ULxRuneAssemblerWidget::SelectRune(FName Rune)
{
	SelectedRune = Rune;
}

const FLxRuneDisplayData* ULxRuneAssemblerWidget::FindLearned(FName Id) const
{
	return Learned.FindByPredicate([Id](const FLxRuneDisplayData& Value) { return Id == Value.Id; });
}

bool ULxRuneAssemblerWidget::CanPlaceRune(FName Rune, int32 Stage, int32 Modifier) const
{
	if (PendingRequest.IsValid() || !FindLearned(Rune) || Stage < 0 || Stage >= LxRuneSkill::MaxStages) return false;
	if (Modifier == INDEX_NONE) return Stage <= Draft.Stages.Num() && LxRuneSkill::IsEffect(Rune);
	return Draft.Stages.IsValidIndex(Stage) && Modifier >= 0 && Modifier < (Backpack ? Backpack->GetRuneModifierLimit() : LxRuneSkill::MaxModifiers)
		&& Modifier <= Draft.Stages[Stage].Modifiers.Num() && LxRuneSkill::IsCompatible(Rune, Draft.Stages[Stage].Effect);
}

bool ULxRuneAssemblerWidget::PlaceRune(FName Rune, int32 Stage, int32 Modifier)
{
	if (!CanPlaceRune(Rune, Stage, Modifier))
	{
		if (RuneError) RuneError->SetText(NSLOCTEXT("RuneSkill", "DropIncompatible", "这个孔位无法装入所选符文。"));
		return false;
	}
	if (Modifier == INDEX_NONE)
	{
		if (Stage == Draft.Stages.Num()) Draft.Stages.AddDefaulted();
		FLxRuneSkillStage& Target = Draft.Stages[Stage];
		Target.Effect = Rune;
		Target.Modifiers.RemoveAll([Rune](FName Existing) { return !LxRuneSkill::IsCompatible(Existing, Rune); });
	}
	else
	{
		TArray<FName>& Modifiers = Draft.Stages[Stage].Modifiers;
		const int32 SameFamily = Modifiers.IndexOfByPredicate([Rune](FName Existing)
		{
			return LxRuneSkill::IsSameModifierFamily(Existing, Rune);
		});
		if (SameFamily != INDEX_NONE) Modifiers[SameFamily] = Rune;
		else if (Modifier == Modifiers.Num()) Modifiers.Add(Rune);
		else Modifiers[Modifier] = Rune;
	}
	ActiveStage = Stage;
	RefreshRuneList();
	RefreshStages();
	return true;
}

bool ULxRuneAssemblerWidget::RemoveRune(int32 Stage, int32 Modifier)
{
	if (PendingRequest.IsValid() || !Draft.Stages.IsValidIndex(Stage)) return false;
	if (Modifier == INDEX_NONE) Draft.Stages.RemoveAt(Stage);
	else
	{
		auto& Modifiers = Draft.Stages[Stage].Modifiers;
		if (!Modifiers.IsValidIndex(Modifier)) return false;
		Modifiers.RemoveAt(Modifier);
	}
	ActiveStage = FMath::Min(Stage, Draft.Stages.Num() - 1);
	RefreshRuneList();
	RefreshStages();
	return true;
}

void ULxRuneAssemblerWidget::RefreshLearnedRunes()
{
	Learned = Backpack ? Backpack->GetLearnedRunes() : TArray<FLxRuneDisplayData>();
	RequestUIRefresh();
}

void ULxRuneAssemblerWidget::RefreshRuneList()
{
	RuneList->ClearChildren();
	RuneEffects->SetIsEnabled(Category != ELxRuneCategory::Effect);
	RuneDamage->SetIsEnabled(Category != ELxRuneCategory::DamageModifier);
	RuneModifiers->SetIsEnabled(Category != ELxRuneCategory::EffectModifier);
	UUniformGridPanel* Grid = NewObject<UUniformGridPanel>(this);
	Grid->SetSlotPadding(FMargin(6.00f, 4.00f, 6.00f, 11.00f));
	Grid->SetMinDesiredSlotWidth(112.00f);
	RuneList->AddChildToVerticalBox(Grid);
	int32 TileIndex = 0;
	for (const FLxRuneDisplayData& Rune : Learned)
	{
		if (Rune.Category != Category
			&& !(Category == ELxRuneCategory::EffectModifier && Rune.Category == ELxRuneCategory::Production)) continue;
		if (auto* TileWidget = CreateSlot(Rune.Id, FText::GetEmpty(), INDEX_NONE, INDEX_NONE))
		{
			auto* GridSlot = Grid->AddChildToUniformGrid(TileWidget, TileIndex / 2, TileIndex % 2);
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Top);
			++TileIndex;
		}
	}
}

ULxRuneSlotWidget* ULxRuneAssemblerWidget::CreateSlot(FName Id, const FText& Fallback, int32 Stage, int32 Modifier)
{
	auto* TileWidget = CreateWidget<ULxRuneSlotWidget>(GetOwningPlayer());
	if (!TileWidget) return nullptr;
	const FLxRuneDisplayData* Data = FindLearned(Id);
	TileWidget->Configure(this, Id, Data ? Data->Name : Fallback,
		Data ? Data->Description : NSLOCTEXT("RuneSkill", "SocketTip", "拖入符文，或先点选左侧符文再点击孔位。"),
		Stage, Modifier);
	return TileWidget;
}

void ULxRuneAssemblerWidget::RefreshStages()
{
	RuneStages->ClearChildren();
	const int32 NumColumns = FMath::Min(Draft.Stages.Num() + 1, LxRuneSkill::MaxStages);
	for (int32 Index = 0; Index < NumColumns; ++Index)
	{
		auto* Column = NewObject<UVerticalBox>(this);
		auto* ColumnWidth = NewObject<USizeBox>(this);
		// 阶段列宽固定，新孔出现时保留已放入符文的位置。
		ColumnWidth->SetWidthOverride(164.00f);
		ColumnWidth->SetContent(Column);
		auto* ColumnSlot = RuneStages->AddChildToHorizontalBox(ColumnWidth);
		ColumnSlot->SetPadding(FMargin(4.00f, 0.00f, 4.00f, 0.00f));
		const FLxRuneSkillStage* Stage = Draft.Stages.IsValidIndex(Index) ? &Draft.Stages[Index] : nullptr;
		const FText AddEffect = NSLOCTEXT("RuneSkill", "AddEffect", "添加效果");
		if (auto* TileWidget = CreateSlot(Stage ? Stage->Effect : NAME_None, AddEffect, Index, INDEX_NONE))
		{
			auto* EffectSlot = Column->AddChildToVerticalBox(TileWidget);
			EffectSlot->SetHorizontalAlignment(HAlign_Center);
			EffectSlot->SetPadding(FMargin(0.00f, 0.00f, 0.00f, 11.00f));
		}
		if (Index + 1 < NumColumns)
		{
			UTextBlock* Arrow = NewObject<UTextBlock>(this);
			FSlateFontInfo Font = RuneSummary ? RuneSummary->GetFont() : Arrow->GetFont();
			Font.Size = 20.00f;
			Arrow->SetFont(Font);
			Arrow->SetText(FText::FromString(TEXT("›")));
			Arrow->SetColorAndOpacity(FSlateColor(FLinearColor(0.53f, 0.38f, 0.17f)));
			Arrow->SetVisibility(ESlateVisibility::HitTestInvisible);
			auto* ArrowSlot = RuneStages->AddChildToHorizontalBox(Arrow);
			ArrowSlot->SetVerticalAlignment(VAlign_Top);
			ArrowSlot->SetPadding(FMargin(2.00f, 19.00f, 2.00f, 0.00f));
		}
		if (!Stage) continue;
		const int32 Limit = Backpack ? Backpack->GetRuneModifierLimit() : LxRuneSkill::MaxModifiers;
		const int32 NumModifiers = FMath::Max(Stage->Modifiers.Num(), FMath::Min(Stage->Modifiers.Num() + 1, Limit));
		for (int32 Modifier = 0; Modifier < NumModifiers; ++Modifier)
		{
			const FName Id = Stage->Modifiers.IsValidIndex(Modifier) ? Stage->Modifiers[Modifier] : NAME_None;
			const FText AddModifier = NSLOCTEXT("RuneSkill", "AddModifier", "添加修饰");
			if (auto* TileWidget = CreateSlot(Id, AddModifier, Index, Modifier))
			{
				auto* ModifierSlot = Column->AddChildToVerticalBox(TileWidget);
				ModifierSlot->SetHorizontalAlignment(HAlign_Center);
				ModifierSlot->SetPadding(FMargin(0.00f, 0.00f, 0.00f, 6.00f));
			}
		}
	}
	CompilePreview();
	RefreshPreview();
}

void ULxRuneAssemblerWidget::CompilePreview()
{
	PreviewDescription = FText::GetEmpty();
	const TArray<FName>& LearnedIds = Backpack->GetRuneBook().Learned;
	const ULxSkillFlowAsset* Flow = LxRuneSkill::Validate(Draft, LearnedIds, false, PreviewError, Backpack->GetRuneModifierLimit())
		? LxRuneSkill::Compile(this, Draft, PreviewDescription, PreviewError, Cast<ALxPlayerCharacter>(GetOwningPlayerPawn())) : nullptr;
	bPreviewValid = Flow != nullptr;
	PreviewMana = Flow ? Flow->GetManaCostForRelease() : 0.00f;
	if (Draft.Stages.IsEmpty())
		PreviewDescription = NSLOCTEXT("RuneSkill", "EmptyPreview", "放入第一个效果符文以查看技能说明。");
}

void ULxRuneAssemblerWidget::RefreshPreview()
{
	FText Error = PreviewError;
	const bool bReady = bPreviewValid && LxRuneSkill::Validate(Draft, Backpack->GetRuneBook().Learned, true, Error, Backpack->GetRuneModifierLimit());
	RuneSummary->SetText(PreviewDescription);
	const int32 Cost = Backpack->CrystalCost(Draft);
	const int64 Balance = Backpack->CrystalBalance();
	RuneMana->SetText(FText::FromString(FString::Printf(TEXT("施放魔力 %.2f    封装水晶 %d    持有 %lld"), PreviewMana, Cost, Balance)));
	RuneError->SetText(PendingRequest.IsValid() ? NSLOCTEXT("RuneSkill", "PendingSeal", "正在封装…")
		: (Draft.Stages.IsEmpty() || Draft.Name.IsEmpty() ? FText::GetEmpty() : Error));
	if (bReady && Balance < Cost && !PendingRequest.IsValid())
		RuneError->SetText(FText::FromString(TEXT("符文水晶不足。")));
	RuneSeal->SetIsEnabled(bReady && Balance >= Cost && !PendingRequest.IsValid());
	OnDraftChanged(Draft, PreviewDescription, PreviewMana);
}

void ULxRuneAssemblerWidget::SealSkill()
{
	if (!Backpack || PendingRequest.IsValid() || !RuneSeal || !RuneSeal->GetIsEnabled()) return;
	PendingRequest = FGuid::NewGuid();
	RuneName->SetIsReadOnly(true);
	RefreshPreview();
	if (!Backpack->RequestRuneSkill(Draft, PendingRequest))
		OnSkillSubmitted(PendingRequest, NSLOCTEXT("RuneSkill", "SubmitUnavailable", "角色尚未准备好。"));
}

void ULxRuneAssemblerWidget::OnSkillSubmitted(FGuid RequestId, const FText& Error)
{
	if (RequestId != PendingRequest) return;
	PendingRequest.Invalidate();
	RuneName->SetIsReadOnly(false);
	if (Error.IsEmpty())
	{
		CloseUIDisplay();
		return;
	}
	RefreshPreview();
	RuneError->SetText(Error);
}

void ULxRuneAssemblerWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	if (!Backpack) return;
	RefreshRuneList();
	RefreshStages();
}
