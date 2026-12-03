"""从设计工具的布局与双峰海岛的高程备份生成米制高程、线性群系遮罩。"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image
from shapely import Polygon, contains_xy


# 数组列对应 X，行对应 Y，不翻转设计图。网格四边均延伸到海底。
X0, Y0, STEP = -1152.00, -896.00, 5.00
X = X0 + STEP * np.arange(1025, dtype=np.float32)[None, :]
Y = Y0 + STEP * np.arange(1281, dtype=np.float32)[:, None]
SHAPE = Y.size, X.size
SAVED = Path(__file__).resolve().parents[2] / "Saved"
# 长期保存的输入快照，使清理 Saved 不影响重新生成。
SOURCE = Path(__file__).resolve().parents[3] / "美术资源" / "地形" / "勇者大陆"


def smooth(lo, hi, value):
    """在两端以零导数衔接，允许反向渐变。"""
    t = np.clip((value - lo) / (hi - lo), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def waves(seed, span):
    """叠加不同方向、波长和相位的波形，避免接缝及轴向重复纹理。"""
    rng = np.random.default_rng(seed)
    z = np.zeros(SHAPE, np.float32)
    for i in range(8):
        angle = (i + rng.random()) * np.pi / 8
        k = np.pi * 2 * rng.uniform(0.72, 1.32) / span
        phase = X * float(k * np.cos(angle)) + Y * float(k * np.sin(angle))
        z += np.sin(phase + rng.uniform(-np.pi, np.pi))
    return np.tanh(z * 0.24)


def outline(polygon, reach):
    """仅圆滑折角附近的短段，保留山口、河道和突出的海岬。"""
    pts = np.array(polygon.exterior.coords[:-1])
    curve = []
    for i, p in enumerate(pts):
        u, v = pts[i - 1] - p, pts[(i + 1) % len(pts)] - p
        a, b = np.linalg.norm(u), np.linalg.norm(v)
        inset = min(reach, a * 0.32, b * 0.32)
        for t in np.linspace(0, 1, 5):
            curve.append(p + inset * ((1 - t)**2 * u / a + t**2 * v / b))
    rounded = Polygon(curve)
    return rounded if rounded.is_valid else polygon


def distance(polygon, x, y, cap=260.00):
    """计算轮廓的有符号距离，内部为正，仅在各边附近计算精确距离。"""
    dist2 = np.full(SHAPE, cap * cap, dtype=np.float32)
    pad = cap + 120.00  # 大于所有坐标扰动的最大幅度
    nodes = list(polygon.exterior.coords)
    for (ax, ay), (bx, by) in zip(nodes, nodes[1:]):
        ix = np.searchsorted(X[0], [min(ax, bx) - pad, max(ax, bx) + pad])
        iy = np.searchsorted(Y[:, 0], [min(ay, by) - pad, max(ay, by) + pad])
        region = np.s_[iy[0]:iy[1], ix[0]:ix[1]]
        px, py = x[region] - ax, y[region] - ay
        dx, dy = bx - ax, by - ay
        frac = np.clip((px * dx + py * dy) / max(dx * dx + dy * dy, 1e-10), 0, 1)
        current = dist2[region]
        np.minimum(current, (px - frac * dx)**2 + (py - frac * dy)**2, out=current)
    d = np.sqrt(dist2)
    return np.where(contains_xy(polygon, x, y), d, -d)


def island(source):
    """截取旧海岛的两峰和谷地，横向收窄，后山逐渐向白石山和天柱山展开。"""
    # 旧网格间距 2.50 米，存储值 32768 对应海拔零，每米 128 级。
    with Image.open(source) as image:
        old = np.asarray(image, dtype=np.float32)
    if old.shape != (1009, 505) or old.max() <= 32768:
        raise ValueError("需要双峰海岛的完整 505 × 1009 高程图")
    old = (old - 32768.0) / 128.0
    fan = smooth(-160.00, 120.00, Y)
    old_x = (X + 58.00 + 25.00 * fan) / (0.72 + 0.40 * fan) + 21.25
    old_y = (Y + 236.00) / 0.80 + 241.25
    u = np.clip((old_x + 630.00) / 2.50, 0, old.shape[1] - 1.001)
    v = np.clip((old_y + 630.00) / 2.50, 0, old.shape[0] - 1.001)
    i, j = u.astype(np.int32), v.astype(np.int32)
    fu, fv = u % 1.0, v % 1.0
    low = old[j, i] * (1 - fu) + old[j, i + 1] * fu
    high = old[j + 1, i] * (1 - fu) + old[j + 1, i + 1] * fu
    return low * (1 - fv) + high * fv


def build(layout, source):
    """合并地貌、岸坡、双峰与城镇平台，输出高度及四个独立的材料权重。"""
    regions = {s["name"]: Polygon(s["points"]) for s in layout if s["kind"] == "polygon"}
    mainland = regions["勇者大陆"].union(regions["海港城市-白石城"])
    # 城市与大陆在设计稿边线间存在极小缝隙，合并外环保证山口连通。
    mainland = Polygon(mainland.exterior)
    freshwater = regions["河流1"].union(regions["湖泊1"])
    radius = np.hypot(X + 50.00, Y + 550.00)
    wx = 52 * waves(1, 430) + 17 * waves(2, 170) + 4 * waves(3, 64)
    wy = 52 * waves(4, 430) + 17 * waves(5, 170) + 4 * waves(6, 64)
    harbor = smooth(240.00, 570.00, radius)
    sea = distance(outline(mainland, 106), X + wx * harbor, Y + wy * harbor)
    bank = -distance(outline(freshwater, 92), X + wx * 0.32, Y + wy * 0.32)
    dry = np.minimum(sea, bank)
    mx, my = X + wx * 0.72, Y + wy * 0.72
    white = distance(regions["白石山"], mx, my)
    pillar = distance(regions["天柱山山脉"], mx, my)
    desert = smooth(-62, 36, distance(regions["死亡沙漠"], mx, my))

    woodland, plains = np.zeros(SHAPE, np.float32), np.zeros(SHAPE, np.float32)
    for name, region in regions.items():
        if name.startswith(("森林", "普通平原")):
            target = woodland if name.startswith("森林") else plains
            np.maximum(target, smooth(-42, 52, distance(region, X + wx, Y + wy, 60)), out=target)
    broad, mid, fine = waves(7, 970), waves(8, 380), waves(9, 90)
    hills = 15.0 + 7.0 * broad + 4.8 * mid + 0.7 * fine
    hills += woodland * (12.0 + 9.5 * mid + 2.4 * fine)
    hills = hills * (1 - plains) + (10.0 + 2.4 * broad + 1.5 * mid) * plains
    # 连续弯曲的风成沙脊，波峰窄、波谷宽，靠近河岸逐渐变平。
    phase = (X + 0.31 * Y + 84.0 * broad + 29.0 * mid) * (2 * np.pi / 97.0)
    dunes = (0.5 + 0.5 * np.sin(phase + 0.32 * np.sin(phase)))**2
    hills += desert * ((8.0 + 5.0 * mid) * dunes + 2.0 * broad) * smooth(16, 82, bank)

    # 山体从边界外的坡麓渐起，内侧越宽峰脊越高。分叉区取较高轮廓，避免峰高叠加。
    white_profile = 175.0 * smooth(-112, 185, white)
    pillar_profile = 258.0 * smooth(-125, 220, pillar)
    mountain = np.maximum(white_profile, pillar_profile)
    ridge = 1.0 - np.abs(waves(10, 320) + fine * 0.13)
    ribs = 1.0 - np.abs(waves(11, 125))
    mountain *= 0.60 + broad * 0.28 + mid * 0.20 + ridge**2 * 0.29 + ribs**2 * 0.10
    mountain += smooth(18, 76, mountain) * (6.2 * fine + 2.4 * waves(12, 48))
    inland = hills + mountain
    # 旧峰保留原高程，前缘接入新城，谷地保持畅通，后缘自然接上两条山系。
    twin = np.maximum(6.00, island(source))
    influence = smooth(290, -25, Y) * smooth(470, 310, abs(X + 58))
    inland = inland * (1.0 - influence) + twin * influence
    # 双峰谷口留出从主城缓慢抬升的通道，通道后段沿山脚向西转。
    valley = smooth(76, 23, abs(X + 50 + 72 * smooth(-150, 240, Y)))
    valley *= smooth(440, 205, Y)
    valley_floor = 6.00 + 16 * smooth(-412, -104, Y) + 2 * mid * smooth(-100, 150, Y)
    inland = inland * (1 - valley) + valley_floor * valley
    inland = 6.00 + (inland - 6.00) * smooth(132, 200, radius)

    # 岸边保留连续缓坡，山岬有更短的滩地。深海底在矩形外缘统一沉至水下。
    sea_width = 58.0 + 66.0 * harbor + 13.0 * mid * harbor
    wet_width = np.where(sea < bank, sea_width, 74.0 + 30.0 * smooth(80, 195, inland))
    t = np.clip(dry / wet_width, 0, 1)
    land = inland * t**2 * (3 - 2 * t) + 0.067 * wet_width * t * (1 - t)**2
    sea_floor = -np.minimum(34.0, 0.13 * np.maximum(-sea, 0) + 13.0 * smooth(18, 180, -sea))
    bed = -np.minimum(11.0, 0.16 * np.maximum(-bank, 0))
    height = np.where(dry >= 0, land, np.minimum(sea_floor, bed)).astype(np.float32)

    # RGBA 是独立线性权重，Alpha 为岸边沙地，保存时不做预乘。
    dy, dx = np.gradient(height, STEP)
    slope = np.hypot(dx, dy)
    rock = np.maximum(smooth(0.46, 1.05, slope + 0.11 * fine),
                      0.78 * smooth(82, 185, height + 25 * mid + 14 * fine))
    beach = smooth(5.60, 0.95, height + 0.45 * fine) * smooth(0.87, 0.40, slope)
    desert *= smooth(6, 40, dry)
    woodland *= smooth(16, 54, dry) * smooth(0.93, 0.38, slope) * (1 - desert)
    weights = np.stack([desert, woodland, rock, beach], axis=-1)
    return height, np.rint(weights.clip(0, 1) * 255).astype(np.uint8)


def main():
    """只生成中间文件，不修改原始关卡、设计稿或双峰海岛高程。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, default=SAVED / "WorldBuild")
    parser.add_argument("--island", type=Path, default=SOURCE / "双峰原高程.png")
    parser.add_argument("--layout", type=Path, default=SOURCE / "区域边界.json")
    args = parser.parse_args()
    args.work.mkdir(parents=True, exist_ok=True)
    layout = json.loads(args.layout.read_text(encoding="utf-8-sig"))
    height, biome = build(layout, args.island)
    assert height.shape == SHAPE and np.isfinite(height).all()
    assert height[[0, -1], :].max() < 0 and height[:, [0, -1]].max() < 0
    np.save(args.work / "height.npy", height)
    Image.fromarray(biome).save(args.work / "biome.png")
    print(f"地形高程 {height.min():.2f} 至 {height.max():.2f} 米，陆地面积约 "
          f"{(height > 0).sum() * STEP**2 / 1e6:.2f} 平方公里")


if __name__ == "__main__":
    main()
