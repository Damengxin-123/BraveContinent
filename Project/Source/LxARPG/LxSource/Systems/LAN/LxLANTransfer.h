#pragma once

#include "CoreMinimal.h"
#include "LxARPG/LxSource/Systems/SaveSystem/LxCharacterSaveData.h"

/** 局域网角色快照的有界编码与顺序分块接收，不包含地图数据。 */
namespace LxLANTransfer
{
    /** 每块限制为十二千字节，避免可靠消息队列被大存档一次填满。 */
    constexpr int32 ChunkSize = 12000;
    /** 单次角色快照最多四兆字节，拒绝无界网络缓存。 */
    constexpr int32 MaxBytes = 4 * 1024 * 1024;
    /** 本版本的局域网协议标记，主机发现时过滤不兼容版本。 */
    inline const FString Protocol = TEXT("LxARPG_LAN_1");
    /** 编码具有固定身份的完整个人进度，沿用存档校验封套。 */
    LXARPG_API bool Encode(const FLxCharacterSaveRecord& Record, TArray<uint8>& Bytes);
    /** 校验身份与数据规模；角色类型和存档标签始终从本机配置表解析。 */
    LXARPG_API bool Decode(const TArray<uint8>& Bytes, FLxCharacterSaveRecord& Record, FString& Error);

    /** 仅接收当前传输按序到达的数据，旧包和越界包均不改变缓存。 */
    struct LXARPG_API FReceiver
    {
        /** 当前传输身份，空值表示没有接收任务。 */
        FGuid ID;
        /** 预期的完整字节数。 */
        int32 Total = 0;
        /** 发送端提供的完整内容校验码。 */
        uint32 CRC = 0;
        /** 已收到的连续字节。 */
        TArray<uint8> Bytes;
        /** 建立有界接收任务，失败时保留原任务。 */
        bool Begin(const FGuid& InID, int32 InTotal, uint32 InCRC);
        /** 校验块的身份、偏移及长度后追加内容。 */
        bool Append(const FGuid& InID, int32 Offset, const TArray<uint8>& Chunk);
        /** 仅在内容长度和校验码均吻合时返回完成。 */
        bool IsComplete() const;
        /** 清理传输身份与内存。 */
        void Reset();
    };
}
