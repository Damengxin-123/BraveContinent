#pragma once
#include "DynamicMesh/DynamicMesh3.h"
namespace ContinentProxy
{
/** 密集岛岸、洞口和高曲率地形保留原三角形，其余区域合并为四十米单元。 */
bool CompactTerrainSurface(const UE::Geometry::FDynamicMesh3& Source, UE::Geometry::FDynamicMesh3& Out);
}
