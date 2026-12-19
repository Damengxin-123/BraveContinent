#include "LxManagedAppearanceModule.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "LxARPG/LxSource/Model/Animation/Logic/LxRetargetedCharacterMesh.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxWeaponActor.h"
#include "LxSource/Model/CharacterPoint/Logic/LxCharacterAnchorPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "LxARPG/LxSource/Player/Characters/LxBaseCharacter.h"
#include "LxARPG/LxSource/Model/Item/DataType/Equipment/LxEquipment.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "ReferenceSkeleton.h"
#include "LxARPG/LxSource/Model/Item/EquipmentVisual/LxEquipmentVisualDefinition.h"

ULxCharacterAnchorPointComponent* ULxManagedAppearanceModule::GetWeaponReleasePoint() const
{
    return IsValid(PrimaryWeapon) ? PrimaryWeapon->ReleasePoint.Get() : nullptr;
}

bool ULxManagedAppearanceModule::TryGetStaffTip(FName TipSocket, FVector& OutLocation) const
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

USkeletalMeshComponent* ULxManagedAppearanceModule::GetVisualBody() const
{
    const auto Body = Character->FindComponentByClass<ULxRetargetedCharacterMesh>();
    return Body && Body->GetSkeletalMeshAsset() && Body->DoesSocketExist(TEXT("hand_l"))
        && Body->DoesSocketExist(TEXT("hand_r")) ? Body : Character->GetMesh();
}

FName ULxManagedAppearanceModule::ResolveGripSocket(int32 Index, const ULxEquipmentVisualDefinition& Definition) const
{
    const bool bOffHand = Index == 1;
    const FName Socket = Definition.Socket.IsNone() ? FName(bOffHand ? TEXT("左手挂点") : TEXT("右手挂点")) : Definition.Socket;
    return GetVisualBody()->DoesSocketExist(Socket) ? Socket : FName(bOffHand ? TEXT("hand_l") : TEXT("hand_r"));
}

FTransform ULxManagedAppearanceModule::MakeBackCarryTransform(const UStaticMeshComponent& Visual,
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
    const FQuat ActorToMesh = GetVisualBody()->GetComponentQuat().Inverse() * Character->GetActorQuat();
    const FQuat Rotation = ActorToMesh * FQuat::FindBetweenNormals(ModelAxis, CarryDirection);
    const FVector OffsetMeters = bShield ? FVector(MainItem ? -0.37 : -0.24, 0.00, 0.14) : FVector(-0.21, 0.09, 0.18);
    const FVector Center = SpineReference.GetLocation() + ActorToMesh.RotateVector(OffsetMeters * 100.0);
    const FVector Origin = Center - Rotation.RotateVector(Bounds.GetCenter() * Definition.Scale);
    return FTransform(Rotation, Origin, Definition.Scale).GetRelativeTransform(SpineReference);
}

void ULxManagedAppearanceModule::RefreshWeaponStance(bool bActive)
{
    if (!Character) return;
    auto* Body = GetVisualBody();
    const auto* MeshAsset = Body->GetSkeletalMeshAsset();
    if (!MeshAsset) return;
	const auto* Transaction = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
	if (!Transaction) return;
	const bool bCombat = Transaction->IsDrawingBow() || bActive;
    static const FName BackBone(TEXT("spine_03"));
    const FReferenceSkeleton& Reference = MeshAsset->GetRefSkeleton();
    const int32 BackBoneIndex = Reference.FindBoneIndex(BackBone);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const auto* Definition = Definitions.FindRef(Index).Get();
        auto* Visual = GetSlotMesh(Index);
        if (!Definition || !Visual || (Index == 0 ? !MainItem : Definition->Use != ELxEquipmentUse::Shield)) continue;
        auto* Attachment = Index == 0 && IsValid(PrimaryWeapon) ? PrimaryWeapon->GetRootComponent() : Visual;

        const bool bCrossbow = Index == 0 && Transaction->HasRepeatingCrossbow();
        FName Socket = ResolveGripSocket(Index, *Definition);
        FTransform Transform(Definition->Rotation, Definition->OffsetMeters * 100.0, Definition->Scale);
        if (Index == 0 && bCombat && !bCrossbow && !Transaction->HasBow() && Character->ActorHasTag(TEXT("人类冒险者动作")))
            Transform = HumanGrip(*Definition);
        if (Index == 1 && bCombat && Definition->Use == ELxEquipmentUse::Shield && Character->ActorHasTag(TEXT("人类冒险者动作")))
            Transform = Transform * FTransform(ShieldWristCorrection().Inverse());
        if (!bCrossbow && !bCombat && !Definition->StowedSocket.IsNone() && Body->DoesSocketExist(Definition->StowedSocket))
        {
            Socket = Definition->StowedSocket;
            Transform = FTransform(Definition->StowedRotation, Definition->StowedOffsetMeters * 100.0, Definition->Scale);
        }
        else if (!bCrossbow && !bCombat && BackBoneIndex != INDEX_NONE && Visual->GetStaticMesh())
        {
            Socket = BackBone;
            Transform = MakeBackCarryTransform(*Visual, *Definition, Reference.GetBoneAbsoluteTransform(BackBoneIndex), Index == 1);
        }
        if (Attachment->GetAttachSocketName() != Socket || Attachment->GetAttachParent() != Body)
            Attachment->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, Socket);
        if (bCrossbow)
        {
            // 不继承导入骨骼的单位缩放；发射点与模型都以角色的实际尺寸跟随手部。
            const FTransform SocketWorld = Body->GetSocketTransform(Socket);
            const FTransform GripSpace(SocketWorld.GetRotation(), SocketWorld.GetLocation(), Character->GetActorScale3D());
            Attachment->SetWorldTransform(Transform * GripSpace);
        }
        else Attachment->SetRelativeTransform(Transform);
    }
}

FTransform ULxManagedAppearanceModule::HumanGrip(const ULxEquipmentVisualDefinition& Definition) const
{
    if (Definition.Use != ELxEquipmentUse::Melee && Definition.Use != ELxEquipmentUse::Staff)
        return FTransform(Definition.Rotation, Definition.OffsetMeters * 100.0, Definition.Scale);
    const bool Long = MainItem && MainItem->IsTwoHandedWeapon();
    const bool Staff = Definition.Use == ELxEquipmentUse::Staff;
    const bool Centered = Definition.Rotation.IsNearlyZero() && Definition.OffsetMeters.SizeSquared2D() < 0.000001;
    const FRotator Rotation = Centered ? FRotator(0.0, 2.79, -32.15) : Definition.Rotation;
    const FVector Axis = Rotation.RotateVector(FVector::UpVector);
    const FVector Palm(-0.07, 0.02, 0.00);
    double Along = Centered ? Definition.OffsetMeters.Z : FVector::DotProduct(Definition.OffsetMeters - Palm, Axis);
    // 直接从模型底端量握点。双手必须留出后掌宽度，杖尾不能从前胸穿出。
    if (const auto* Visual = GetSlotMesh(0); Visual && Visual->GetStaticMesh() && (Long || Staff))
    {
        const double Bottom = Visual->GetStaticMesh()->GetBoundingBox().Min.Z * Definition.Scale.Z * 0.01;
        const double Rear = Staff ? (Long ? 0.32 : 0.14) : 0.21;
        Along = -Bottom - Rear;
    }
    return FTransform(Rotation, (Palm + Axis * Along) * 100.0, Definition.Scale);
}

UStaticMeshComponent* ULxManagedAppearanceModule::CreateSlotVisual(int32 Index, const ULxEquipmentVisualDefinition& Definition,
    const TSoftObjectPtr<UStaticMesh>& AssetMesh)
{
    const FName Socket = ResolveGripSocket(Index, Definition);
    auto* Body = GetVisualBody();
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

void ULxManagedAppearanceModule::RefreshEquipment()
{
    Character = GetTypedOuter<ALxBaseCharacter>();
    if (!Character || !GetWorld() || GetWorld()->bIsTearingDown) return;
    auto* Data = Character->FindComponentByClass<ULxCharacterDataTransactionComponent>();
    if (!Data) return;
    TArray<ULxItemSlotData*> Slots;
    Data->GetAllEquipment(Slots);
    for (int32 Index = 0; Index < Slots.Num(); ++Index)
    {
        ULxEquipment* Item = Slots[Index] ? Cast<ULxEquipment>(Slots[Index]->GetItem()) : nullptr;
        const FLxEquipmentInformation ItemInfo = Item ? Item->EquipmentInformation() : FLxEquipmentInformation();
        auto* Definition = ItemInfo.VisualDefinition.LoadSynchronous();
        const TSoftObjectPtr<UStaticMesh>& AssetMesh = ItemInfo.ResolvedAssetMesh;
        if (Definitions.FindRef(Index) == Definition && AssetMeshes.FindRef(Index) == AssetMesh
            && (Index != 0 || Item == MainItem)) continue;
        if (Index == 0)
        {
            MainItem = Item;
        }
        if (Index == 0 && IsValid(PrimaryWeapon))
        {
            PrimaryWeapon->Destroy();
            PrimaryWeapon = nullptr;
        }
        else if (auto* Old = Meshes.FindRef(Index).Get(); IsValid(Old)) Old->DestroyComponent();
        Meshes.Remove(Index);
        Definitions.Remove(Index);
        auto* Visual = Definition ? CreateSlotVisual(Index, *Definition, AssetMesh) : nullptr;
        if (Visual) Meshes.Add(Index, Visual);
        if (Definition) Definitions.Add(Index, Definition);
        if (AssetMesh.IsNull()) AssetMeshes.Remove(Index); else AssetMeshes.Add(Index, AssetMesh);

    }
    RefreshWeaponStance(Data->IsCombatStanceActive());
    if (!Garments.IsEmpty() && Character->GetNetMode() != NM_DedicatedServer)
    {
        TArray<FGameplayTag> Worn;
        for (const auto* Slot : Slots)
            if (Slot && Slot->GetItem()) Worn.Add(Slot->GetItem()->ItemIDTag());
        ApplyOutfit(Character->GetMesh(), Outfit, Worn, Garments);
    }
    Data->OnAppearanceChanged.Broadcast(Slots);
}

void ULxManagedAppearanceModule::Clear()
{
    for (auto& It : Meshes)
        if (IsValid(It.Value) && It.Value->GetOwner() == Character) It.Value->DestroyComponent();
    if (IsValid(PrimaryWeapon)) PrimaryWeapon->Destroy();
    PrimaryWeapon = nullptr;
    Meshes.Reset();
    AssetMeshes.Reset();
    Definitions.Reset();
    MainItem = nullptr;
    Garments.Reset();
    Outfit.Reset();
    Character = nullptr;
}

void ULxManagedAppearanceModule::ConfigureOutfit(const TArray<FLxOutfitPiece>& Pieces,
	const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts)
{
	Outfit = Pieces;
	Garments = Parts;
	RefreshEquipment();
}

void ULxManagedAppearanceModule::ApplyOutfit(USkeletalMeshComponent* Body, const TArray<FLxOutfitPiece>& Pieces,
	const TArray<FGameplayTag>& Items, const TArray<TObjectPtr<USkeletalMeshComponent>>& Parts)
{
    USkeletalMesh* Base = Body ? Body->GetSkeletalMeshAsset() : nullptr;
    if (!Body || Parts.IsEmpty()) return;
    // 先归并同槽替换，再合并最终遮挡。无网格或不兼容的条目不隐藏身体。
    TArray<const FLxOutfitPiece*> Worn;
    Worn.SetNumZeroed(Parts.Num());
    if (Base)
    {
        for (const FGameplayTag& Id : Items)
        {
            const FLxOutfitPiece* Choice = Pieces.FindByPredicate(
                [&Id](const FLxOutfitPiece& It) { return Id.IsValid() && It.Item == Id; });
            if (!Choice || !Choice->Mesh.IsValid() || Choice->Mesh->GetSkeleton() != Base->GetSkeleton()) continue;
            const int32 Index = static_cast<int32>(Choice->Slot);
            if (Parts.IsValidIndex(Index)) Worn[Index] = Choice;
        }
    }
    TSet<FName> Hidden;
    for (int32 Index = 0; Index < Parts.Num(); ++Index)
    {
        USkeletalMeshComponent* Part = Parts[Index];
        if (!Part) continue;
        const FLxOutfitPiece* View = Worn[Index];
        USkeletalMesh* PieceMesh = View ? View->Mesh.Get() : nullptr;
        const bool bChanged = Part->GetSkeletalMeshAsset() != PieceMesh;
        if (bChanged) Part->SetSkeletalMesh(PieceMesh);
        if (PieceMesh)
        {
            if (bChanged || Part->LeaderPoseComponent.Get() != Body)
                Part->SetLeaderPoseComponent(Body, true);
            Hidden.Append(View->Covers);
        }
        else if (Part->LeaderPoseComponent.IsValid())
            Part->SetLeaderPoseComponent(nullptr);
        Part->SetVisibility(PieceMesh != nullptr && Body->IsVisible());
    }
    if (!Base) return;
    // 材质槽名在重导入时稳定，覆盖判定逐实例生效，绝不改写共享网格。
    const TArray<FSkeletalMaterial>& Materials = Base->GetMaterials();
    for (int32 Id = 0; Id < Materials.Num(); ++Id)
    {
        const bool bShow = !Hidden.Contains(Materials[Id].MaterialSlotName);
        for (int32 LOD = 0; LOD < Body->GetNumLODs(); ++LOD)
        {
            if (Body->IsMaterialSectionShown(Id, LOD) != bShow)
                Body->ShowMaterialSection(Id, INDEX_NONE, bShow, LOD);
        }
    }
}
