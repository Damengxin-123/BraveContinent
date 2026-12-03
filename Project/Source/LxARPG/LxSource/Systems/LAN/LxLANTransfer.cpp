#include "LxLANTransfer.h"

#include "LxARPG/LxSource/Model/Skill/Logic/Skill/LxRuneSkillCompiler.h"

#include "Misc/Crc.h"
#include "Serialization/MemoryReader.h"
#include "UObject/StrongObjectPtr.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveFile.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxSaveProfiles.h"

bool LxLANTransfer::Encode(const FLxCharacterSaveRecord& Record, TArray<uint8>& Bytes)
{
    if (!Record.CharacterIndex.IsValid() || !Record.CharacterConfigID.IsValid() || !Record.SaveID.IsValid()) return false;
    TStrongObjectPtr<ULxCharacterProfileSave> Save(NewObject<ULxCharacterProfileSave>());
    Save->Version = 2; Save->ID = Record.CharacterIndex; Save->Record = Record; Save->Record.ClearLegacyLocation();
    return LxSaveFile::Encode(Save.Get(), Bytes) && !Bytes.IsEmpty() && Bytes.Num() <= MaxBytes;
}

bool LxLANTransfer::Decode(const TArray<uint8>& Bytes, FLxCharacterSaveRecord& Record, FString& Error)
{
    if (Bytes.IsEmpty() || Bytes.Num() > MaxBytes) { Error = TEXT("角色快照大小无效。"); return false; }
    // 解压前检查封套中的原始长度，网络上限同时约束压缩前后的内存占用。
    if (Bytes.Num() < 16) { Error = TEXT("角色快照头部不完整。"); return false; }
    FMemoryReader Header(Bytes); uint32 Magic = 0, Version = 0, CRC = 0; int32 StoredSize = 0;
    Header << Magic << Version << StoredSize << CRC;
    if (Version == 2)
    {
        if (Bytes.Num() < 24) return false;
        int32 RawSize = 0; Header << RawSize;
        if (RawSize <= 0 || RawSize > MaxBytes) { Error = TEXT("角色快照解压大小超限。"); return false; }
    }
    TStrongObjectPtr<ULxCharacterProfileSave> Save(Cast<ULxCharacterProfileSave>(LxSaveFile::Decode(Bytes)));
    if (!Save || Save->Version != 2 || !Save->ID.IsValid() || Save->ID != Save->Record.CharacterIndex)
    { Error = TEXT("角色快照校验或身份不匹配。"); return false; }
    FLxCharacterSaveRecord Candidate = Save->Record, Defaults;
    if (!LxCharacterRace::CreateCharacterRecord(Candidate.CharacterConfigID, Defaults, Error)) return false;
    if (Candidate.SaveID != Defaults.SaveID || Candidate.BackpackSlotCount < 0 || Candidate.BackpackSlotCount > 10000
        || Candidate.BackpackSlots.Num() > 10000 || Candidate.EquipmentSlots.Num() > 256
        || Candidate.EquipmentInstances.Num() > 10000 || Candidate.ShortcutSlots.Num() > 10
        || Candidate.QuestRecords.Num() > 10000 || Candidate.Professions.Num() > 1024
        || Candidate.RuneBook.Recipes.Num() > LxRuneSkill::MaxRecipes || Candidate.RuneBook.Learned.Num() > 64)
    { Error = TEXT("角色记录的标签或容量无效。"); return false; }
    Candidate.CharacterClass = Defaults.CharacterClass; Candidate.CharacterRace = Defaults.CharacterRace;
    Candidate.ClearLegacyLocation();
    TArray<FLxItemSlotSaveRecord> Backpack, Equipment;
    if (!Candidate.ResolveEquipmentInstances(Backpack, Equipment)) { Error = TEXT("装备实例引用不完整。"); return false; }
    Record = MoveTemp(Candidate); Error.Reset(); return true;
}

bool LxLANTransfer::FReceiver::Begin(const FGuid& InID, int32 InTotal, uint32 InCRC)
{
    if (!InID.IsValid() || InTotal <= 0 || InTotal > MaxBytes || ID.IsValid()) return false;
    ID = InID; Total = InTotal; CRC = InCRC; Bytes.Reset(); Bytes.Reserve(Total); return true;
}

bool LxLANTransfer::FReceiver::Append(const FGuid& InID, int32 Offset, const TArray<uint8>& Chunk)
{
    if (!ID.IsValid() || ID != InID || Offset != Bytes.Num() || Chunk.IsEmpty() || Chunk.Num() > ChunkSize
        || Chunk.Num() > Total - Bytes.Num()) return false;
    Bytes.Append(Chunk); return true;
}

bool LxLANTransfer::FReceiver::IsComplete() const
{
    return ID.IsValid() && Bytes.Num() == Total && FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()) == CRC;
}

void LxLANTransfer::FReceiver::Reset()
{
    ID.Invalidate(); Total = 0; CRC = 0; Bytes.Reset();
}
