"""按大世界的地表、道路和流送区块布置植被与岩群。"""
import argparse
import json
import math

import numpy as np
from PIL import Image
from shapely import MultiLineString, contains_xy, prepare

from build_height import smooth
from details import NATURE, PROJECT, SAND
from expanse import BX, BY, HIGH, LOW, OLD, OUT, STEP, X0, Y0, snow_axis


# 四种广域原型按用途分组，湾林保留手工配置的另外几种树形。
BROAD = NATURE + "SM_Common_Tree_07"
PINE = NATURE + "SM_Pine_Tree_1"
BUSH = NATURE + "SM_Bush"
STONE = SAND + "SM_Gray_Rock_1"
SECTOR = 1280.00
# 宽版大陆向西增五列区块，向东增三列，港城和原有扇区边界不变。
WIDE = PROJECT / "Saved" / "WideWorld"
WIDE_X0 = -10112.00


def west(h):
    """依据网格尺寸选择西边界，供港城、雪谷等依赖采样函数的脚本复用。"""
    if h.shape == (3201, 2561):
        return WIDE_X0
    if h.shape == (3201, 1537):
        return X0
    raise ValueError(f"未知大陆高程网格 {h.shape}")


def sample(h, x, y):
    """沿原生地形网格的对角线分片线性插值，同时返回脚下三角形的坡度。"""
    u, v = (np.asarray(x) - west(h)) / STEP, (np.asarray(y) - Y0) / STEP
    i, j = u.astype(int), v.astype(int)
    a, b = u - i, v - j
    h00, h11 = h[j, i], h[j + 1, i + 1]
    dx = np.where(a >= b, h[j, i + 1] - h00, h11 - h[j + 1, i])
    dy = np.where(a >= b, h11 - h[j, i + 1], h[j + 1, i] - h00)
    return h00 + dx * a + dy * b, dx / STEP, dy / STEP


def harbor(h, roads, write):
    """沿用湾林及旧港附近树林，仅对侵入新路或落入水中的树就近寻找空位。"""
    original = json.loads((OLD / "grove.json").read_text("utf-8-sig"))
    trees = [(NATURE + name, x, y, size, yaw) for name, x, y, _, size, yaw in original]
    with (OLD / "details.tsv").open(encoding="utf-8-sig") as source:
        for line in source:
            if not line.startswith("林木"):
                continue
            row = line.split("\t")
            x, y = map(float, row[3:5])
            if abs(x + 50.00) < 410.00 and y < 75.00:
                trees.append((row[1], x, y, float(row[6]), float(row[9])))

    # 港口外的道路较窄，保留冠层投影，保证树干与通行路面分离。
    clear = roads.buffer(8.20)
    prepare(clear)
    positions = np.array([[x, y] for _, x, y, _, _ in trees])
    angles = np.arange(36) * (math.tau / 36)
    direction = np.column_stack((np.cos(angles), np.sin(angles)))
    moved = []
    for idx, (tree, x, y, size, yaw) in enumerate(trees):
        z, gx, gy = sample(h, x, y)
        if contains_xy(clear, x, y) or z < 0.60:
            moved.append(idx)
            positions[idx] = 1e6
            for distance in np.arange(2.00, 102.00, 2.00):
                choices = np.round(direction * distance + [x, y], 2)
                u, v = choices.T
                heights, dx, dy = sample(h, u, v)
                free = ~contains_xy(clear, u, v) & (heights > 1.50) & (np.hypot(dx, dy) < 0.70)
                free &= ~((abs(u + 50) < 127) & (abs(v + 550) < 119))
                free &= ~((abs(u + 50) < 55) & (v < -672))
                if not np.any(free):
                    continue
                nearest = np.sum((positions[None, :, :] - choices[:, None, :])**2, axis=2).min(axis=1)
                free &= nearest > (3.50 + 1.25 * size)**2
                if np.any(free):
                    best = np.argmax(np.where(free, nearest, -1))
                    positions[idx] = choices[best]
                    x, y = positions[idx]
                    z, gx, gy = heights[best], dx[best], dy[best]
                    break
            else:
                raise ValueError(f"港城树木 {idx} 的附近没有合适空位")
        write("林木", tree, x, y, z - 0.18 - 0.62 * math.hypot(gx, gy), size, yaw)
    print(f"保留湾林 {len(original)} 株和旧林 {len(trees)-len(original)} 株，"
          f"分别就近移栽 {sum(i < len(original) for i in moved)} 和 {sum(i >= len(original) for i in moved)} 株")
    return len(trees)


def scree(h, rng, sites, x, y, write):
    """在坡脚和河海滩地放置半埋碎石，每个小簇由一块主石和几粒更小的碎石组成。"""
    indices = np.repeat(sites, rng.integers(2, 5, len(sites)))
    center = np.r_[True, indices[1:] != indices[:-1]]
    radius = np.where(center, 0.00, rng.uniform(1.10, 2.70, len(indices)))
    angle = rng.uniform(0.00, math.tau, len(indices))
    px = np.round(x[indices] + radius * np.cos(angle), 2)
    py = np.round(y[indices] + radius * np.sin(angle), 2)
    floor, gx, gy = sample(h, px, py)
    sizes = np.where(center, rng.uniform(0.32, 0.78, len(indices)), rng.uniform(0.12, 0.38, len(indices)))
    for a, b, z, tx, ty, scale in zip(px, py, floor, gx, gy, sizes):
        yaw = math.degrees(math.atan2(ty, tx)) + rng.uniform(-16.00, 16.00)
        write("山石", STONE, a, b, z - 0.25 * scale, scale, yaw, math.degrees(math.atan(math.hypot(tx, ty))))
    return len(indices)


def scatter(h, roads, count, write, wide=False):
    """对可用陆地分层采样，先布置林木，再绕开树干排列岩群与沿路灌丛。"""
    rng = np.random.default_rng(30919)
    biome = np.asarray(Image.open((WIDE if wide else OUT) / "biome.png"))
    x0 = west(h)
    if biome.shape != (*h.shape, 4):
        raise ValueError("生境数据与高程网格尺寸不一致")
    j, i = np.where(h[:-1, :-1] > -0.50)
    x = np.round(x0 + STEP * (i + rng.uniform(0.14, 0.86, len(i))), 2)
    y = np.round(Y0 + STEP * (j + rng.uniform(0.14, 0.86, len(j))), 2)

    def corridor(radius):
        """直接按道路折线计算缓冲带，避免低分辨率像素遗漏小弯和岔口。"""
        polygon = roads.buffer(radius)
        prepare(polygon)
        return contains_xy(polygon, x, y)

    # 近景使用与地形完全一致的扇区。对大树冠、斜石和灌木簇预留余量。
    sx, sy = (x - x0) % SECTOR, (y - Y0) % SECTOR
    edge = np.minimum(np.minimum(sx, sy), np.minimum(SECTOR - sx, SECTOR - sy))
    slope_distance = abs(x - snow_axis(y))
    usable = (edge > 13.00) & ~corridor(17.50)
    usable &= ~((abs(x + 50.00) < 425.00) & (y < 100.00))
    usable &= ~((abs(x - BX) < 42.00) & (abs(y - BY) < 152.00))
    usable &= ~((y > 11720) & (y < 13900) & (slope_distance < 360))
    for px, py, _ in (HIGH, LOW):
        usable &= (x - px)**2 + (y - py)**2 > 135.00**2
    # 道路终点和驿站留出集散空间。
    for branch in roads.geoms:
        for px, py in (branch.coords[0], branch.coords[-1]):
            usable &= (x - px)**2 + (y - py)**2 > 32.00**2
    x, y, i, j, slope_distance = [a[usable] for a in (x, y, i, j, slope_distance)]
    z, dx, dy = sample(h, x, y)
    grade = np.hypot(dx, dy)
    near_path = corridor(82.00)
    sand, forest, rock, shore = biome[j, i].astype(np.float32).T / 255.00

    def field(size):
        """双线性插值随机格网，分别控制树林、林窗与岩群的空间尺度。"""
        u, v = ((x - x0) / size).astype(np.float32), ((y - Y0) / size).astype(np.float32)
        a, b = u.astype(np.int32), v.astype(np.int32)
        grid = rng.random((b.max()+2, a.max()+2), dtype=np.float32)
        u -= a
        v -= b
        return ((1-v) * ((1-u) * grid[b, a] + u * grid[b, a+1])
                + v * ((1-u) * grid[b+1, a] + u * grid[b+1, a+1]))

    def choose(weights, target):
        """按概率权重不放回抽样，保证每格至多一株乔木或一块岩石。"""
        valid = np.flatnonzero(weights > 0)
        if len(valid) < target:
            raise ValueError(f"可用位置不足：{len(valid)} < {target}")
        priorities = rng.exponential(size=len(valid)) / weights[valid]
        return np.sort(valid[np.argpartition(priorities, target - 1)[:target]])

    def around(indices):
        """标记占地及相邻格，保留树干与大石之间的通行空间。"""
        taken = np.zeros(h.shape, bool)
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                taken[j[indices]+dj, i[indices]+di] = True
        return taken[j, i]

    clusters = 0.50 * field(215.00) + 0.30 * field(64.00) + 0.20 * field(682.00)
    growth = np.clip(6 * (clusters - 0.37), 0, 1)**2
    # 林区密植，草原零星成簇。盘山路在雪线下单独形成针叶林带。
    if wide:
        # 山脉中的林线随坡向及局部气候起伏。树高和密度先后衰减，雪坡上不生成巨树。
        exposure = z + 88.00 * (field(780.00) - 0.50) + 20.00 * np.clip(dy, -1, 1)
        shelter = smooth(710.00, 380.00, exposure)
        pass_band = (smooth(500.00, 105.00, slope_distance)
                     * smooth(13900.00, 14350.00, y) * smooth(16840.00, 16100.00, y))
        foothills = smooth(68.00, 185.00, z) * (0.32 + 0.68 * smooth(0.03, 0.24, grade))
        pass_pines = pass_band > 0.01
        fertile = (z > 2.80) & (shelter > 0.00) & (grade < 0.82) & ((sand < 0.46) | pass_pines)
        habitat = (1.40 * forest + 0.35 * foothills + near_path * 0.035 + 0.008) * smooth(0.46, 0.04, sand)
        habitat = (habitat + 1.45 * pass_band) * shelter * smooth(0.82, 0.37, grade)
    else:
        pass_pines = (slope_distance < 350) & (y >= 13900) & (y < 16620) & (z < 675)
        foothills = (z > 90) & (z < 540) & (grade > 0.07)
        fertile = (z > 2.80) & (z < 675) & (grade < 0.70) & ((sand < 0.26) | pass_pines)
        habitat = 1.50 * forest + foothills * 0.115 + pass_pines * 1.80 + near_path * 0.035 + 0.009
    trunks = choose(fertile * growth * habitat, (330000 if wide else 200000) - count)
    pine = pass_pines | ((field(635.00) + z / 405.00 + rng.random(len(z)) * 0.22) > 1.0)
    for k in trunks:
        scale = rng.uniform(1.13, 1.68) + 0.16 * forest[k]
        if wide:
            scale *= 0.57 + 0.43 * shelter[k]
        write("林木", PINE if pine[k] else BROAD, x[k], y[k], z[k]-0.22-0.62*grade[k],
              scale, rng.uniform(0.00, 360.00))
    near_trees = around(trunks)
    print(f"广域林木 {len(trunks)} 株，其中森林生境 {int((forest[trunks]>0.30).sum())} 株，盘山路林带 {pass_pines[trunks].sum()} 株")

    # 岩群突出坡折和岸线，最陡崖壁及高海拔雪区交给地表本身表现。
    if wide:
        # 不在峰顶、崖面和开阔平原铺石，碎石多在下凹缓坡与近岸堆积。
        bowl = (h[j-1, i] + h[j+1, i] + h[j, i-1] + h[j, i+1]) * 0.25 - h[j, i]
        rocky = (z > 0.50) & (z < 430.00) & (grade < 0.53) & ~near_trees
        geology = (shore + foothills * smooth(0.00, 0.26, bowl)) * (1.00 - sand)
        stones = choose(rocky * geology * np.maximum(field(133.00)-0.40, 0)**2, 6900)
        stone_count = scree(h, rng, stones, x, y, write)
    else:
        rocky = (z > 0.20) & (z < 785.00) & (grade < 1.55) & ~near_trees
        geology = 0.014 + 0.82 * rock + 0.13 * sand + 0.38 * shore + 0.19 * near_path
        stones = choose(rocky * geology * np.maximum(field(95.00)-0.34, 0)**2, 34000)
        for k in stones:
            size = rng.uniform(0.65, 2.90) * (1 + 0.70 * rock[k])
            yaw = math.degrees(math.atan2(dy[k], dx[k])) + rng.uniform(-16.00, 16.00)
            write("山石", STONE, x[k], y[k], z[k]-0.17*size, size, yaw, math.degrees(math.atan(grade[k])))
        stone_count = len(stones)

    # 微型灌木只点缀可到达的林缘和驿道周围，每丛三株并分别贴地。
    small = fertile & (grade < 0.38) & (z < 430) & ~around(stones)
    small[trunks] = False
    shrubs = choose(small * (near_path * 1.7 + (near_trees & (forest < 0.65)) * 0.24) * (0.04 + growth), 8600 if wide else 5200)
    sites = np.repeat(shrubs, 3)
    u = np.round(x[sites] + rng.uniform(-1.85, 1.85, len(sites)), 2)
    v = np.round(y[sites] + rng.uniform(-1.85, 1.85, len(sites)), 2)
    base, gx, gy = sample(h, u, v)
    for a, b, c, tx, ty in zip(u, v, base, gx, gy):
        write("草丛", BUSH, a, b, c - 0.04, rng.uniform(0.26, 0.68),
              math.degrees(math.atan2(ty, tx)), math.degrees(math.atan(math.hypot(tx, ty))))
    print(f"岩石 {stone_count} 块，灌木 {len(sites)} 株")


def build(wide=False):
    """写出兼容现有构建器的十二列清单，原型存在性只检查一次。"""
    folder = WIDE if wide else OUT
    h = np.load(folder / "height.npy")
    x0 = west(h)
    if wide != (x0 == WIDE_X0):
        raise ValueError("地图目录与高程网格不匹配")
    paths = json.loads((folder / "roads.json").read_text("utf-8-sig"))
    roads = MultiLineString(paths)
    models = set()
    with (folder / "wilds.tsv").open("w", encoding="utf-8-sig", newline="") as table:
        def write(kind, mesh, x, y, z, size, yaw, pitch=0.00):
            """用同一世界分区原点生成扇区名。旧林保留原坐标精度。"""
            if mesh not in models:
                if not (PROJECT / "Content" / (mesh[6:] + ".uasset")).is_file():
                    raise FileNotFoundError(mesh)
                models.add(mesh)
            sector = f"{int((x-x0)//SECTOR)+1:02d}-{int((y-Y0)//SECTOR)+1:02d}"
            values = (x, y, z, size, size, size, yaw, pitch, 0.00)
            table.write("\t".join((kind + sector, mesh, "", *(f"{n:.5f}" for n in values))) + "\n")
        count = harbor(h, roads, write)
        scatter(h, roads, count, write, wide)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wide", action="store_true", help="生成宽版大陆，保留旧清单")
    build(parser.parse_args().wide)
