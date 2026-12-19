#pragma once
#include "CoreMinimal.h"
class UStaticMeshComponent;
namespace UE::Geometry { class FDynamicMesh3; }
namespace UE::MeshPartition { class UMeshProviderModifier; }

namespace ContinentProxy
{
/** 找到同一地形层内与基底相交的生成网格。 */
TArray<UStaticMeshComponent*> Find(UE::MeshPartition::UMeshProviderModifier* Base);
/** 判断一对一分块，可在拖动时临时替换其可见表面。 */
bool IsDedicated(const FBox& SourceBounds, const FBox& ProxyBounds);
/** 将已提交的高度同步到远景包；旧网格用于共享远景的局部位移。 */
void Update(UE::MeshPartition::UMeshProviderModifier* Base, const UE::Geometry::FDynamicMesh3* Before,
    const UE::Geometry::FDynamicMesh3& After, bool bCompact = false);
}
