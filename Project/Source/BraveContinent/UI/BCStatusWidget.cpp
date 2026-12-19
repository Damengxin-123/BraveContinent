#include "UI/BCStatusWidget.h"
#include "Character/BCCharacter.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"

void UBCStatusWidget::BindCharacter(ABCCharacter* InCharacter)
{
	if (ObservedCharacter.IsValid()) ObservedCharacter->OnSnapshotChanged.Remove(SnapshotHandle);
	SnapshotHandle.Reset();
	ObservedCharacter = InCharacter;
	if (InCharacter) SnapshotHandle = InCharacter->OnSnapshotChanged.AddUObject(this, &UBCStatusWidget::PresentSnapshot);
	PresentSnapshot(InCharacter ? InCharacter->GetSnapshot() : FBCCharacterSnapshot());
}

void UBCStatusWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetDetailsVisible(bDetailsVisible);
	PresentSnapshot(CurrentSnapshot);
}

void UBCStatusWidget::NativeDestruct()
{
	BindCharacter(nullptr);
	Super::NativeDestruct();
}

void UBCStatusWidget::SetDetailsVisible(bool bVisible)
{
	bDetailsVisible = bVisible;
	// 详细业务数据由独立交互面板展示，HUD 保留常驻资源信息。
	if (DetailBackground) DetailBackground->SetVisibility(ESlateVisibility::Collapsed);
	if (DetailText) DetailText->SetVisibility(ESlateVisibility::Collapsed);
	if (HelpText) HelpText->SetText(FText::FromString(bVisible
		? TEXT("角色面板已打开 · 移动已释放\n点击页签和操作按钮\nTab / Esc 关闭面板")
		: TEXT("WASD 移动 · Shift 冲刺 · 空格跳跃\n鼠标左键 普攻 · 1 / 2 / 3 技能\nE 交互 · F 穿脱主手 · Q 使用药剂\nC 步行 · Tab 角色面板 · R 回到起点")));
}

void UBCStatusWidget::PresentSnapshot(const FBCCharacterSnapshot& Snapshot)
{
	CurrentSnapshot = Snapshot;
	RequestUIRefresh();
}

void UBCStatusWidget::RefreshUIFromSnapshot_Implementation()
{
	Super::RefreshUIFromSnapshot_Implementation();
	const FBCCharacterSnapshot& Snapshot = CurrentSnapshot;
	if (NameText) NameText->SetText(Snapshot.CharacterName.IsEmpty() ? FText::FromString(TEXT("等待角色")) : Snapshot.CharacterName);
	if (ResourceText) ResourceText->SetText(FText::FromString(FString::Printf(
		TEXT("生命  %.2f / %.2f\n法力  %.2f / %.2f\n体力  %.2f / %.2f"),
		Snapshot.Health, Snapshot.MaxHealth, Snapshot.Mana, Snapshot.MaxMana, Snapshot.Stamina, Snapshot.MaxStamina)));
	const FText MotionName = StaticEnum<EBCMotionState>()->GetDisplayNameTextByValue(static_cast<int64>(Snapshot.Motion));
	if (MotionText) MotionText->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %.2f 米/秒%s"),
		*MotionName.ToString(), Snapshot.SpeedMetersPerSecond, Snapshot.bExhausted ? TEXT("\n体力不足，恢复至 20% 后可继续冲刺") : *FString::Printf(TEXT("\n%s"), *Snapshot.InteractionText.ToString()))));
	if (DetailText) DetailText->SetText(FText::FromString(FString::Printf(
		TEXT("角色数据\n位置  %.2f / %.2f / %.2f 米\n速度  %.2f / %.2f 米/秒\n状态  %s\n%s\n%s"),
		Snapshot.PositionMeters.X, Snapshot.PositionMeters.Y, Snapshot.PositionMeters.Z,
		Snapshot.SpeedMetersPerSecond, Snapshot.TargetSpeedMetersPerSecond, *MotionName.ToString(), *Snapshot.ContentText.ToString(), *Snapshot.CombatText.ToString())));
	if (HealthBar) HealthBar->SetPercent(Snapshot.MaxHealth > 0.00f ? Snapshot.Health / Snapshot.MaxHealth : 0.00f);
	if (ManaBar) ManaBar->SetPercent(Snapshot.MaxMana > 0.00f ? Snapshot.Mana / Snapshot.MaxMana : 0.00f);
	if (StaminaBar) StaminaBar->SetPercent(Snapshot.MaxStamina > 0.00f ? Snapshot.Stamina / Snapshot.MaxStamina : 0.00f);
	OnSnapshotPresented(Snapshot);
}
