#include "LxAttributeCoreType.h"

#include "Engine/Texture2D.h"

FSlateBrush FLxAttributeIconConfig::MakeBrush() const
{
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
	if (!Texture) return Brush;

	// 编辑器限制不能约束脚本或旧数据，运行时再次校验图集区域以避免绘制错误图块。
	const bool bValidRegion = FMath::IsFinite(UVMin.X) && FMath::IsFinite(UVMin.Y)
		&& FMath::IsFinite(UVMax.X) && FMath::IsFinite(UVMax.Y)
		&& UVMin.X >= 0.0 && UVMin.Y >= 0.0 && UVMax.X <= 1.0 && UVMax.Y <= 1.0
		&& UVMax.X > UVMin.X && UVMax.Y > UVMin.Y;
	if (!bValidRegion) return Brush;

	Brush.SetResourceObject(Texture.Get());
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = FVector2D(24.0, 24.0);
	Brush.SetUVRegion(FBox2f(FVector2f(UVMin), FVector2f(UVMax)));
	return Brush;
}
