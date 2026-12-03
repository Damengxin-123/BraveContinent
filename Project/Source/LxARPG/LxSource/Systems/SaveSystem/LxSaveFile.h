#pragma once

#include "CoreMinimal.h"

class USaveGame;

/** 统一存档封套，兼容旧未压缩文件，新文件按收益自动压缩并保留完整性校验。 */
namespace LxSaveFile
{
	/** 在内存中编码存档，不写磁盘；压缩收益不足时保留旧的未压缩封套。 */
	LXARPG_API bool Encode(USaveGame* Data, TArray<uint8>& OutBytes);
	/** 校验封套并解压，兼容第一版文件；损坏数据不交给引擎反序列化。 */
	LXARPG_API USaveGame* Decode(const TArray<uint8>& Bytes);
	/** 读取并校验完整封套；损坏文件返回空对象，调用方不得覆盖它。 */
	LXARPG_API USaveGame* Read(const FString& Slot, int32 UserIndex);
	/** 序列化并写入完整封套；业务通过新槽位和目录提交实现快照切换。 */
	LXARPG_API bool Write(USaveGame* Data, const FString& Slot, int32 UserIndex);
}
