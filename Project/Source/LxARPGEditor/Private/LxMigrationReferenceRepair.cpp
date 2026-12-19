#include "LxMigrationAssetLibrary.h"
#include "LxARPG/LxSource/Model/DataTransaction/LxCharacterDataTransactionComponent.h"
#include "Animation/AnimSequence.h"
#include "AnimSequenceLevelSequenceLink.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"
#include "LxARPG/LxSource/Player/Characters/LxPlayerCharacter.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveComponent.h"
#include "LxARPG/LxSource/Model/Item/DataType/Slot/LxItemSlotData.h"

bool ULxMigrationAssetLibrary::CheckSkillShortcutReference(ALxPlayerCharacter* Player, int32 SkillIndex, int32 ShortcutIndex)
{
    auto* Data = Player ? Player->FindComponentByClass<ULxCharacterDataTransactionComponent>() : nullptr;
    if (!Data || !Player->GetCharacterSaveComponent()) return false;
    TArray<ULxItemSlotData*> Skills;
    Data->GetAllSkillItemSlots(Skills);
    if (!Skills.IsValidIndex(SkillIndex) || !Skills[SkillIndex] || !Skills[SkillIndex]->GetItem()) return false;
    ULxItemSlotData* Shortcut=Player->GetCharacterSaveComponent()->GetShortcutSlot(ShortcutIndex);
    if (!Shortcut) return false;
    Shortcut->ItemEnterToThis(Skills[SkillIndex]);
    return Shortcut->GetItem()==Skills[SkillIndex]->GetItem();
}

int32 ULxMigrationAssetLibrary::RepairAnimationEditorReferences(const TArray<UAnimSequence*>& Animations)
{
    USkeletalMesh* ExistingMesh=LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/外部资产/模型/骨骼网格体/SKM_Manny_Simple.SKM_Manny_Simple"));
    if (!ExistingMesh) return -1;
    int32 Saved=0;
    for (UAnimSequence* Animation : Animations)
    {
        if (!Animation || !Animation->GetPathName().StartsWith(TEXT("/Game/外部资产/动画/动画序列/")) || Animation->GetSkeleton() != ExistingMesh->GetSkeleton()) return -1;
        bool bChanged=false;
        const TSoftObjectPtr<USkeletalMesh>& RetargetSource=Animation->GetRetargetSourceAsset();
        if (!RetargetSource.IsNull() && !FPackageName::DoesPackageExist(RetargetSource.ToSoftObjectPath().GetLongPackageName()))
        {
            // 重定向基础姿势已经烘焙在动画中，只去掉不存在的编辑来源，保留运行姿势数据。
            const TArray<FTransform> StoredPose=Animation->RetargetSourceAssetReferencePose;
            Animation->Modify(); Animation->ClearRetargetSourceAsset();
            Animation->RetargetSourceAssetReferencePose=StoredPose; bChanged=true;
        }
        if (!Animation->GetPreviewMesh(false))
        {
            Animation->Modify(); Animation->SetPreviewMesh(ExistingMesh); bChanged=true;
        }
        if (const auto* Link=Cast<UAnimSequenceLevelSequenceLink>(Animation->GetAssetUserDataOfClass(UAnimSequenceLevelSequenceLink::StaticClass()));
            Link && !Link->PathToLevelSequence.IsNull() && !FPackageName::DoesPackageExist(Link->PathToLevelSequence.GetLongPackageName()))
        {
            Animation->Modify(); Animation->RemoveUserDataOfClass(UAnimSequenceLevelSequenceLink::StaticClass()); bChanged=true;
        }
        // 已移出数组的编辑子对象仍可能被包保存；同时清空这些孤立对象中的失效软引用。
        ForEachObjectWithOuter(Animation,[&](UObject* Object)
        {
            if (auto* Link=Cast<UAnimSequenceLevelSequenceLink>(Object); Link && !Link->PathToLevelSequence.IsNull()
                && !FPackageName::DoesPackageExist(Link->PathToLevelSequence.GetLongPackageName()))
            {
                Link->Modify(); Link->PathToLevelSequence.Reset(); bChanged=true;
            }
        },true);
        if (!bChanged) continue;
        UPackage* Package=Animation->GetOutermost(); Package->MarkPackageDirty();
        FSavePackageArgs Args; Args.TopLevelFlags=RF_Public|RF_Standalone;
        if (!UPackage::SavePackage(Package,Animation,*FPackageName::LongPackageNameToFilename(Package->GetName(),FPackageName::GetAssetPackageExtension()),Args)) return -1;
        ++Saved;
    }
    return Saved;
}
