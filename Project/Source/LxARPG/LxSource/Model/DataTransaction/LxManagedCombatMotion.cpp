#include "LxARPG/LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "LxManagedAttackModules.h"
#include "LxCharacterMovementManagementComponent.h"
#include "LxCharacterCombatManagementComponent.h"
#include "LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualDefinition.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "LxManagedArrow.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimMontage.h"
#include "Materials/MaterialInterface.h"

bool ULxCharacterCombatManagementComponent::Evade(FVector Direction, FVector Facing, float Seconds,
	float Meters, bool bSide, bool bRecovery)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Direction.ContainsNaN() || Facing.ContainsNaN()
		|| !FMath::IsFinite(Seconds) || !FMath::IsFinite(Meters) || Seconds <= 0.00f || Meters <= 0.00f) return false;
	if (bRecovery && (State.Action == ELxCombatAction::Lower || State.Action == ELxCombatAction::Hurt)) FinishBody(true);
	auto* T = GetTransaction();
	return T && CanAct() && T->PerformDodge(Direction, Facing, Seconds, Meters, bSide);
}

void ULxManagedCombatMotion::Present(const FLxCombatActionSnapshot& State)
{
	auto* Movement = CastChecked<ULxCharacterMovementManagementComponent>(GetOuter());
	auto* Actor = Movement->GetOwner();
	if (!Actor) return;
	if (auto* Hero = Cast<ACharacter>(Actor); Hero && Playing != State.Montage)
	{
		if (Playing) Hero->StopAnimMontage(Playing);
		Playing = State.Montage;
		// 事务动作已交给动作播放器，只有外部独立蒙太奇沿用角色原始入口。
		if (Playing && State.Id.IsValid() && Hero->GetMesh() && Cast<ULxAnimInstanceBase>(Hero->GetMesh()->GetAnimInstance()))
			Playing = nullptr;
		if (Playing) Hero->PlayAnimMontage(Playing);
	}
	if (State.Action != ELxCombatAction::Draw)
	{
		Bow.Reset();
		// 换装或收弓后解除附着，临时网格仍由角色持有，可供下一次搭箭复用。
		if (ArrowMesh)
		{
			ArrowMesh->SetVisibility(false);
			ArrowMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		for (UStaticMeshComponent* String : Strings)
		{
			String->SetVisibility(false);
			String->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		return;
	}
	if (Actor->GetNetMode() == NM_DedicatedServer) return;
	auto* Data = Movement->GetTransaction();
	const auto* Definition = Data ? Data->GetGripDefinition() : nullptr;
	if (!Definition) return;
	RestMeters = Definition->BowRestMeters;
	NockRatio = Definition->BowNockRatio;
	Bow = Data->GetSlotMesh(0);
	if (!Bow.IsValid())
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (auto* Mesh : Meshes)
			if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh() == Definition->Mesh.Get()) { Bow = Mesh; break; }
	}
	if (!Bow.IsValid()) return;
	/** 只创建无碰撞的临时表现，下一次拉弓继续使用。 */
	auto MakeVisual = [Actor](UStaticMesh* Mesh)
	{
		auto* Part = NewObject<UStaticMeshComponent>(Actor, NAME_None, RF_Transient);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		return Part;
	};
	if (!ArrowMesh)
		ArrowMesh = MakeVisual(CastChecked<UStaticMeshComponent>(GetDefault<ALxManagedArrow>()->GetRootComponent())->GetStaticMesh());
	if (Strings.IsEmpty())
		if (auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
			for (int32 Index = 0; Index < 2; ++Index) Strings.Add(MakeVisual(Cylinder));
	// 骨骼刷新可能晚于运动采样。箭和弦以弓为父级，跟随本帧最终的握持和瞄准变换。
	if (ArrowMesh->GetAttachParent() != Bow.Get())
		ArrowMesh->AttachToComponent(Bow.Get(), FAttachmentTransformRules::KeepWorldTransform);
	for (UStaticMeshComponent* String : Strings)
		if (String->GetAttachParent() != Bow.Get())
			String->AttachToComponent(Bow.Get(), FAttachmentTransformRules::KeepWorldTransform);
	if (UStaticMesh* Mesh = ArrowMesh->GetStaticMesh())
	{
		auto* Glow = State.bMagic ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/项目内容/功能资产/技能资产/战技表现/羽箭/羽箭/Materials/魔力箭辉光")) : nullptr;
		for (int32 Index = 0; Index < ArrowMesh->GetNumMaterials(); ++Index)
			ArrowMesh->SetMaterial(Index, Glow ? Glow : Mesh->GetMaterial(Index));
	}
	DrawBow();
}

bool ULxManagedCombatMotion::BowNock(FVector& Position) const
{
	auto* Mesh = Bow.Get();
	if (!Mesh || !Mesh->DoesSocketExist(TEXT("上弦固定点")) || !Mesh->DoesSocketExist(TEXT("下弦固定点"))) return false;
	const auto* T = CastChecked<ULxCharacterMovementManagementComponent>(GetOuter())->GetOwner()->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!T || !T->IsDrawingBow()) return false;
	const FVector Brace = FMath::Lerp(Mesh->GetSocketLocation(TEXT("下弦固定点")), Mesh->GetSocketLocation(TEXT("上弦固定点")), NockRatio);
	const FVector Rest = Mesh->GetComponentTransform().TransformPosition(RestMeters * 100.00);
	Position = Brace + (Brace - Rest).GetSafeNormal() * (0.40 * 100.00 * T->GetBowDraw());
	return true;
}

void ULxManagedCombatMotion::DrawBow()
{
	FVector Nock;
	const bool bShow = BowNock(Nock) && Bow->IsVisible();
	if (ArrowMesh) ArrowMesh->SetVisibility(bShow);
	for (UStaticMeshComponent* String : Strings) String->SetVisibility(bShow);
	if (!bShow || !ArrowMesh || !ArrowMesh->GetStaticMesh()) return;
	const FVector Rest = Bow->GetComponentTransform().TransformPosition(RestMeters * 100.00);
	const FRotator Aim = (Rest - Nock).Rotation();
	ArrowMesh->SetWorldLocationAndRotation(Nock - Aim.Vector() * ArrowMesh->GetStaticMesh()->GetBoundingBox().Min.X, Aim);
	for (int32 Index = 0; Index < Strings.Num(); ++Index)
	{
		const auto Tip = Bow->GetSocketLocation(Index == 0 ? TEXT("上弦固定点") : TEXT("下弦固定点"));
		Strings[Index]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Tip - Nock).ToQuat(),
			(Tip + Nock) * 0.50, FVector(0.006, 0.006, FVector::Distance(Tip, Nock) / 100.00)));
	}
}

void ULxManagedCombatMotion::Shutdown()
{
	if (Playing)
		if (auto* Hero = Cast<ACharacter>(CastChecked<ULxCharacterMovementManagementComponent>(GetOuter())->GetOwner())) Hero->StopAnimMontage(Playing);
	Playing = nullptr;
	if (ArrowMesh) ArrowMesh->DestroyComponent();
	ArrowMesh = nullptr;
	for (UStaticMeshComponent* String : Strings) if (IsValid(String)) String->DestroyComponent();
	Strings.Reset();
	Bow.Reset();
}
