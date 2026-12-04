#include "LxEquipmentVisualComponent.h"
#include "LxSource/World/Audio/LxGameplayAudioComponent.h"
#include "LxWeaponActor.h"
#include "LxBowArrow.h"
#include "LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxSource/Model/PlayerControl/Logic/LxPlayerAimModule.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/RootMotionSource.h"
#include "LxSource/Model/Skill/Logic/SkillUnit/LxBattleSkillUnits.h"
#include "LxSource/Model/Animation/DataType/LxMotionSet.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectProcessComponent.h"
#include "LxSource/Model/Effect/Logic/LxCharacterEffectTransferComponent.h"
#include "LxSource/Player/AnimInstance/LxAnimInstanceBase.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillFlowExecution.h"
#include "LxSource/Model/Skill/Logic/Skill/LxSkillCastComponent.h"
#include "LxSource/Model/Item/DataType/Skill/LxSkillItem.h"
#include "LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "LxARPG/LxSource/Model/BehaviorControl/LxCharacterBehaviorControlComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "LxARPG/LxSource/Model/Item/Logic/LxCharacterEquipmentComponent.h"
#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxSkillBackpackComponent.h"
#include "LxARPG/LxSource/Model/Combat/Logic/LxCharacterCombatComponent.h"
#include "LxARPG/LxSource/Model/CloseCombat/Logic/LxCharacterCloseCombatComponent.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxCharacterAnimationProcessComponent.h"
#include "LxARPG/LxSource/Model/DataTransfer/LxCharacterDataTransferComponent.h"
#include "LxARPG/LxSource/Model/Tags/LxGameplayTags.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "ReferenceSkeleton.h"
#include "Kismet/GameplayStatics.h"
#include "LxARPG/LxSource/World/InteractionObjects/LxBreakableComponent.h"
#include "LxARPG/LxSource/Model/Attribute/Logic/LxCharacterAttributeComponent.h"

ULxEquipmentVisualComponent::ULxEquipmentVisualComponent()
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Game/项目内容/功能资产/技能资产/战技表现/羽箭/羽箭/Materials/魔力箭辉光"));
    MagicArrowMaterial = Glow.Object;
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    SetIsReplicatedByDefault(true);
}

void ULxEquipmentVisualComponent::BeginPlay()
{
    Super::BeginPlay();
    Character = Cast<ALxBaseCharacter>(GetOwner());
    if (!Character) return;
    AddTickPrerequisiteComponent(Character->GetMesh());
    Character->GetCharacterAnimationProcessComponent()->OnAnimationEvent.AddUObject(this, &ThisClass::HandleAnimation);
    Character->GetCharacterBehaviorControlComponent()->OnCombatStanceChanged.AddUObject(this, &ThisClass::RefreshWeaponStance);
    if (Character->HasAuthority() && Character->GetCharacterEffectProcessComponent())
        Character->GetCharacterEffectProcessComponent()->OnCharacterDamageReceived.AddUniqueDynamic(this, &ThisClass::OnBodyDamaged);
    RefreshEquipment();
}

void ULxEquipmentVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopAction();
    if (Character && Character->GetCharacterEffectProcessComponent())
        Character->GetCharacterEffectProcessComponent()->OnCharacterDamageReceived.RemoveDynamic(this, &ThisClass::OnBodyDamaged);
    if (Equipment) Equipment->OnDataChange.RemoveAll(this);
    if (Character)
    {
        Character->GetCharacterAnimationProcessComponent()->OnAnimationEvent.RemoveAll(this);
        Character->GetCharacterBehaviorControlComponent()->OnCombatStanceChanged.RemoveAll(this);
    }
    if (IsValid(PrimaryWeapon)) PrimaryWeapon->Destroy();
    PrimaryWeapon = nullptr;
    for (const auto& String : BowStrings) if (IsValid(String.Get())) String->DestroyComponent();
    BowStrings.Reset();
    if (NockedArrow) NockedArrow->DestroyComponent();
    NockedArrow = nullptr;
    Super::EndPlay(Reason);
}

UStaticMeshComponent* ULxEquipmentVisualComponent::GetSlotMesh(int32 Index) const
{
    return Meshes.FindRef(Index).Get();
}

bool ULxEquipmentVisualComponent::HasShield() const
{
    const auto* Definition = Definitions.FindRef(1).Get();
    return Definition && Definition->Use == ELxEquipmentUse::Shield;
}

bool ULxEquipmentVisualComponent::HasMeleeWeapon() const
{
    const auto* Definition = Definitions.FindRef(0).Get();
    return Definition && Definition->Use == ELxEquipmentUse::Melee;
}

bool ULxEquipmentVisualComponent::IsBasicAttackSkill(FGameplayTag Skill) const
{
    return MainItem && MainItem->GetBasicAttackSkills().Contains(Skill);
}

bool ULxEquipmentVisualComponent::SupportsPunch() const
{
    const auto* Owner = Cast<ALxBaseCharacter>(GetOwner());
    const auto* Set = Owner ? Owner->GetCharacterAnimationProcessComponent()->GetActiveMotionSet() : nullptr;
    return !MainItem && Set && Set->BodyActions.FindRef(ELxCharacterMotionType::LeftPunch)
        && Set->BodyActions.FindRef(ELxCharacterMotionType::RightPunch);
}

bool ULxEquipmentVisualComponent::IsBodyActionBusy() const
{
    return BowStart >= 0.00 || BodyMotion == ELxCharacterMotionType::RangedAttack || BodyMotion == ELxCharacterMotionType::LeftPunch || BodyMotion == ELxCharacterMotionType::RightPunch
        || LxCharacterMotion::IsDodge(BodyMotion) || BodyMotion == ELxCharacterMotionType::UseConsumable;
}

FName ULxEquipmentVisualComponent::FistBone() const
{
    return BodyMotion == ELxCharacterMotionType::RightPunch ? TEXT("hand_r") : TEXT("hand_l");
}

bool ULxEquipmentVisualComponent::CanStartConsumableAction() const
{
    return Character && Character->HasAuthority() && !ActionId.IsValid()
        && Character->GetCharacterAttributeComponent()->IsCharacterAlive()
        && Character->GetSkillCastComponent()->IsSkillCastIdle()
        && Character->GetCharacterCloseCombatComponent()->IsCloseCombatIdle()
        && !Character->GetCharacterBehaviorControlComponent()->GetCurrentActionMotionSignal().CastId.IsValid();
}

void ULxEquipmentVisualComponent::StartConsumableAction()
{
    if (!CanStartConsumableAction()) return;
    BodyMotion = ELxCharacterMotionType::UseConsumable;
    const auto* Set = Character->GetCharacterAnimationProcessComponent()->GetActiveMotionSet();
    const auto Clip = Set ? Set->BodyActions.FindRef(BodyMotion) : nullptr;
    ConsumableActionTimeoutSeconds = Clip && Clip->GetSkeleton() == Set->Skeleton ? Clip->GetPlayLength() + 0.25 : 0.75;
    ActionStart = GetWorld()->GetTimeSeconds();
    ActionId = FGuid::NewGuid();
    ActionSkill = FGameplayTag();
    Character->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(ActionId, ActionSkill, BodyMotion);
}

bool ULxEquipmentVisualComponent::StartBodyAction(ELxCharacterMotionType Motion)
{
    const auto* Set = Character ? Character->GetCharacterAnimationProcessComponent()->GetActiveMotionSet() : nullptr;
    const auto Clip = Set ? Set->BodyActions.FindRef(Motion) : nullptr;
    if (!Clip || Clip->GetSkeleton() != Set->Skeleton || ActionId.IsValid()
        || !Character->GetCharacterAttributeComponent()->IsCharacterAlive()
        || !Character->GetSkillCastComponent()->IsSkillCastIdle()
        || !Character->GetCharacterCloseCombatComponent()->IsCloseCombatIdle()
        || Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal().CastId.IsValid()) return false;
    const auto* Movement = Character->GetCharacterMovement();
    // 跳跃和下落复用上半身攻击，后撤仍需要地面支撑。
    if (Motion != ELxCharacterMotionType::Hurt && !Movement->IsMovingOnGround()
        && !(LxCharacterMotion::IsAttack(Motion) && Movement->IsFalling())) return false;
    BodyMotion = Motion;
    ActionStart = GetWorld()->GetTimeSeconds();
    ActionSkill = FGameplayTag();
    ActionId = FGuid::NewGuid();
    HitActors.Reset();
    Character->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(ActionId, ActionSkill, Motion);
    return true;
}

void ULxEquipmentVisualComponent::OnBodyDamaged(const FLxDamageReceiveResult& Damage, AActor* Attacker)
{
    if (!Damage.bIgnoredDamage && Damage.GetTotalDamageValue() > 0.0f) StartBodyAction(ELxCharacterMotionType::Hurt);
}

void ULxEquipmentVisualComponent::Dodge()
{
    ServerDodge();
}

void ULxEquipmentVisualComponent::ServerDodge_Implementation()
{
    if (Character) TryDodgeInDirection(-Character->GetActorForwardVector());
}

bool ULxEquipmentVisualComponent::TryDodgeInDirection(const FVector& WorldDirection, float TravelSeconds,
    bool bAllowDefensiveRecovery, float DistanceMeters)
{
    const FVector Direction = WorldDirection.GetSafeNormal2D();
    if (Direction.IsNearlyZero()) return false;
    const float Factor = BeginDirectionalDodge(ELxCharacterMotionType::Backstep, bAllowDefensiveRecovery);
    if (Factor <= 0.00f) return false;
    // 保留闪避动画，前移或侧移的实际位移由胶囊扫掠处理。
    DistanceMeters = FMath::Max(DistanceMeters, 0.01f);
    TravelSeconds = FMath::Max(TravelSeconds, 0.01f);
    auto Force = MakeShared<FRootMotionSource_ConstantForce>();
    Force->InstanceName = TEXT("后撤闪避");
    Force->Priority = 500;
    Force->Duration = TravelSeconds;
    Force->AccumulateMode = ERootMotionAccumulateMode::Override;
    Force->Force = Direction * (DistanceMeters * Factor * 100.0f / TravelSeconds);
    Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    Force->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
    DodgeSource = Character->GetCharacterMovement()->ApplyRootMotionSource(Force);
    return true;
}

float ULxEquipmentVisualComponent::BeginDirectionalDodge(ELxCharacterMotionType Motion, bool bAllowDefensiveRecovery)
{
    if (!Character || !Character->HasAuthority()) return 0.00f;
    const auto* Restriction = Character->FindComponentByClass<ULxSkillMovementRestriction>();
    const float Factor = Restriction ? FMath::Clamp(Restriction->GetFactor(), 0.00f, 1.00f) : 1.00f;
    if (Factor <= KINDA_SMALL_NUMBER) return 0.00f;
    // AI 躲避已确认的危险时可结束普通受击或收盾过渡。
    if (bAllowDefensiveRecovery && (bLowering || BodyMotion == ELxCharacterMotionType::Hurt))
        StopAction(false);
    return StartBodyAction(Motion) ? Factor : 0.00f;
}

bool ULxEquipmentVisualComponent::TrySideHop(const FVector& EnemyFacing, const FVector& PreferredExit,
    float TravelSeconds, float DistanceMeters)
{
    if (!Character) return false;
    FVector Facing = EnemyFacing.GetSafeNormal2D();
    if (Facing.IsNearlyZero()) Facing = Character->GetActorForwardVector().GetSafeNormal2D();
    if (Facing.IsNearlyZero()) return false;
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Facing);
    const bool bLeft = FVector::DotProduct(Right, PreferredExit) < 0.00;
    const FVector Side = bLeft ? -Right : Right;
    ELxCharacterMotionType Motion = bLeft ? ELxCharacterMotionType::SideHopLeft : ELxCharacterMotionType::SideHopRight;
    const auto* Set = Character->GetCharacterAnimationProcessComponent()->GetActiveMotionSet();
    if (!Set || !Set->BodyActions.FindRef(Motion)) Motion = ELxCharacterMotionType::Backstep;

    const float Factor = BeginDirectionalDodge(Motion, true);
    if (Factor <= 0.00f) return false;

    auto* Behavior = Character->GetCharacterBehaviorControlComponent();
    Behavior->StopActiveMovement();
    Behavior->SetDesiredFacingDirection(Facing);
    Behavior->AddFacingControlRequest();
    bSideHopFacingRequest = true;
    Character->SetActorRotation(Facing.Rotation());

    // 跳跃根运动沿敌人方向的垂线前进，胶囊仍沿真实弧线处理障碍与落地。
    constexpr float CentimetersPerMeter = 100.00f;
    constexpr float HopHeightMeters = 0.24f;
    auto Force = MakeShared<FRootMotionSource_JumpForce>();
    Force->InstanceName = TEXT("侧跳闪避");
    Force->Priority = 500;
    Force->Rotation = Side.Rotation();
    Force->Duration = FMath::Max(TravelSeconds, 0.10f);
    Force->Distance = FMath::Max(DistanceMeters, 0.01f) * Factor * CentimetersPerMeter;
    Force->Height = HopHeightMeters * CentimetersPerMeter;
    Force->AccumulateMode = ERootMotionAccumulateMode::Override;
    Force->Settings.SetFlag(ERootMotionSourceSettingsFlags::UseSensitiveLiftoffCheck);
    Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    Force->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
    DodgeSource = Character->GetCharacterMovement()->ApplyRootMotionSource(Force);
    return true;
}

void ULxEquipmentVisualComponent::CancelInstantAction(FGuid CastId)
{
    if (!Character || !Character->HasAuthority() || !CastId.IsValid()) return;
    if (ActionId == CastId)
    {
        StopAction();
        return;
    }
    auto* Casting = Character->GetSkillCastComponent();
    if (Casting && Casting->GetHeldAnimationCastId() == CastId) Casting->CancelCurrentSkillRelease();
}

bool ULxEquipmentVisualComponent::CanAim() const
{
    const auto* Definition = Definitions.FindRef(0).Get();
    return Definition && Definition->Use == ELxEquipmentUse::Staff && !HasShield();
}

ULxCharacterAnchorPointComponent* ULxEquipmentVisualComponent::GetWeaponReleasePoint() const
{
    return IsValid(PrimaryWeapon) ? PrimaryWeapon->ReleasePoint.Get() : nullptr;
}

bool ULxEquipmentVisualComponent::TryGetStaffTip(FName TipSocket, FVector& OutLocation) const
{
    const auto* Definition = Definitions.FindRef(0).Get();
    const auto* Mesh = GetSlotMesh(0);
    if (!Definition || Definition->Use != ELxEquipmentUse::Staff || !Mesh || !Mesh->GetStaticMesh()) return false;
    if (!TipSocket.IsNone() && Mesh->DoesSocketExist(TipSocket))
    {
        OutLocation = Mesh->GetSocketLocation(TipSocket);
        return true;
    }
    if (const auto* Point = GetWeaponReleasePoint())
    {
        OutLocation = Point->GetComponentLocation();
        return true;
    }
    const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
    FVector Tip = Box.GetCenter();
    const int32 Axis = Box.GetExtent().GetAbsMax() == Box.GetExtent().Z ? 2 :
        (Box.GetExtent().X > Box.GetExtent().Y ? 0 : 1);
    Tip[Axis] = Box.Max[Axis];
    OutLocation = Mesh->GetComponentTransform().TransformPosition(Tip);
    return true;
}

FName ULxEquipmentVisualComponent::ResolveGripSocket(int32 Index, const ULxEquipmentVisualDefinition& Definition) const
{
    const bool bOffHand = Index == 1;
    const FName Socket = Definition.Socket.IsNone() ? FName(bOffHand ? TEXT("左手挂点") : TEXT("右手挂点")) : Definition.Socket;
    return Character->GetMesh()->DoesSocketExist(Socket) ? Socket : FName(bOffHand ? TEXT("hand_l") : TEXT("hand_r"));
}

FTransform ULxEquipmentVisualComponent::MakeBackCarryTransform(const UStaticMeshComponent& Visual,
    const ULxEquipmentVisualDefinition& Definition, const FTransform& SpineReference, bool bShield) const
{
    const FBox Bounds = Visual.GetStaticMesh()->GetBoundingBox();
    const FVector Extent = Bounds.GetExtent() * Definition.Scale.GetAbs();
    int32 CarryAxis = 0;
    for (int32 Axis = 1; Axis < 3; ++Axis)
        if (bShield ? Extent[Axis] < Extent[CarryAxis] : Extent[Axis] > Extent[CarryAxis]) CarryAxis = Axis;
    FVector ModelAxis = FVector::ZeroVector;
    ModelAxis[CarryAxis] = 1.0;
    const FVector CarryDirection = bShield ? -FVector::ForwardVector : FVector(0.00, -0.40, 1.00).GetSafeNormal();
    const FQuat ActorToMesh = Character->GetMesh()->GetComponentQuat().Inverse() * Character->GetActorQuat();
    const FQuat Rotation = ActorToMesh * FQuat::FindBetweenNormals(ModelAxis, CarryDirection);
    const FVector OffsetMeters = bShield ? FVector(MainItem ? -0.37 : -0.24, 0.00, 0.14) : FVector(-0.21, 0.09, 0.18);
    const FVector Center = SpineReference.GetLocation() + ActorToMesh.RotateVector(OffsetMeters * 100.0);
    const FVector Origin = Center - Rotation.RotateVector(Bounds.GetCenter() * Definition.Scale);
    return FTransform(Rotation, Origin, Definition.Scale).GetRelativeTransform(SpineReference);
}

void ULxEquipmentVisualComponent::RefreshWeaponStance()
{
    if (!Character) return;
    auto* Body = Character->GetMesh();
    const auto* MeshAsset = Body->GetSkeletalMeshAsset();
    if (!MeshAsset) return;
    const bool bCombat = BowStart >= 0.00 || Character->GetCharacterBehaviorControlComponent()->IsCombatStanceActive();
    static const FName BackBone(TEXT("spine_03"));
    const FReferenceSkeleton& Reference = MeshAsset->GetRefSkeleton();
    const int32 BackBoneIndex = Reference.FindBoneIndex(BackBone);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const auto* Definition = Definitions.FindRef(Index).Get();
        auto* Visual = GetSlotMesh(Index);
        if (!Definition || !Visual || (Index == 0 ? !MainItem : Definition->Use != ELxEquipmentUse::Shield)) continue;
        auto* Attachment = Index == 0 && IsValid(PrimaryWeapon) ? PrimaryWeapon->GetRootComponent() : Visual;

        FName Socket = ResolveGripSocket(Index, *Definition);
        FTransform Transform(Definition->Rotation, Definition->OffsetMeters * 100.0, Definition->Scale);
        if (!bCombat && !Definition->StowedSocket.IsNone() && Body->DoesSocketExist(Definition->StowedSocket))
        {
            Socket = Definition->StowedSocket;
            Transform = FTransform(Definition->StowedRotation, Definition->StowedOffsetMeters * 100.0, Definition->Scale);
        }
        else if (!bCombat && BackBoneIndex != INDEX_NONE && Visual->GetStaticMesh())
        {
            Socket = BackBone;
            Transform = MakeBackCarryTransform(*Visual, *Definition, Reference.GetBoneAbsoluteTransform(BackBoneIndex), Index == 1);
        }
        if (Attachment->GetAttachSocketName() != Socket || Attachment->GetAttachParent() != Body)
            Attachment->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, Socket);
        Attachment->SetRelativeTransform(Transform);
    }
}

UStaticMeshComponent* ULxEquipmentVisualComponent::CreateSlotVisual(int32 Index, const ULxEquipmentVisualDefinition& Definition,
    const TSoftObjectPtr<UStaticMesh>& AssetMesh)
{
    const FName Socket = ResolveGripSocket(Index, Definition);
    auto* Body = Character->GetMesh();
    const FTransform Grip(Definition.Rotation, Definition.OffsetMeters * 100.0, Definition.Scale);
    if (Index == 0 && Definition.WeaponClass)
    {
        FActorSpawnParameters Params;
        Params.Owner = Character;
        Params.Instigator = Character;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        PrimaryWeapon = GetWorld()->SpawnActor<ALxWeaponActor>(Definition.WeaponClass, Grip * Body->GetSocketTransform(Socket), Params);
        if (IsValid(PrimaryWeapon))
        {
            PrimaryWeapon->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, Socket);
            PrimaryWeapon->SetActorRelativeTransform(Grip);
            if (UStaticMesh* ConfiguredMesh = AssetMesh.LoadSynchronous())
            {
                PrimaryWeapon->WeaponMesh->SetStaticMesh(ConfiguredMesh);
            }
            else if (!PrimaryWeapon->WeaponMesh->GetStaticMesh())
            {
                // 只有释放点的武器子类可继续沿用持有配置中的模型。
                PrimaryWeapon->WeaponMesh->SetStaticMesh(Definition.Mesh.LoadSynchronous());
            }
            return PrimaryWeapon->WeaponMesh;
        }
    }

    UStaticMesh* Asset = AssetMesh.IsNull() ? Definition.Mesh.LoadSynchronous() : AssetMesh.LoadSynchronous();
    if (!Asset) return nullptr;
    auto* Visual = NewObject<UStaticMeshComponent>(Character);
    Visual->SetStaticMesh(Asset);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetGenerateOverlapEvents(false);
    Visual->SetupAttachment(Body, Socket);
    Visual->SetRelativeTransform(Grip);
    Visual->RegisterComponent();
    return Visual;
}

void ULxEquipmentVisualComponent::RefreshEquipment()
{
    if (!Character) Character = Cast<ALxBaseCharacter>(GetOwner());
    if (!Character) return;
    if (!Equipment)
    {
        Equipment = Character->GetCharacterEquipmentComponent();
        if (!Equipment) return;
        Equipment->OnDataChange.AddUObject(this, &ThisClass::RefreshEquipment);
    }
    const auto& Slots = Equipment->GetEquipmentSlots();
    for (int32 Index = 0; Index < Slots.Num(); ++Index)
    {
        ULxEquipment* Item = Slots[Index] ? Cast<ULxEquipment>(Slots[Index]->GetItem()) : nullptr;
        const FLxEquipmentInformation ItemInfo = Item ? Item->EquipmentInformation() : FLxEquipmentInformation();
        auto* Definition = ItemInfo.VisualDefinition.LoadSynchronous();
        const TSoftObjectPtr<UStaticMesh>& AssetMesh = ItemInfo.ResolvedAssetMesh;
        if (Definitions.FindRef(Index) == Definition && AssetMeshes.FindRef(Index) == AssetMesh
            && (Index != 0 || Item == MainItem)) continue;
        if (Index < 2) StopAction();
        if (Index == 0)
        {
            MainItem = Item;
            Combo = 0;
        }
        if (Index == 0 && WeaponBox) { WeaponBox->DestroyComponent(); WeaponBox = nullptr; }
        if (Index == 1 && ShieldBox) { ShieldBox->DestroyComponent(); ShieldBox = nullptr; }
        if (Index == 0 && IsValid(PrimaryWeapon))
        {
            PrimaryWeapon->Destroy();
            PrimaryWeapon = nullptr;
        }
        else if (auto* Old = Meshes.FindRef(Index).Get(); IsValid(Old)) Old->DestroyComponent();
        Meshes.Remove(Index);
        Definitions.Remove(Index);
        const bool bMainWeapon = Index == 0 && Item && Item->GetHandSlotTag() == LxTag_Item_Equipment_Weapon;
        auto* Visual = Definition ? CreateSlotVisual(Index, *Definition, AssetMesh) : nullptr;
        if (Visual) Meshes.Add(Index, Visual);
        if (Definition) Definitions.Add(Index, Definition);
        if (AssetMesh.IsNull()) AssetMeshes.Remove(Index); else AssetMeshes.Add(Index, AssetMesh);
        if (bMainWeapon || (Visual && Index == 1 && Definition->Use == ELxEquipmentUse::Shield))
        {
            auto* Box = NewObject<UBoxComponent>(Character);
            if (Visual) Box->SetupAttachment(Visual);
            else
            {
                // 只有数据行的旧武器也跟随手掌进行普攻判定。
                const FName Hand = Character->GetMesh()->DoesSocketExist(TEXT("右手挂点")) ? TEXT("右手挂点") : TEXT("hand_r");
                Box->SetupAttachment(Character->GetMesh(), Hand);
            }
            const auto* Shape = Definition ? Definition : GetDefault<ULxEquipmentVisualDefinition>();
            Box->SetRelativeLocation(Shape->CollisionCenterMeters * 100.0);
            Box->SetBoxExtent(Shape->CollisionExtentMeters * 100.0);
            Box->SetCollisionObjectType(ECC_WorldDynamic);
            Box->SetCollisionResponseToAllChannels(ECR_Overlap);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Box->RegisterComponent();
            if (Index == 0) WeaponBox = Box; else ShieldBox = Box;
        }
    }
    RefreshWeaponStance();
    Character->GetCharacterAttributeComponent()->RefreshCharacterMovementSpeed();
    if (WeaponBox || ShieldBox)
        Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

bool ULxEquipmentVisualComponent::Attack(FGameplayTag Skill)
{
    if (!PrepareBasicAttack(Skill)) return false;
    ServerAttack(Skill);
    return true;
}

bool ULxEquipmentVisualComponent::BeginBasicAttack(FGameplayTag Skill)
{
    if (!PrepareBasicAttack(Skill)) return false;
    ServerSetBasicAttackHeld(true, Skill, FVector::ZeroVector);
    return true;
}

void ULxEquipmentVisualComponent::EndBasicAttack()
{
    FVector Direction = FVector::ZeroVector;
    const auto* Player = Cast<ALxPlayerCharacter>(Character);
    if (HasBow() && Player && Player->IsLocallyControlled())
    {
        const auto* Aim = Player->GetPlayerAimComponent();
        const auto* Point = GetWeaponReleasePoint();
        FLxPlayerAimResult Result;
        if (Point && Aim && Aim->IsAiming() && Aim->CalculateAimResult(Result))
            Direction = (Result.AimLocation - Point->GetComponentLocation()).GetSafeNormal();
    }
    ServerSetBasicAttackHeld(false, FGameplayTag(), Direction);
}

bool ULxEquipmentVisualComponent::PrepareBasicAttack(FGameplayTag Skill)
{
    if (!Skill.IsValid() && (SupportsPunch() || HasBow())) return true;
    if (!MainItem || !WeaponBox) return false;
    const auto Attacks = MainItem->GetBasicAttackSkills();
    if (Attacks.IsEmpty() || (Skill.IsValid() && !Attacks.Contains(Skill))) return false;
    return true;
}

void ULxEquipmentVisualComponent::ServerAttack_Implementation(FGameplayTag Skill)
{
    TryStartBasicAttack(Skill);
}

void ULxEquipmentVisualComponent::ServerSetBasicAttackHeld_Implementation(bool bPressed, FGameplayTag Skill, FVector_NetQuantizeNormal BowDirection)
{
    if (HasBow() && !Skill.IsValid())
    {
        HandleBowInput(bPressed, false, BowDirection);
        return;
    }
    if (bBasicAttackHeld == bPressed) return;
    bBasicAttackHeld = bPressed;
    if (!bPressed) return;

    HeldBasicAttackController = Character ? Character->GetController() : nullptr;
    HeldBasicAttackSkill = Skill;
    bRightFistNext = false;
    TryContinueBasicAttack();
}

void ULxEquipmentVisualComponent::TryContinueBasicAttack()
{
    if (!bBasicAttackHeld || !Character) return;
    if (!HeldBasicAttackController.IsValid() || HeldBasicAttackController.Get() != Character->GetController()
        || !Character->GetCharacterAttributeComponent()->IsCharacterAlive())
    {
        bBasicAttackHeld = false;
        return;
    }
    // 等动画通知分发完毕，避免上一招的收尾清掉刚启动的动作。
    if (ActionId.IsValid() || Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal().CastId.IsValid()
        || !Character->GetSkillCastComponent()->IsSkillCastIdle()
        || !Character->GetCharacterCloseCombatComponent()->IsCloseCombatIdle()) return;

    if (!TryStartBasicAttack(HeldBasicAttackSkill)) bBasicAttackHeld = false;
}

bool ULxEquipmentVisualComponent::TryStartBasicAttack(FGameplayTag Skill)
{
    if (!Character || !Character->HasAuthority() || ActionId.IsValid() ||
        !Character->GetCharacterAttributeComponent()->IsCharacterAlive()) return false;
    if (!Skill.IsValid() && SupportsPunch())
    {
        if (!StartBodyAction(bRightFistNext ? ELxCharacterMotionType::RightPunch : ELxCharacterMotionType::LeftPunch)) return false;
        bRightFistNext = !bRightFistNext;
        return true;
    }
    if (!MainItem || !WeaponBox) return false;
    const auto Attacks = MainItem->GetBasicAttackSkills();
    const bool bRotateAttacks = !Skill.IsValid();
    if (Attacks.IsEmpty()) return false;
    if (bRotateAttacks) Skill = Attacks[Combo % Attacks.Num()];
    else if (!Attacks.Contains(Skill)) return false;

    auto* Item = Character->GetSkillBackpackComponent()->FindSkillItemByTagID(Skill);
    auto* Casting = Character->GetSkillCastComponent();
    if (!Item || !Casting) return false;
    const auto Context = Casting->MakeSkillCastContext(Item, nullptr, FVector::ZeroVector, false, Character->GetCharacterBehaviorControlComponent()->GetAttackFacingDirection(), true);
    if (!Casting->ReleaseSkillItemDirectly(Item, Context)) return false;
    ActionId = Casting->GetHeldAnimationCastId();
    ActionSkill = Skill;
    ActionStart = GetWorld()->GetTimeSeconds();
    FLxMeleeAttackRequest Request;
    Request.SkillIDTag = Skill;
    Request.SourceEquipment = MainItem;
    Request.WeaponCollision = WeaponBox;
    if (!ActionId.IsValid() || !Character->GetCharacterCloseCombatComponent()->StartAttackForCast(Request, ActionId))
    {
        Casting->CancelCurrentSkillRelease();
        ActionId.Invalidate();
        return false;
    }
    if (bRotateAttacks) Combo = (Combo + 1) % Attacks.Num();
    return true;
}

bool ULxEquipmentVisualComponent::HasBow() const
{
    // 保留旧猎弓的存档身份，新弓一律归入主手武器分类。
    static const FGameplayTag HunterBow = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.猎弓"));
    static const FGameplayTag BowClass = FGameplayTag::RequestGameplayTag(TEXT("物品.装备.武器.弓"));
    return MainItem && (MainItem->ItemIDTag() == HunterBow || MainItem->ItemIDTag().MatchesTag(BowClass));
}

float ULxEquipmentVisualComponent::GetBowDraw() const
{
    return BowStart < 0.00 ? 0.00f : FMath::Clamp(float((GetWorld()->GetTimeSeconds() - BowStart) / 1.20), 0.00f, 1.00f);
}

bool ULxEquipmentVisualComponent::GetBowTips(FVector& Upper, FVector& Lower) const
{
    static const FName UpperSocket(TEXT("上弦固定点"));
    static const FName LowerSocket(TEXT("下弦固定点"));
    const auto* Mesh = GetSlotMesh(0);
    if (!HasBow() || !IsValid(Mesh) || !Mesh->DoesSocketExist(UpperSocket) || !Mesh->DoesSocketExist(LowerSocket)) return false;
    Upper = Mesh->GetSocketLocation(UpperSocket);
    Lower = Mesh->GetSocketLocation(LowerSocket);
    return true;
}

bool ULxEquipmentVisualComponent::GetBowNock(FVector& Position) const
{
    FVector Upper, Lower;
    if (!IsDrawingBow() || !Character || !GetBowTips(Upper, Lower)) return false;
    Position = (Upper + Lower) * 0.50 - Character->GetBaseAimRotation().Vector() * (40.00 * GetBowDraw());
    return true;
}

void ULxEquipmentVisualComponent::UpdateBowStrings()
{
    FVector Upper, Lower;
    const bool bShow = Character && GetBowTips(Upper, Lower) && GetSlotMesh(0)->IsVisible();
    if (NockedArrow) NockedArrow->SetVisibility(bShow && IsDrawingBow());
    if (!bShow)
    {
        for (const auto& String : BowStrings) if (IsValid(String.Get())) String->SetVisibility(false);
        return;
    }
    FVector Nock = (Upper + Lower) * 0.50;
    if (GetBowNock(Nock))
    {
        if (!NockedArrow)
        {
            NockedArrow = NewObject<UStaticMeshComponent>(Character);
            const auto* Arrow = CastChecked<UStaticMeshComponent>(GetDefault<ALxBowArrow>()->GetRootComponent());
            NockedArrow->SetStaticMesh(Arrow->GetStaticMesh());
            NockedArrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            NockedArrow->SetCanEverAffectNavigation(false);
            NockedArrow->RegisterComponent();
        }
        const UStaticMesh* ArrowMesh = NockedArrow->GetStaticMesh();
        if (ArrowMesh)
        {
            for (int32 Slot = 0; Slot < NockedArrow->GetNumMaterials(); ++Slot)
            {
                auto* Material = bMagicDraw && MagicArrowMaterial ? MagicArrowMaterial.Get() : ArrowMesh->GetMaterial(Slot);
                if (NockedArrow->GetMaterial(Slot) != Material) NockedArrow->SetMaterial(Slot, Material);
            }
            const FRotator Aim = Character->GetBaseAimRotation();
            NockedArrow->SetWorldLocationAndRotation(Nock - Aim.Vector() * ArrowMesh->GetBoundingBox().Min.X, Aim);
        }
    }
    if (BowStrings.IsEmpty())
    {
        auto* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        if (!Cylinder) return;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto* Segment = NewObject<UStaticMeshComponent>(Character);
            Segment->SetStaticMesh(Cylinder);
            Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Segment->SetCanEverAffectNavigation(false);
            Segment->SetCastShadow(false);
            Segment->RegisterComponent();
            BowStrings.Add(Segment);
        }
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FVector Tip = Index == 0 ? Upper : Lower;
        auto* Segment = BowStrings[Index].Get();
        Segment->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Tip-Nock).ToQuat(),
            (Tip+Nock)*0.50, FVector(0.006, 0.006, FVector::Distance(Tip,Nock)/100.00)));
        Segment->SetVisibility(true);
    }
}

void ULxEquipmentVisualComponent::SetMagicArrowHeld(bool bPressed)
{
    ServerMagicArrow(bPressed);
}

void ULxEquipmentVisualComponent::ServerCancelHeldAttack_Implementation()
{
    bBasicAttackHeld = false;
    if (BowStart >= 0.00 && !bMagicDraw) MulticastBowDraw(false, false);
}

void ULxEquipmentVisualComponent::ServerMagicArrow_Implementation(bool bPressed)
{
    HandleBowInput(bPressed, true);
}

void ULxEquipmentVisualComponent::MulticastBowDraw_Implementation(bool bDrawing, bool bMagic)
{
    bMagicDraw = bDrawing && bMagic;
    BowStart = bDrawing ? GetWorld()->GetTimeSeconds() : -1.00;
    if (Character) Character->GetCharacterAttributeComponent()->RefreshCharacterMovementSpeed();
    RefreshWeaponStance();
}

void ULxEquipmentVisualComponent::HandleBowInput(bool bPressed, bool bMagic, FVector BowDirection)
{
    if (!HasBow() || !Character) return;
    if (bPressed)
    {
        if (BowStart >= 0.00 || !CanStartConsumableAction()) return;
        HeldBasicAttackController = Character->GetController();
        MulticastBowDraw(true, bMagic);
        return;
    }
    if (BowStart < 0.00 || bMagicDraw != bMagic) return;
    const float Draw = GetBowDraw();
    const auto* Point = GetWeaponReleasePoint();
    const FVector Origin = Point ? Point->GetComponentLocation() : FVector::ZeroVector;
    MulticastBowDraw(false, false);
    if (!Point || !CanStartConsumableAction() || !HeldBasicAttackController.IsValid()
        || HeldBasicAttackController.Get() != Character->GetController()) return;
    const FVector Direction = BowDirection.GetSafeNormal(UE_SMALL_NUMBER, Character->GetBaseAimRotation().Vector());
    const FTransform Transform(Direction.Rotation(), Origin);
    auto* Arrow = GetWorld()->SpawnActorDeferred<ALxBowArrow>(ALxBowArrow::StaticClass(), Transform,
        Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Arrow) return;
    const bool bPaid = bMagic ? Character->GetCharacterAttributeComponent()->TrySpendSkillMana(8.00f)
        : Character->GetCharacterDataTransferComponent()->RemoveItemListFromBackpack(
            {FLxItemQuote(FGameplayTag::RequestGameplayTag(TEXT("物品.材料.箭矢")), 1)});
    if (!bPaid) { Arrow->Destroy(); return; }
    Arrow->Configure(Draw, bMagic);
    Arrow->FinishSpawning(Transform);
    BodyMotion = ELxCharacterMotionType::RangedAttack;
    ActionId = FGuid::NewGuid();
    ActionStart = GetWorld()->GetTimeSeconds();
    ActionSkill = FGameplayTag();
    Character->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(ActionId, ActionSkill, BodyMotion);
}

void ULxEquipmentVisualComponent::SetBlocking(bool bPressed)
{
    ServerSetBlocking(bPressed);
}

void ULxEquipmentVisualComponent::ServerSetBlocking_Implementation(bool bPressed)
{
    if (!Character) return;
    if (bPressed)
    {
        if (!HasShield() || !ShieldBox || ActionId.IsValid()
            || (Character->GetCharacterAttributeComponent() && !Character->GetCharacterAttributeComponent()->IsCharacterAlive())) return;
        FLxBlockRequest Request;
        Request.ShieldCollision = ShieldBox;
        if (!Character->GetCharacterCloseCombatComponent()->StartBlock(Request)) return;
        bBlocking = true;
        ActionId = FGuid::NewGuid();
        ActionSkill = FGameplayTag();
        ActionStart = GetWorld()->GetTimeSeconds();
        Character->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(ActionId, ActionSkill, ELxCharacterMotionType::Defend);
    }
    else if (bBlocking)
    {
        // 尚未举稳时直接从当前姿势淡出，避免跳到完整格挡姿势再收盾。
        const bool bWasRaised = ShieldBox && ShieldBox->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
        StopAction();
        if (!bWasRaised) return;
        bLowering = true;
        ActionId = FGuid::NewGuid();
        ActionSkill = FGameplayTag::RequestGameplayTag(TEXT("物品.技能.收盾"));
        ActionStart = GetWorld()->GetTimeSeconds();
        Character->GetCharacterCombatComponent()->RequestPlaySkillActionAnimation(ActionId, ActionSkill, ELxCharacterMotionType::Defend);
    }
}

void ULxEquipmentVisualComponent::HandleAnimation(const FLxCharacterAnimationEvent& Event)
{
    if (!Character || !Character->HasAuthority() || !Event.bActionChannel) return;
    if (WindowCastId.IsValid() && Event.CastId == WindowCastId && Event.NotifyName == TEXT("近战结束"))
        CloseWeaponWindow(Event.CastId, true);
    if (!ActionId.IsValid() || Event.CastId != ActionId || Event.SkillId != ActionSkill) return;
    if (BodyMotion != ELxCharacterMotionType::None)
    {
        if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName()) StopAction(false);
        else if (BodyMotion == ELxCharacterMotionType::LeftPunch || BodyMotion == ELxCharacterMotionType::RightPunch)
        {
            if (Event.NotifyName == TEXT("近战开始") && !bFistWindow)
            {
                PreviousWeapon = Character->GetMesh()->GetSocketTransform(FistBone());
                bFistWindow = true;
                ULxGameplayAudioComponent::Emit(Character, ELxGameplaySound::Punch);
            }
            else if (Event.NotifyName == TEXT("近战结束") && bFistWindow)
            {
                SweepWeapon();
                bFistWindow = false;
            }
        }
        return;
    }
    if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName() && !bBlocking && !bLowering)
    {
        // 技能释放模块消费结束通知；这里仅释放装备的操作占用。
        Character->GetCharacterCloseCombatComponent()->EndAttack();
        ActionId.Invalidate();
        return;
    }
    if (Event.NotifyName == TEXT("格挡保持") && bBlocking && ShieldBox)
    {
        ShieldBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Character->GetCharacterCombatComponent()->RequestSetSkillActionPoseHeld(true);
    }
    else if (Event.NotifyName == FLxCharacterAnimationEvent::FinishName()) StopAction(false);
}

void ULxEquipmentVisualComponent::StopAction(bool bCancelHeldAttack)
{
    if (BowStart >= 0.00 && Character && Character->HasAuthority()) MulticastBowDraw(false, false);
    if (bCancelHeldAttack) bBasicAttackHeld = false;
    if (bSideHopFacingRequest)
    {
        bSideHopFacingRequest = false;
        if (Character) Character->GetCharacterBehaviorControlComponent()->RemoveFacingControlRequest(0.00f);
    }
    if (BodyMotion != ELxCharacterMotionType::None)
    {
        if (DodgeSource) Character->GetCharacterMovement()->RemoveRootMotionSourceByID(DodgeSource);
        DodgeSource = 0;
        BodyMotion = ELxCharacterMotionType::None;
        bFistWindow = false;
        if (Character->HasAuthority() && Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal().CastId == ActionId)
            Character->GetCharacterCombatComponent()->RequestStopSkillActionAnimation();
        ActionId.Invalidate();
    }
    CloseWeaponWindow(WindowCastId, false);
    if (ShieldBox) ShieldBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Character && Character->HasAuthority() && ActionId.IsValid())
    {
        if (!bBlocking && !bLowering)
        {
            Character->GetCharacterCloseCombatComponent()->EndAttack();
            auto* Casting = Character->GetSkillCastComponent();
            if (Casting && Casting->GetHeldAnimationCastId() == ActionId) Casting->CancelCurrentSkillRelease();
        }
        else
        {
            if (bBlocking) Character->GetCharacterCloseCombatComponent()->EndBlock();
            Character->GetCharacterCombatComponent()->RequestStopSkillActionAnimation();
        }
    }
    bBlocking = bLowering = false;
    ActionId.Invalidate();
    HitActors.Reset();
}

bool ULxEquipmentVisualComponent::OpenWeaponWindow(ALxSkillFlowExecution* Flow, FGuid Cast, FGameplayTag Skill, UObject* Weapon, float Seconds)
{
    if (!Character || !Character->HasAuthority() || !WeaponBox || MainItem.Get() != Weapon ||
        !Flow || bDamageWindow || !Cast.IsValid() || !Character->GetCharacterAttributeComponent()->IsCharacterAlive()) return false;
    const auto& Signal = Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal();
    if (Signal.CastId != Cast || Signal.SkillId != Skill || Character->GetSkillCastComponent()->GetHeldAnimationCastId() != Cast) return false;
    WindowFlow = Flow;
    WindowCastId = Cast;
    WindowEndsAt = Seconds > 0.0f ? GetWorld()->GetTimeSeconds() + Seconds : 0.0;
    HitActors.Reset();
    PreviousWeapon = WeaponBox->GetComponentTransform();
    bDamageWindow = true;
    WeaponBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    ULxGameplayAudioComponent::EmitAt(Character, ELxGameplaySound::Swing, PreviousWeapon.GetLocation());
    return true;
}

void ULxEquipmentVisualComponent::CloseWeaponWindow(FGuid Cast, bool bCompleted)
{
    if (!bDamageWindow || Cast != WindowCastId) return;
    if (bCompleted && !bSweeping && WeaponBox) SweepWeapon();
    if (!bDamageWindow || Cast != WindowCastId) return;
    auto* Flow = WindowFlow.Get();
    const FVector End = WeaponBox ? WeaponBox->GetComponentLocation() : GetOwner()->GetActorLocation();
    bDamageWindow = false;
    WindowFlow.Reset();
    WindowCastId.Invalidate();
    HitActors.Reset();
    if (WeaponBox) WeaponBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Flow) Flow->FinishWeaponWindow(bCompleted, End);
}

void ULxEquipmentVisualComponent::TickComponent(float Delta, ELevelTick Tick, FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta, Tick, Function);
    if (!Equipment) RefreshEquipment();
    if (GetNetMode() != NM_DedicatedServer) UpdateBowStrings();
    if (Character && Character->HasAuthority() && BowStart >= 0.00
        && (!CanStartConsumableAction() || !HeldBasicAttackController.IsValid()
            || HeldBasicAttackController.Get() != Character->GetController())) MulticastBowDraw(false, false);
    if (!Character || !Character->HasAuthority()) return;
    const auto& Signal = Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal();
    if (BodyMotion != ELxCharacterMotionType::None)
    {
        // 正式动画优先按播放结束收尾；旧角色缺少匹配片段时使用短时占用。
        const double TimeoutSeconds = BodyMotion == ELxCharacterMotionType::UseConsumable ? ConsumableActionTimeoutSeconds
            : (BodyMotion == ELxCharacterMotionType::RangedAttack ? 0.35 : 4.00);
        if (Signal.CastId != ActionId || !Character->GetCharacterAttributeComponent()->IsCharacterAlive()
            || GetWorld()->GetTimeSeconds() - ActionStart > TimeoutSeconds)
            StopAction();
        else if (bFistWindow) SweepWeapon();
        return;
    }
    if (bDamageWindow)
    {
        if (!WindowFlow.IsValid() || Signal.CastId != WindowCastId ||
            Character->GetSkillCastComponent()->GetHeldAnimationCastId() != WindowCastId ||
            !Character->GetCharacterAttributeComponent()->IsCharacterAlive())
            CloseWeaponWindow(WindowCastId, false);
        else if (WindowEndsAt > 0.0 && GetWorld()->GetTimeSeconds() >= WindowEndsAt)
            CloseWeaponWindow(WindowCastId, true);
        else SweepWeapon();
    }
    if (!ActionId.IsValid())
    {
        TryContinueBasicAttack();
        return;
    }
    // 缺失动作仍可超时解锁；有播放器的长挥击由动画结束通知收尾。
    const auto* Anim = Cast<ULxAnimInstanceBase>(Character->GetMesh()->GetAnimInstance());
    const bool bMissingPlayback = !Anim || Anim->PlayingActionId != ActionId;
    if (Signal.CastId != ActionId || (!bBlocking && (bLowering || bMissingPlayback) && GetWorld()->GetTimeSeconds()-ActionStart > 3.0)
        || (Character->GetCharacterAttributeComponent() && !Character->GetCharacterAttributeComponent()->IsCharacterAlive()))
    {
        StopAction();
        return;
    }

}

void ULxEquipmentVisualComponent::SweepWeapon()
{
    TGuardValue<bool> Guard(bSweeping, true);
    const FGuid SweepCastId = bFistWindow ? ActionId : WindowCastId;
    const FTransform Current = bFistWindow ? Character->GetMesh()->GetSocketTransform(FistBone()) : WeaponBox->GetComponentTransform();
    const FVector Extent = bFistWindow ? FVector(9.0) : WeaponBox->GetScaledBoxExtent();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LxEquippedMelee), false, Character);
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    TMap<ALxBaseCharacter*, FHitResult> Contacts;
    TMap<AActor*, FHitResult> BreakableContacts;
    TSet<ALxBaseCharacter*> BlockedTargets;
    const FVector SwingDirection = (Current.GetLocation() - PreviousWeapon.GetLocation()).GetSafeNormal();
    // 角位移分段，盒体随武器转动；初始重叠也参与检测。
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(FMath::RadiansToDegrees(PreviousWeapon.GetRotation().AngularDistance(Current.GetRotation())) / 5.0), 1, 36);
    for (int32 Step = 0; Step < Steps; ++Step)
    {
        const double A = static_cast<double>(Step)/Steps, B = static_cast<double>(Step+1)/Steps;
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByObjectType(Hits, FMath::Lerp(PreviousWeapon.GetLocation(), Current.GetLocation(), A),
            FMath::Lerp(PreviousWeapon.GetLocation(), Current.GetLocation(), B),
            FQuat::Slerp(PreviousWeapon.GetRotation(), Current.GetRotation(), B), Objects, FCollisionShape::MakeBox(Extent), Params);
        for (const auto& Hit : Hits)
        {
            AActor* HitActor = Hit.GetActor();
            if (!HitActor || HitActor == Character || HitActors.Contains(HitActor)) continue;
            auto* Target = Cast<ALxBaseCharacter>(HitActor);
            if (!Target)
            {
                const ULxBreakableComponent* Breakable = HitActor->FindComponentByClass<ULxBreakableComponent>();
                if (HitActor->CanBeDamaged() && Breakable && Breakable->CanBreak()) BreakableContacts.FindOrAdd(HitActor, Hit);
                continue;
            }
            auto* Visual = Target->FindComponentByClass<ULxEquipmentVisualComponent>();
            const bool bShieldContact = Visual && Visual->bBlocking && Visual->ShieldBox
                && Visual->ShieldBox == Hit.GetComponent() && Visual->ShieldBox->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
            if (!Contacts.Contains(Target) || !Hit.BoneName.IsNone()) Contacts.Add(Target, Hit);
            if (bShieldContact) BlockedTargets.Add(Target);
        }
    }
    PreviousWeapon = Current;
    for (const auto& Contact : Contacts)
    {
        if ((!bDamageWindow && !bFistWindow) || SweepCastId != (bFistWindow ? ActionId : WindowCastId)) break;
        HitActors.Add(Contact.Key);
        ApplyHit(Contact.Key, BlockedTargets.Contains(Contact.Key), Contact.Value, SwingDirection);
    }
    for (const auto& Contact : BreakableContacts)
    {
        if ((!bDamageWindow && !bFistWindow) || SweepCastId != (bFistWindow ? ActionId : WindowCastId)) break;
        if (!IsValid(Contact.Key)) continue;
        const FVector Point = Contact.Value.bStartPenetrating ? Current.GetLocation() : FVector(Contact.Value.ImpactPoint);
        FHitResult Obstacle;
        FCollisionQueryParams Trace(SCENE_QUERY_STAT(LxBreakableOcclusion), false, Character);
        Trace.AddIgnoredActor(Contact.Key);
        if (GetWorld()->LineTraceSingleByChannel(Obstacle, Character->GetPawnViewLocation(), Point, ECC_Visibility, Trace)) continue;
        HitActors.Add(Contact.Key);
        const ULxEquipmentVisualDefinition* Definition = Definitions.FindRef(0).Get();
        const float Damage = bFistWindow ? 8.00f : (Definition ? Definition : GetDefault<ULxEquipmentVisualDefinition>())->Damage;
        if (UGameplayStatics::ApplyDamage(Contact.Key, Damage, Character->GetController(), Character, nullptr) > 0.00f)
            ULxGameplayAudioComponent::EmitAt(Character, ELxGameplaySound::Impact, Point);
    }
}

void ULxEquipmentVisualComponent::ApplyHit(ALxBaseCharacter* Target, bool bBlocked, const FHitResult& Contact, FVector SwingDirection)
{
    auto* Definition = Definitions.FindRef(0).Get();
    if (bFistWindow && Target)
    {
        FHitResult Obstacle;
        FCollisionQueryParams Trace(SCENE_QUERY_STAT(LxPunchOcclusion), false, Character);
        Trace.AddIgnoredActor(Target);
        if (GetWorld()->LineTraceSingleByChannel(Obstacle, Character->GetPawnViewLocation(), Contact.ImpactPoint, ECC_Visibility, Trace)) return;
        if (bBlocked) ULxGameplayAudioComponent::EmitAt(Target, ELxGameplaySound::Block, Contact.ImpactPoint);
        FLxEffectPackage Source, Out;
        Source.SourceContext.SourceType = ELxEffectPackageSource::CharacterDefault;
        Source.SourceContext.SourceActor = Character;
        Source.SourceContext.SourceObject = Character;
        Source.ApplyPolicy = ELxEffectPackageApplyPolicy::Instant;
        Source.DamageEffects.AddDefaulted_GetRef().DamageValue = 8.0f;
        if (Character->GetCharacterEffectProcessComponent()->BuildOutgoingEffectPackage(Source, Target, Out))
        {
            Out.Impact.Direction = SwingDirection;
            Out.Impact.Point = Contact.ImpactPoint;
            Out.Impact.Bone = Contact.BoneName;
            Out.Impact.bHasPoint = true;
            for (auto& Effect : Out.DamageEffects) Effect.bBlocked = bBlocked;
            Character->GetCharacterEffectTransferComponent()->SendEffectPackageToTarget(Out, Target);
        }
        return;
    }
    if (!bDamageWindow || !MainItem || !Target) return;
    auto* Flow = WindowFlow.Get();
    if (!Flow) return;
    FLxSkillUnitResult Result;
    Result.bSuccess = true;
    Result.ResultType = ELxSkillUnitResultType::Hit;
    Result.HitTargets.Add(Target);
    Result.HitTargetLocations.Add(Target->GetActorLocation());
    FVector Point = Contact.ImpactPoint;
    if (Contact.bStartPenetrating)
    {
        Point = WeaponBox->GetComponentLocation();
        FVector Closest;
        if (auto* Body = Contact.GetComponent(); Body && Body->GetClosestPointOnCollision(Point, Closest, Contact.BoneName) >= 0.0f)
            Point = Closest;
    }
    Result.HitLocations.Add(Point);
    Result.SourceToTargetDirections.Add(SwingDirection);
    Result.HitNormals.Add(Contact.ImpactNormal);
    Result.WeaponHitBone = Contact.BoneName;
    Result.bWeaponHitBlocked = bBlocked;
    Result.SourceUnit = MainItem;
    const FGameplayTag HitSkill = Character->GetCharacterAnimationProcessComponent()->GetCurrentActionAnimationSignal().SkillId;
    Flow->HandleWeaponHit(Result, (Definition ? Definition : GetDefault<ULxEquipmentVisualDefinition>())->Damage);
    FLxMeleeAttackHitResult Hit;
    Hit.SkillIDTag = HitSkill;
    Hit.HitTarget = Target;
    Hit.HitLocation = Result.HitLocations[0];
    Hit.HitComponent = Contact.GetComponent();
    Character->GetCharacterCloseCombatComponent()->OnMeleeAttackHit.Broadcast(Hit);
    if (bBlocked)
    {
        FLxBlockHitResult Block;
        Block.bBlockSucceeded = true;
        Block.AttackSkillIDTag = HitSkill;
        Block.AttackerActor = Character;
        Block.WeaponCollision = WeaponBox;
        Block.HitLocation = Hit.HitLocation;
        Target->GetCharacterCloseCombatComponent()->OnBlockHit.Broadcast(Block);
    }
}
