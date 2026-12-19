#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"

class UStaticMesh;

/** 在镜头附近按建筑、铺装的实际组件和实例位置登记地形草禁种区域。 */
struct FBCGrassFootprints
{
public:
	/** 退出关卡时释放本草甸登记的原生排草盒。 */
	~FBCGrassFootprints();
	/** 移动视点或编辑场景后更新占地；返回真时需刷新原有近景草甸。 */
	bool Update(UWorld& World, const FVector& View);
	/** 判断一个草根位置是否落在建筑投影内。 */
	bool Contains(const FVector& Position) const;
private:
	/** 以整米坐标保存横向连续的占地条带和允许排草的最高标高。 */
	struct FStrip
	{
		int32 X0, X1, Y, Top, Y1;
		bool operator==(const FStrip&) const = default;
		friend uint32 GetTypeHash(const FStrip& S)
		{
			return HashCombineFast(HashCombineFast(S.X0,S.X1),HashCombineFast(S.Y,HashCombineFast(S.Top,S.Y1)));
		}
	};
	/** 上次核对后的条带，每个引擎排除盒有独立的生命周期。 */
	TMap<FStrip,TStrongObjectPtr<UObject>> Active;
	/** 共享网格只分类一次，重复使用的植被和建筑无需逐次匹配名称。 */
	TMap<TWeakObjectPtr<UStaticMesh>,bool> MeshKinds;
	/** 下一次检查的实时时刻，单位为秒。 */
	double NextCheck = 0.00;
};
