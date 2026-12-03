#include "LxSaveFile.h"

#include "GameFramework/SaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Misc/Compression.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	/** 与原单槽存档保持一致的封套标识。 */
	constexpr uint32 SaveFileMagic = 0x4C585356;
	/** 第一版保存原始引擎数据，第二版保存 Zlib 压缩数据。 */
	constexpr uint32 RawFileVersion = 1, CompressedFileVersion = 2;
	/** 旧头部保持不变，压缩文件额外保存原始长度及原始校验码。 */
	constexpr int32 RawHeaderSize = 16, CompressedHeaderSize = 24;
	/** 限制异常长度，避免损坏的头部导致不受限的解压内存分配。 */
	constexpr int32 MaximumPayloadSize = 256 * 1024 * 1024;
}

USaveGame* LxSaveFile::Decode(const TArray<uint8>& Bytes)
{
	if (Bytes.Num() <= RawHeaderSize || Bytes.Num() - RawHeaderSize > MaximumPayloadSize) return nullptr;
	FMemoryReader Reader(Bytes);
	uint32 FileMagic = 0, FileVersion = 0, Checksum = 0;
	int32 Size = 0;
	Reader << FileMagic << FileVersion << Size << Checksum;
	const int32 HeaderSize = FileVersion == RawFileVersion ? RawHeaderSize : CompressedHeaderSize;
	if (Reader.IsError() || FileMagic != SaveFileMagic || (FileVersion != RawFileVersion && FileVersion != CompressedFileVersion)
		|| Size <= 0 || Size != Bytes.Num() - HeaderSize
		|| Checksum != FCrc::MemCrc32(Bytes.GetData() + HeaderSize, Size)) return nullptr;
	TArray<uint8> Payload;
	if (FileVersion == RawFileVersion) Payload.Append(Bytes.GetData() + HeaderSize, Size);
	else
	{
		int32 UncompressedSize = 0; uint32 UncompressedChecksum = 0;
		Reader << UncompressedSize << UncompressedChecksum;
		if (Reader.IsError() || UncompressedSize <= 0 || UncompressedSize > MaximumPayloadSize) return nullptr;
		Payload.SetNumUninitialized(UncompressedSize);
		if (!FCompression::UncompressMemory(NAME_Zlib, Payload.GetData(), static_cast<int64>(Payload.Num()), Bytes.GetData() + HeaderSize, static_cast<int64>(Size))
			|| UncompressedChecksum != FCrc::MemCrc32(Payload.GetData(), Payload.Num())) return nullptr;
	}
	return UGameplayStatics::LoadGameFromMemory(Payload);
}

bool LxSaveFile::Encode(USaveGame* Data, TArray<uint8>& OutBytes)
{
	TArray<uint8> Payload;
	if (!Data || !UGameplayStatics::SaveGameToMemory(Data, Payload) || Payload.IsEmpty() || Payload.Num() > MaximumPayloadSize) return false;
	TArray<uint8> Compressed;
	int64 CompressedSize = 0;
	bool bCompressed = false;
	if (FCompression::CompressMemoryBound(NAME_Zlib, CompressedSize, static_cast<int64>(Payload.Num())) && CompressedSize > 0 && CompressedSize <= MAX_int32)
	{
		Compressed.SetNumUninitialized(static_cast<int32>(CompressedSize));
		// 至少节约六十四字节才采用压缩，避免小文件反而增加封套开销。
		bCompressed = FCompression::CompressMemory(NAME_Zlib, Compressed.GetData(), CompressedSize, Payload.GetData(), static_cast<int64>(Payload.Num()))
			&& CompressedSize + CompressedHeaderSize + 64 < Payload.Num() + RawHeaderSize;
		if (bCompressed) Compressed.SetNum(static_cast<int32>(CompressedSize));
	}
	const TArray<uint8>& Stored = bCompressed ? Compressed : Payload;
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	uint32 FileMagic = SaveFileMagic, FileVersion = bCompressed ? CompressedFileVersion : RawFileVersion;
	uint32 Checksum = FCrc::MemCrc32(Stored.GetData(), Stored.Num());
	int32 Size = Stored.Num();
	Writer << FileMagic << FileVersion << Size << Checksum;
	if (bCompressed)
	{
		int32 UncompressedSize = Payload.Num(); uint32 UncompressedChecksum = FCrc::MemCrc32(Payload.GetData(), Payload.Num());
		Writer << UncompressedSize << UncompressedChecksum;
	}
	Writer.Serialize(const_cast<uint8*>(Stored.GetData()), Size);
	if (Writer.IsError()) return false;
	OutBytes = MoveTemp(Bytes); return true;
}

USaveGame* LxSaveFile::Read(const FString& Slot, int32 UserIndex)
{
	TArray<uint8> Bytes;
	return UGameplayStatics::DoesSaveGameExist(Slot, UserIndex) && UGameplayStatics::LoadDataFromSlot(Bytes, Slot, UserIndex) ? Decode(Bytes) : nullptr;
}

bool LxSaveFile::Write(USaveGame* Data, const FString& Slot, int32 UserIndex)
{
	TArray<uint8> Bytes;
	return !Slot.IsEmpty() && Encode(Data, Bytes) && UGameplayStatics::SaveDataToSlot(Bytes, Slot, UserIndex);
}
