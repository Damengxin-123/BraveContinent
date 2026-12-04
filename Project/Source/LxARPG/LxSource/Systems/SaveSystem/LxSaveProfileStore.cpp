#include "LxSaveProfileStore.h"

#include "Kismet/GameplayStatics.h"
#include "JsonObjectConverter.h"
#include "UObject/UnrealType.h"
#include "LxGameSaveData.h"
#include "LxSaveFile.h"
#include "LxSaveCompaction.h"
#include "LxARPG/LxSource/Systems/DatabaseSystem/LxCharacterRaceConfig.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** 在账号 JSON 导入阶段应用已注册的标签改名，与二进制存档回读使用同一身份。 */
	bool ImportRedirectedTag(const TSharedPtr<FJsonValue>& Json, FProperty* Property, void* Value)
	{
		const FStructProperty* Struct = CastField<FStructProperty>(Property);
		if (!Struct || Struct->Struct != FGameplayTag::StaticStruct() || !Json || Json->Type != EJson::Object) return false;
		FString Name;
		if (!Json->AsObject()->TryGetStringField(TEXT("tagName"), Name)) return false;
		const FName OldName(*Name);
		const FGameplayTag Current = FGameplayTag::RequestGameplayTag(OldName, false);
		if (!Current.IsValid() || Current.GetTagName() == OldName) return false;
		*static_cast<FGameplayTag*>(Value) = Current;
		return true;
	}

	/** 按独立档案 ID 查询目录项。 */
	const FLxSaveProfile* FindProfile(const TArray<FLxSaveProfile>& Entries, const FGuid& ID)
	{
		return Entries.FindByPredicate([&ID](const FLxSaveProfile& Entry) { return Entry.ID == ID; });
	}
	/** 写入前精简空槽，回读后按逻辑数据逐字段比较，任何差异都不能提交到目录。 */
	bool WriteVerifiedSnapshot(USaveGame* Data, const FString& Slot, int32 UserIndex, FString& Error)
	{
		TStrongObjectPtr<USaveGame> Before(DuplicateObject(Data, GetTransientPackage()));
		if (!LxSaveCompaction::Compact(Data, Error)) return false;
		if (!LxSaveFile::Write(Data, Slot, UserIndex)) { Error = TEXT("精简压缩快照写入失败。"); return false; }
		TStrongObjectPtr<USaveGame> Restored(LxSaveFile::Read(Slot, UserIndex));
		return LxSaveCompaction::Equivalent(Before.Get(), Restored.Get(), Error);
	}
}

FString ULxSaveProfileStore::NewSlot(const TCHAR* Kind) const
{
	return Prefix + TEXT("_") + Kind + TEXT("_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
}

bool ULxSaveProfileStore::ValidateCatalog(const ULxSaveCatalog* Data) const
{
	if (!Data || (Data->Version != 1 && Data->Version != 2) || Data->Revision < 0) return false;
	TSet<FGuid> IDs;
	for (const FLxSaveProfile& Entry : Data->Characters)
	{
		if (!Entry.ID.IsValid() || IDs.Contains(Entry.ID) || !Entry.Slot.StartsWith(Prefix + TEXT("_Character_"))) return false;
		IDs.Add(Entry.ID);
		TStrongObjectPtr<ULxCharacterProfileSave> Saved(Cast<ULxCharacterProfileSave>(LxSaveFile::Read(Entry.Slot, UserIndex)));
		if (!Saved || (Saved->Version != 1 && Saved->Version != 2) || Saved->ID != Entry.ID || !Saved->Record.SaveID.IsValid()) return false;
		if (Saved->Version >= 2 && Saved->Record.CharacterIndex != Entry.ID) return false;
	}
	IDs.Reset();
	for (const FLxSaveProfile& Entry : Data->Worlds)
	{
		if (!Entry.ID.IsValid() || IDs.Contains(Entry.ID) || !Entry.Slot.StartsWith(Prefix + TEXT("_World_"))) return false;
		IDs.Add(Entry.ID);
		TStrongObjectPtr<ULxGameSaveData> Saved(Cast<ULxGameSaveData>(LxSaveFile::Read(Entry.Slot, UserIndex)));
		if (!Saved || Saved->FormatVersion != 1 || !Saved->Players.IsEmpty()) return false;
		if (Saved->WorldState.WorldID.IsValid() && Saved->WorldState.WorldID != Entry.ID) return false;
	}
	return (!Data->LastCharacterID.IsValid() || FindProfile(Data->Characters, Data->LastCharacterID))
		&& (!Data->LastWorldID.IsValid() || FindProfile(Data->Worlds, Data->LastWorldID));
}

bool ULxSaveProfileStore::Initialize(const FString& InPrefix, int32 InUserIndex, const FString& LegacySlot, bool bMigrateLocations)
{
	if (Catalog) return !bMigrateLocations || MigrateWorldLocations();
	Prefix = InPrefix;
	UserIndex = FMath::Max(0, InUserIndex);
	LastError.Reset();
	if (Prefix.IsEmpty() || Prefix.Contains(TEXT("/")) || Prefix.Contains(TEXT("\\")))
	{
		LastError = TEXT("存档目录名称无效。"); return false;
	}
	bool bAnyCatalog = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FString Slot = Prefix + FString::Printf(TEXT("_Catalog_%d"), Side);
		bAnyCatalog |= UGameplayStatics::DoesSaveGameExist(Slot, UserIndex);
		TStrongObjectPtr<ULxSaveCatalog> Candidate(Cast<ULxSaveCatalog>(LxSaveFile::Read(Slot, UserIndex)));
		if (ValidateCatalog(Candidate.Get()) && (!Catalog || Candidate->Revision > Catalog->Revision))
		{
			Catalog = Candidate.Get(); CatalogSide = Side;
		}
	}
	if (Catalog) return !bMigrateLocations || MigrateWorldLocations();
	if (bAnyCatalog) { LastError = TEXT("两份存档目录均无法恢复，已保留原文件。请恢复备份。"); return false; }
	TStrongObjectPtr<ULxSaveCatalog> Initial(NewObject<ULxSaveCatalog>(this));
	Initial->Version = 2;
	if (!LegacySlot.IsEmpty() && UGameplayStatics::DoesSaveGameExist(LegacySlot, UserIndex))
	{
		TStrongObjectPtr<ULxGameSaveData> Legacy(Cast<ULxGameSaveData>(LxSaveFile::Read(LegacySlot, UserIndex)));
		if (!Legacy || Legacy->FormatVersion != 1) { LastError = TEXT("旧存档损坏或版本不兼容，未执行迁移。"); return false; }
		FLxSaveProfile World;
		World.ID = FGuid::NewGuid(); World.Name = TEXT("原地图存档"); World.Slot = NewSlot(TEXT("World")); World.SavedAt = FDateTime::UtcNow();
		TStrongObjectPtr<ULxGameSaveData> Map(DuplicateObject(Legacy.Get(), this));
		Map->Players.Reset();
		Map->WorldState.WorldID = World.ID;
		World.CreatedAt = Map->WorldState.CreatedAt; World.LastOpenedAt = Map->WorldState.LastOpenedAt;
		World.LastPlayedAt = World.LastOpenedAt; World.TotalPlaySeconds = Map->WorldState.TotalPlaySeconds;
		TArray<FGameplayTag> Keys;
		Legacy->Players.GetKeys(Keys);
		Keys.Sort([](const FGameplayTag& A, const FGameplayTag& B) { return A.ToString() < B.ToString(); });
		for (const FGameplayTag& Key : Keys)
		{
			TStrongObjectPtr<ULxCharacterProfileSave> Character(NewObject<ULxCharacterProfileSave>(this));
			Character->Version = 2;
			Character->ID = FGuid::NewGuid(); Character->Record = Legacy->Players[Key];
			Character->Record.CharacterIndex = Character->ID;
			FLxPlayerLogoutLocation Location;
			if (Character->Record.bHasSavedTransform && Location.Capture(Character->Record.SavedTransform, Character->Record.LevelPath))
				Map->WorldState.RecordPlayerLocation(Character->ID, !Map->WorldState.HostLocation.IsValid(), Location);
			Character->Record.ClearLegacyLocation();
			FLxSaveProfile Entry;
			Entry.ID = Character->ID; Entry.Name = Key.ToString(); Entry.Slot = NewSlot(TEXT("Character"));
			Entry.LastWorldID = World.ID; Entry.SavedAt = World.SavedAt;
			if (!WriteVerifiedSnapshot(Character.Get(), Entry.Slot, UserIndex, LastError)) return false;
			Initial->Characters.Add(Entry);
		}
		if (!WriteVerifiedSnapshot(Map.Get(), World.Slot, UserIndex, LastError)) return false;
		Initial->Worlds.Add(World);
		// 旧档没有最后游玩索引，只提供稳定的默认选择，不伪造游玩记录。
	}
	return CommitCatalog(Initial.Get());
}

bool ULxSaveProfileStore::MigrateWorldLocations()
{
	if (!Catalog || Catalog->Version >= 2) return Catalog != nullptr;
	return RewriteSnapshots();
}

bool ULxSaveProfileStore::CompactStorage()
{
	if (!Catalog) { LastError = TEXT("尚未加载存档目录。"); return false; }
	// 两次都写独立新快照，使两个目录各有可恢复的压缩数据，而不是共享唯一快照。
	return RewriteSnapshots() && RewriteSnapshots();
}

bool ULxSaveProfileStore::RewriteSnapshots()
{
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this)); Next->Version = 2;
	for (FLxSaveProfile& WorldEntry : Next->Worlds)
	{
		TStrongObjectPtr<ULxGameSaveData> Map(ReadWorld(WorldEntry.ID)); if (!Map) return false;
		const FLxSaveProfile* Host = nullptr;
		for (const FLxSaveProfile& Candidate : Catalog->Characters)
		{
			if (Candidate.LastWorldID != WorldEntry.ID && !(Catalog->LastWorldID == WorldEntry.ID && Catalog->LastCharacterID == Candidate.ID)) continue;
			if (!Host || (Catalog->LastWorldID == WorldEntry.ID && Catalog->LastCharacterID == Candidate.ID)
				|| (Host->ID != Catalog->LastCharacterID && Candidate.SavedAt > Host->SavedAt)) Host = &Candidate;
		}
		if (!Map->WorldState.HostLocation.IsValid() && Host)
		{
			TStrongObjectPtr<ULxCharacterProfileSave> Old(Cast<ULxCharacterProfileSave>(LxSaveFile::Read(Host->Slot, UserIndex)));
			if (Old && Old->Record.bHasSavedTransform) Map->WorldState.HostLocation.Capture(Old->Record.SavedTransform, Old->Record.LevelPath);
		}
		WorldEntry.CreatedAt = Map->WorldState.CreatedAt; WorldEntry.LastOpenedAt = Map->WorldState.LastOpenedAt;
		WorldEntry.LastPlayedAt = WorldEntry.LastOpenedAt; WorldEntry.TotalPlaySeconds = Map->WorldState.TotalPlaySeconds;
		WorldEntry.Slot = NewSlot(TEXT("World"));
		if (!WriteVerifiedSnapshot(Map.Get(), WorldEntry.Slot, UserIndex, LastError)) return false;
	}
	for (FLxSaveProfile& Entry : Next->Characters)
	{
		TStrongObjectPtr<ULxCharacterProfileSave> Character(Cast<ULxCharacterProfileSave>(LxSaveFile::Read(Entry.Slot, UserIndex)));
		if (!Character) { LastError = TEXT("旧角色档读取失败，未提交位置迁移。"); return false; }
		Character->Version = 2; Character->Record.CharacterIndex = Entry.ID; Character->Record.ClearLegacyLocation();
		Entry.Slot = NewSlot(TEXT("Character"));
		if (!WriteVerifiedSnapshot(Character.Get(), Entry.Slot, UserIndex, LastError)) return false;
	}
	return CommitCatalog(Next.Get());
}

bool ULxSaveProfileStore::ImportCharacterArchive(const FString& Json)
{
	if (!Catalog || ArchiveWriter.IsBound()) return false;
	const auto ImportTag = FJsonObjectConverter::CustomImportCallback::CreateStatic(&ImportRedirectedTag);
	FLxAccountCharacterArchive Archive;
	// 新账号的零版本可以返回空内容，已有账号即使删除了所有角色也有格式化快照。
	if ((!Json.IsEmpty() && !FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Archive, 0, CPF_Transient, false, nullptr, &ImportTag))
		|| Archive.Version != 1)
	{
		LastError = TEXT("服务器角色存档格式无效。");
		return false;
	}
	if (Archive.Characters.IsEmpty() && Catalog->Characters.IsEmpty()) return true;

	TSet<FGuid> IDs;
	for (FLxAccountCharacterRecord& Entry : Archive.Characters)
	{
		if (!Entry.ID.IsValid() || IDs.Contains(Entry.ID) || Entry.Name.TrimStartAndEnd().IsEmpty()
			|| Entry.Record.CharacterIndex != Entry.ID || !Entry.Record.SaveID.IsValid())
		{
			LastError = TEXT("服务器角色存档身份无效或重复。");
			return false;
		}
		if (!LxCharacterRace::ResolveCharacterRecord(Entry.Record, LastError)) return false;
		IDs.Add(Entry.ID);
	}

	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	Next->Characters.Reset();
	for (const FLxAccountCharacterRecord& Entry : Archive.Characters)
	{
		TStrongObjectPtr<ULxCharacterProfileSave> Saved(NewObject<ULxCharacterProfileSave>(this));
		Saved->Version = 2;
		Saved->ID = Entry.ID;
		Saved->Record = Entry.Record;
		Saved->Record.ClearLegacyLocation();
		FLxSaveProfile& Profile = Next->Characters.AddDefaulted_GetRef();
		if (const FLxSaveProfile* Previous = FindProfile(Catalog->Characters, Entry.ID)) Profile = *Previous;
		Profile.ID = Entry.ID;
		Profile.Name = Entry.Name;
		Profile.Slot = NewSlot(TEXT("Character"));
		Profile.SavedAt = FDateTime::UtcNow();
		if (!WriteVerifiedSnapshot(Saved.Get(), Profile.Slot, UserIndex, LastError)) return false;
	}
	if (!IDs.Contains(Next->LastCharacterID)) Next->LastCharacterID.Invalidate();
	if (!CommitCatalog(Next.Get())) return false;
	AccountDedicatedLocations.Reset();
	for (const FLxAccountCharacterRecord& Entry : Archive.Characters)
		if (Entry.DedicatedLocation.IsValid()) AccountDedicatedLocations.Add(Entry.ID, Entry.DedicatedLocation);
	return true;
}

bool ULxSaveProfileStore::WriteCharacterArchive(const ULxSaveCatalog& Next)
{
	if (!ArchiveWriter.IsBound()) return true;
	if (Catalog && Catalog->Characters.Num() == Next.Characters.Num()
		&& !Next.Characters.ContainsByPredicate([this](const FLxSaveProfile& Entry)
		{
			const FLxSaveProfile* Old = FindProfile(Catalog->Characters, Entry.ID);
			return !Old || Old->Slot != Entry.Slot || Old->Name != Entry.Name;
		})) return true;

	FLxAccountCharacterArchive Archive;
	for (const FLxSaveProfile& Profile : Next.Characters)
	{
		TStrongObjectPtr<ULxCharacterProfileSave> Saved(Cast<ULxCharacterProfileSave>(LxSaveFile::Read(Profile.Slot, UserIndex)));
		if (!Saved || Saved->ID != Profile.ID || Saved->Record.CharacterIndex != Profile.ID)
		{
			LastError = TEXT("角色档案无法打包同步。");
			return false;
		}
		FLxAccountCharacterRecord& Entry = Archive.Characters.AddDefaulted_GetRef();
		Entry.ID = Profile.ID;
		Entry.Name = Profile.Name;
		if (const auto* Location = AccountDedicatedLocations.Find(Profile.ID)) Entry.DedicatedLocation = *Location;
		Entry.Record = Saved->Record;
		Entry.Record.ClearLegacyLocation();
	}
	FString Json;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Archive, Json, 0, CPF_Transient, 0, nullptr, false))
	{
		LastError = TEXT("角色档案无法编码为同步数据。");
		return false;
	}
	return ArchiveWriter.Execute(Json, LastError);
}

bool ULxSaveProfileStore::CommitCatalog(ULxSaveCatalog* Next)
{
	Next->Revision = Catalog ? Catalog->Revision + 1 : 1;
	if (!WriteCharacterArchive(*Next)) return false;
	const int32 NextSide = 1 - CatalogSide;
	const FString Slot = Prefix + FString::Printf(TEXT("_Catalog_%d"), NextSide);
	TStrongObjectPtr<ULxSaveCatalog> Replaced(Cast<ULxSaveCatalog>(LxSaveFile::Read(Slot, UserIndex)));
	if (!LxSaveFile::Write(Next, Slot, UserIndex)) { LastError = TEXT("存档目录写入失败，上次完整存档仍可使用。"); return false; }
	TStrongObjectPtr<ULxSaveCatalog> Verified(Cast<ULxSaveCatalog>(LxSaveFile::Read(Slot, UserIndex)));
	if (!Verified || Verified->Revision != Next->Revision || !ValidateCatalog(Verified.Get()))
	{
		LastError = TEXT("存档写入校验失败，已保留上次完整存档。"); return false;
	}
	// 仅清理被淘汰目录独占的快照，当前提交和上一份可恢复提交始终保留。
	TSet<FString> RetainedSlots;
	for (const ULxSaveCatalog* Kept : { Catalog.Get(), Verified.Get() })
	{
		if (!Kept) continue;
		for (const FLxSaveProfile& Entry : Kept->Characters) RetainedSlots.Add(Entry.Slot);
		for (const FLxSaveProfile& Entry : Kept->Worlds) RetainedSlots.Add(Entry.Slot);
	}
	if (Replaced)
	{
		TArray<FLxSaveProfile> OldEntries = Replaced->Characters;
		OldEntries.Append(Replaced->Worlds);
		for (const FLxSaveProfile& Entry : OldEntries)
		{
			if (!RetainedSlots.Contains(Entry.Slot) && (Entry.Slot.StartsWith(Prefix + TEXT("_Character_")) || Entry.Slot.StartsWith(Prefix + TEXT("_World_")))
				&& !Entry.Slot.Contains(TEXT("/")) && !Entry.Slot.Contains(TEXT("\\"))) UGameplayStatics::DeleteGameInSlot(Entry.Slot, UserIndex);
		}
	}
	Catalog = Verified.Get(); CatalogSide = NextSide; LastError.Reset();
	return true;
}

ULxCharacterProfileSave* ULxSaveProfileStore::ReadCharacter(const FGuid& ID)
{
	const FLxSaveProfile* Entry = Catalog ? FindProfile(Catalog->Characters, ID) : nullptr;
	ULxCharacterProfileSave* Data = Entry ? Cast<ULxCharacterProfileSave>(LxSaveFile::Read(Entry->Slot, UserIndex)) : nullptr;
	if (!Data || (Data->Version != 1 && Data->Version != 2) || Data->ID != ID) { LastError = TEXT("角色存档读取失败。"); return nullptr; }
	Data->Record.CharacterIndex = ID; Data->Record.ClearLegacyLocation();
	LastError.Reset(); return Data;
}

ULxGameSaveData* ULxSaveProfileStore::ReadWorld(const FGuid& WorldID)
{
	const FLxSaveProfile* Entry = Catalog ? FindProfile(Catalog->Worlds, WorldID) : nullptr;
	auto* Data = Entry ? Cast<ULxGameSaveData>(LxSaveFile::Read(Entry->Slot, UserIndex)) : nullptr;
	if (!Data || Data->FormatVersion != 1 || !Data->Players.IsEmpty()
		|| (Data->WorldState.WorldID.IsValid() && Data->WorldState.WorldID != WorldID))
	{ LastError = TEXT("地图存档读取失败。"); return nullptr; }
	Data->WorldState.WorldID = WorldID;
	if (Data->WorldState.CreatedAt.GetTicks() == 0) Data->WorldState.CreatedAt = Entry->CreatedAt;
	if (Data->WorldState.LastOpenedAt.GetTicks() == 0)
		Data->WorldState.LastOpenedAt = Entry->LastOpenedAt.GetTicks() > 0 ? Entry->LastOpenedAt : Entry->LastPlayedAt;
	Data->WorldState.TotalPlaySeconds = FMath::RoundToDouble(FMath::Max(Data->WorldState.TotalPlaySeconds, Entry->TotalPlaySeconds) * 100.00) / 100.00;
	LastError.Reset(); return Data;
}

ULxGameSaveData* ULxSaveProfileStore::ReadSession(const FGuid& CharacterID, const FGuid& WorldID)
{
	TStrongObjectPtr<ULxCharacterProfileSave> Character(ReadCharacter(CharacterID));
	ULxGameSaveData* Session = ReadWorld(WorldID);
	if (!Character || !Session || Session->FormatVersion != 1 || !Session->Players.IsEmpty())
	{
		LastError = TEXT("角色或地图存档读取失败，无法进入游戏。"); return nullptr;
	}
	Session->Players.Add(Character->Record.SaveID, Character->Record);
	LastError.Reset(); return Session;
}

FGuid ULxSaveProfileStore::CreateCharacter(const FString& Name, const FLxCharacterSaveRecord& Record)
{
	if (!Catalog || Name.TrimStartAndEnd().IsEmpty() || !Record.SaveID.IsValid()) return FGuid();
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	TStrongObjectPtr<ULxCharacterProfileSave> Saved(NewObject<ULxCharacterProfileSave>(this));
	Saved->Version = 2;
	Saved->ID = FGuid::NewGuid(); Saved->Record = Record;
	Saved->Record.CharacterIndex = Saved->ID; Saved->Record.ClearLegacyLocation();
	FLxSaveProfile Entry;
	Entry.ID = Saved->ID; Entry.Name = Name.TrimStartAndEnd(); Entry.Slot = NewSlot(TEXT("Character")); Entry.SavedAt = FDateTime::UtcNow();
	Entry.CreatedAt = Entry.SavedAt;
	Next->Characters.Add(Entry);
	if (!WriteVerifiedSnapshot(Saved.Get(), Entry.Slot, UserIndex, LastError) || !CommitCatalog(Next.Get())) return FGuid();
	return Entry.ID;
}

bool ULxSaveProfileStore::DeleteCharacter(const FGuid& CharacterID)
{
	if (!Catalog || !FindProfile(Catalog->Characters, CharacterID))
	{ LastError = TEXT("所选角色已不存在。"); return false; }
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	Next->Characters.RemoveAll([&CharacterID](const FLxSaveProfile& Entry) { return Entry.ID == CharacterID; });
	if (Next->LastCharacterID == CharacterID) Next->LastCharacterID.Invalidate();
	// 沿用现有双目录回收，不提前移除上一完整目录恢复所需的快照。
	return CommitCatalog(Next.Get());
}

FGuid ULxSaveProfileStore::CreateWorld(const FString& Name)
{
	if (!Catalog || Name.TrimStartAndEnd().IsEmpty()) return FGuid();
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	TStrongObjectPtr<ULxGameSaveData> Saved(NewObject<ULxGameSaveData>(this));
	FLxSaveProfile Entry;
	Entry.ID = FGuid::NewGuid(); Entry.Name = Name.TrimStartAndEnd(); Entry.Slot = NewSlot(TEXT("World")); Entry.SavedAt = FDateTime::UtcNow();
	Entry.CreatedAt = Entry.SavedAt;
	Next->Worlds.Add(Entry);
	Saved->WorldState.WorldID = Entry.ID; Saved->WorldState.CreatedAt = Entry.CreatedAt;
	if (!WriteVerifiedSnapshot(Saved.Get(), Entry.Slot, UserIndex, LastError) || !CommitCatalog(Next.Get())) return FGuid();
	return Entry.ID;
}

bool ULxSaveProfileStore::DeleteWorld(const FGuid& WorldID)
{
	if (!Catalog || !FindProfile(Catalog->Worlds, WorldID))
	{
		LastError = TEXT("所选地图存档已不存在。"); return false;
	}
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	Next->Worlds.RemoveAll([&WorldID](const FLxSaveProfile& Entry) { return Entry.ID == WorldID; });
	for (FLxSaveProfile& Entry : Next->Characters)
		if (Entry.LastWorldID == WorldID) Entry.LastWorldID.Invalidate();
	if (Next->LastWorldID == WorldID) Next->LastWorldID.Invalidate();
	// 沿用双目录提交；上一份完整目录所需的快照由原有回收策略保留。
	return CommitCatalog(Next.Get());
}

bool ULxSaveProfileStore::RecordWorldVisit(const FGuid& WorldID, const FGuid& CharacterID)
{
	if (!Catalog || !FindProfile(Catalog->Worlds, WorldID)) return false;
	TStrongObjectPtr<ULxGameSaveData> Map(ReadWorld(WorldID)); if (!Map) return false;
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	FLxSaveProfile* Entry = Next->Worlds.FindByPredicate([&WorldID](const FLxSaveProfile& Profile) { return Profile.ID == WorldID; });
	Map->WorldState.LastOpenedAt = FDateTime::UtcNow(); Entry->LastOpenedAt = Entry->LastPlayedAt = Map->WorldState.LastOpenedAt;
	if (auto* Role = Next->Characters.FindByPredicate([&CharacterID](const FLxSaveProfile& Profile) { return Profile.ID == CharacterID; }))
		Role->LastPlayedAt = Map->WorldState.LastOpenedAt;
	Entry->Slot = NewSlot(TEXT("World"));
	if (!WriteVerifiedSnapshot(Map.Get(), Entry->Slot, UserIndex, LastError)) return false;
	return CommitCatalog(Next.Get());
}

bool ULxSaveProfileStore::SaveSession(const FGuid& CharacterID, const FGuid& WorldID, const ULxGameSaveData* Session, double AdditionalPlaySeconds)
{
	if (!Catalog || !Session || Session->Players.Num() != 1 || !FindProfile(Catalog->Characters, CharacterID)
		|| !FindProfile(Catalog->Worlds, WorldID) || (Session->WorldState.WorldID.IsValid() && Session->WorldState.WorldID != WorldID)
		|| !FMath::IsFinite(AdditionalPlaySeconds) || AdditionalPlaySeconds < 0.00)
	{ LastError = TEXT("当前角色、地图组合或游玩时间无效。"); return false; }
	TStrongObjectPtr<ULxCharacterProfileSave> Old(ReadCharacter(CharacterID));
	TStrongObjectPtr<ULxGameSaveData> StoredWorld(ReadWorld(WorldID)); if (!StoredWorld) return false;
	const FLxCharacterSaveRecord* Record = Old ? Session->Players.Find(Old->Record.SaveID) : nullptr;
	if (!Record || Record->SaveID != Old->Record.SaveID || (Record->CharacterIndex.IsValid() && Record->CharacterIndex != CharacterID))
	{ LastError = TEXT("角色身份不匹配，已阻止覆盖存档。"); return false; }
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	FLxSaveProfile* CharacterEntry = Next->Characters.FindByPredicate([&](const FLxSaveProfile& E) { return E.ID == CharacterID; });
	FLxSaveProfile* WorldEntry = Next->Worlds.FindByPredicate([&](const FLxSaveProfile& E) { return E.ID == WorldID; });
	TStrongObjectPtr<ULxCharacterProfileSave> Character(NewObject<ULxCharacterProfileSave>(this));
	Character->Version = 2;
	Character->ID = CharacterID; Character->Record = *Record;
	Character->Record.CharacterIndex = CharacterID; Character->Record.ClearLegacyLocation();
	TStrongObjectPtr<ULxGameSaveData> World(DuplicateObject(Session, this));
	World->Players.Reset();
	World->WorldState.WorldID = WorldID; World->WorldState.CreatedAt = StoredWorld->WorldState.CreatedAt;
	// 打开时间首次落盘失败时，允许下一次完整保存补交会话中已记录的时间。
	World->WorldState.LastOpenedAt = FMath::Max(StoredWorld->WorldState.LastOpenedAt, Session->WorldState.LastOpenedAt);
	World->WorldState.TotalPlaySeconds = FMath::RoundToDouble((FMath::Max(0.00, StoredWorld->WorldState.TotalPlaySeconds) + AdditionalPlaySeconds) * 100.00) / 100.00;
	if (!World->WorldState.HostLocation.IsValid()) World->WorldState.HostLocation = StoredWorld->WorldState.HostLocation;
	for (const auto& Pair : StoredWorld->WorldState.ClientLocations)
		if (!World->WorldState.ClientLocations.Contains(Pair.Key)) World->WorldState.ClientLocations.Add(Pair.Key, Pair.Value);
	CharacterEntry->Slot = NewSlot(TEXT("Character")); WorldEntry->Slot = NewSlot(TEXT("World"));
	CharacterEntry->SavedAt = WorldEntry->SavedAt = FDateTime::UtcNow();
	WorldEntry->CreatedAt = World->WorldState.CreatedAt; WorldEntry->LastOpenedAt = World->WorldState.LastOpenedAt;
	WorldEntry->LastPlayedAt = WorldEntry->LastOpenedAt; WorldEntry->TotalPlaySeconds = World->WorldState.TotalPlaySeconds;
	CharacterEntry->LastWorldID = WorldID;
	CharacterEntry->LastPlayedAt = FMath::Max(CharacterEntry->LastPlayedAt, Session->WorldState.LastOpenedAt);
	// 最近组合与完整快照原子提交，继续游戏始终指向最后一次成功保存的会话。
	Next->LastCharacterID = CharacterID; Next->LastWorldID = WorldID;
	if (!WriteVerifiedSnapshot(Character.Get(), CharacterEntry->Slot, UserIndex, LastError)
		|| !WriteVerifiedSnapshot(World.Get(), WorldEntry->Slot, UserIndex, LastError)) return false;
	return CommitCatalog(Next.Get());
}

bool ULxSaveProfileStore::SaveCharacterOnly(const FGuid& CharacterID, const FLxCharacterSaveRecord& Record)
{
    TStrongObjectPtr<ULxCharacterProfileSave> Old(ReadCharacter(CharacterID));
    if (!Catalog || !Old || CharacterID != Record.CharacterIndex || Record.SaveID != Old->Record.SaveID
        || Record.CharacterConfigID != Old->Record.CharacterConfigID)
    { LastError = TEXT("回传角色身份不匹配，已阻止覆盖存档。"); return false; }
    TStrongObjectPtr<ULxCharacterProfileSave> Saved(NewObject<ULxCharacterProfileSave>(this));
    Saved->Version = 2; Saved->ID = CharacterID; Saved->Record = Record; Saved->Record.ClearLegacyLocation();
    TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
    auto* Entry = Next->Characters.FindByPredicate([&](const FLxSaveProfile& Item) { return Item.ID == CharacterID; });
    if (!Entry) return false;
    Entry->Slot = NewSlot(TEXT("Character")); Entry->SavedAt = FDateTime::UtcNow();
    if (!WriteVerifiedSnapshot(Saved.Get(), Entry->Slot, UserIndex, LastError)) return false;
    return CommitCatalog(Next.Get());
}

bool ULxSaveProfileStore::MarkPlayed(const FGuid& CharacterID, const FGuid& WorldID)
{
	if (!Catalog || !FindProfile(Catalog->Characters, CharacterID) || !FindProfile(Catalog->Worlds, WorldID)) return false;
	TStrongObjectPtr<ULxSaveCatalog> Next(DuplicateObject(Catalog.Get(), this));
	Next->LastCharacterID = CharacterID; Next->LastWorldID = WorldID;
	return CommitCatalog(Next.Get());
}
